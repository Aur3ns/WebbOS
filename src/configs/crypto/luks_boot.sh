#!/bin/sh
# WebbOS LUKS Boot — Initramfs passphrase unlock + pivot_root
#
# Called from rcS after hardware init but before services.
# If LUKS partition exists: prompt for passphrase, unlock, mount /data.
# If no LUKS partition: skip silently (RAM-only mode).
#
# Flow:
#   1. Scan for LUKS partitions (eMMC or microSD)
#   2. Display passphrase prompt on console
#   3. PBKDF2/Argon2id key derivation + AES-XTS decrypt
#   4. dm-crypt /dev/mapper/webb_data
#   5. Mount /data (ext4)
#   6. Optionally pivot_root to /data if it has /sbin/init
#
# Requires: cryptsetup (static binary in initramfs)
# Fallback: if cryptsetup unavailable, use kernel dm-crypt ioctl directly

MAPPER_NAME="webb_data"
MOUNT_POINT="/data"
MAX_ATTEMPTS=3
LUKS_MAGIC="4c554b53babe"  # "LUKS\xba\xbe" in hex

log() {
    echo -e "\033[1;33m[LUKS]\033[0m $*"
}

err() {
    echo -e "\033[1;31m[LUKS]\033[0m $*" >&2
}

# Find LUKS partitions by scanning block devices
find_luks_partition() {
    local dev
    for dev in /dev/mmcblk0p* /dev/mmcblk1p* /dev/sda*; do
        [ -b "$dev" ] || continue
        # Read first 6 bytes and check for LUKS magic
        local magic
        magic=$(dd if="$dev" bs=1 count=6 2>/dev/null | od -An -tx1 | tr -d ' ')
        if [ "$magic" = "$LUKS_MAGIC" ]; then
            echo "$dev"
            return 0
        fi
    done
    return 1
}

# Read passphrase from console (no echo)
read_passphrase() {
    local prompt="$1"
    local pass

    # Disable echo
    stty -echo 2>/dev/null
    printf "%s" "$prompt"
    read -r pass
    stty echo 2>/dev/null
    echo ""  # newline after hidden input

    echo "$pass"
}

# Try to unlock with cryptsetup (preferred)
unlock_cryptsetup() {
    local dev="$1"
    local pass="$2"

    if ! command -v cryptsetup >/dev/null 2>&1; then
        return 127  # not available
    fi

    echo "$pass" | cryptsetup open --type luks "$dev" "$MAPPER_NAME" 2>/dev/null
    return $?
}

# Fallback: unlock via dmsetup + kernel crypto (no cryptsetup needed)
# This is a minimal LUKS1 opener using shell + dm-crypt kernel interface.
# Only supports LUKS1 with aes-xts-plain64 + sha256.
unlock_dmsetup() {
    local dev="$1"
    local pass="$2"

    if ! command -v dmsetup >/dev/null 2>&1; then
        return 127
    fi

    # LUKS1 header parsing would go here — needs hex parsing of:
    #   offset 6:  version (uint16be, must be 1)
    #   offset 8:  cipher-name (32 bytes, "aes")
    #   offset 40: cipher-mode (32 bytes, "xts-plain64")
    #   offset 72: hash-spec (32 bytes, "sha256")
    #   offset 104: payload-offset (uint32be, sectors)
    #   offset 108: key-bytes (uint32be, 32 or 64)
    #   offset 112: mk-digest (20 bytes)
    #   offset 132: mk-digest-salt (32 bytes)
    #   offset 164: mk-digest-iter (uint32be)
    #   offset 168: uuid (40 bytes)
    #   offset 208: key-slot[0..7] (48 bytes each)
    #
    # Key derivation: PBKDF2(pass, salt, iterations) → key
    # Then decrypt key-slot → master key → verify against mk-digest
    # Then: dmsetup create webb_data --table "0 <sectors> crypt aes-xts-plain64 <hexkey> 0 <dev> <offset>"
    #
    # ponytail: this is complex in shell. Ship cryptsetup static binary instead.
    # This stub exists so the boot script has a code path if cryptsetup is missing.

    err "dmsetup fallback not implemented — need cryptsetup binary"
    return 1
}

# Main LUKS boot sequence
luks_boot() {
    log "Scanning for encrypted partitions..."

    # Wait for block devices to appear (eMMC may be slow)
    local retries=10
    while [ $retries -gt 0 ] && [ ! -e /dev/mmcblk0 ]; do
        sleep 0.5
        retries=$((retries - 1))
    done

    local luks_dev
    luks_dev=$(find_luks_partition)

    if [ -z "$luks_dev" ]; then
        log "No LUKS partition found — running in RAM-only mode"
        return 0
    fi

    log "Found LUKS partition: $luks_dev"

    # ASCII art header for passphrase prompt
    echo ""
    echo -e "\033[1;36m"
    echo "  ╔══════════════════════════════════════╗"
    echo "  ║      WebbOS Encrypted Boot           ║"
    echo "  ║  Enter passphrase to unlock /data    ║"
    echo "  ╚══════════════════════════════════════╝"
    echo -e "\033[0m"

    local attempt=0
    local unlocked=0

    while [ $attempt -lt $MAX_ATTEMPTS ]; do
        attempt=$((attempt + 1))

        local pass
        pass=$(read_passphrase "  Passphrase ($attempt/$MAX_ATTEMPTS): ")

        if [ -z "$pass" ]; then
            err "Empty passphrase"
            continue
        fi

        log "Unlocking (this may take a few seconds)..."

        if unlock_cryptsetup "$luks_dev" "$pass"; then
            unlocked=1
            break
        elif [ $? -eq 127 ]; then
            # cryptsetup not available, try dmsetup
            if unlock_dmsetup "$luks_dev" "$pass"; then
                unlocked=1
                break
            elif [ $? -eq 127 ]; then
                err "No unlock tool available (need cryptsetup or dmsetup)"
                return 1
            fi
        fi

        err "Wrong passphrase"
    done

    # Clear passphrase from memory (best effort in shell)
    pass="$(dd if=/dev/urandom bs=64 count=1 2>/dev/null | od -An -tx1 | tr -d ' ')"
    unset pass

    if [ $unlocked -eq 0 ]; then
        err "Failed to unlock after $MAX_ATTEMPTS attempts"
        err "Continuing in RAM-only mode (no persistent storage)"
        return 1
    fi

    log "Unlocked successfully!"

    # Mount the decrypted partition
    mkdir -p "$MOUNT_POINT"
    if mount -t ext4 -o noatime,nodiratime,errors=remount-ro "/dev/mapper/$MAPPER_NAME" "$MOUNT_POINT"; then
        log "Mounted /data ($(df -h "$MOUNT_POINT" | tail -1 | awk '{print $2}') total)"
    else
        err "Failed to mount /data — filesystem corrupted?"
        cryptsetup close "$MAPPER_NAME" 2>/dev/null
        return 1
    fi

    # Create Webb directory structure if missing
    for dir in keys config messages voip gps logs backup; do
        mkdir -p "$MOUNT_POINT/$dir"
    done
    chmod 700 "$MOUNT_POINT/keys" "$MOUNT_POINT/config" "$MOUNT_POINT/messages" \
              "$MOUNT_POINT/voip" "$MOUNT_POINT/logs" "$MOUNT_POINT/backup"

    # Pivot to /data as rootfs if it contains a full system
    if [ -x "$MOUNT_POINT/sbin/init" ]; then
        log "Full rootfs detected on /data — pivot_root"

        # Move current mounts
        mkdir -p "$MOUNT_POINT/initramfs"
        mount --move /proc "$MOUNT_POINT/proc" 2>/dev/null
        mount --move /sys "$MOUNT_POINT/sys" 2>/dev/null
        mount --move /dev "$MOUNT_POINT/dev" 2>/dev/null

        # Pivot
        cd "$MOUNT_POINT"
        pivot_root . initramfs

        # Re-exec init
        exec chroot . /sbin/init
    fi

    log "Data partition ready at $MOUNT_POINT"
    return 0
}

# Lock /data on shutdown
luks_shutdown() {
    log "Shutting down encrypted storage..."

    if mountpoint -q "$MOUNT_POINT" 2>/dev/null; then
        sync
        umount "$MOUNT_POINT" 2>/dev/null || umount -l "$MOUNT_POINT"
    fi

    if [ -e "/dev/mapper/$MAPPER_NAME" ]; then
        cryptsetup close "$MAPPER_NAME" 2>/dev/null
        log "Encrypted partition locked"
    fi

    # Wipe dm-crypt key from kernel memory
    dmsetup wipe_table "$MAPPER_NAME" 2>/dev/null
}

# Entry point
case "${1:-boot}" in
    boot)     luks_boot ;;
    shutdown) luks_shutdown ;;
    *)        echo "Usage: $0 {boot|shutdown}" ;;
esac
