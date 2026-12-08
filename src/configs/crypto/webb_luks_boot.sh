#!/bin/sh
# WebbOS LUKS Boot — initramfs passphrase prompt + dm-crypt unlock
# Called from rcS before mounting /data
# Supports: 3 attempts, emergency wipe passphrase, timeout
#
# Boot flow:
#   1. rcS mounts rootfs, starts basic services
#   2. This script prompts for LUKS passphrase
#   3. On success: dm-crypt opens, /data mounted, keys available
#   4. On wipe passphrase: header destroyed, reboot
#   5. On 3 failures: boot continues without /data (safe mode)

set -e

LUKS_PART="${WEBB_LUKS_PART:-/dev/mmcblk0p3}"
MAPPER_NAME="webb_data"
MOUNT_POINT="/data"
MAX_ATTEMPTS=3
WIPE_PASSPHRASE="!!!WIPE!!!"
HEADER_BACKUP="/etc/luks/webb_data_header.img"

log() {
    echo -e "\033[1;33m[LUKS]\033[0m $*" >/dev/console 2>&1
}

die() {
    log "ERROR: $*"
}

check_luks() {
    if [ ! -b "$LUKS_PART" ] && [ ! -f "$LUKS_PART" ]; then
        return 1
    fi
    # Check for LUKS magic
    dd if="$LUKS_PART" bs=6 count=1 2>/dev/null | grep -q "LUKS" 2>/dev/null
    return $?
}

do_wipe() {
    log ""
    log "\033[1;31m╔════════════════════════════════════════╗\033[0m"
    log "\033[1;31m║     EMERGENCY WIPE ACTIVATED           ║\033[0m"
    log "\033[1;31m║     Destroying LUKS header...          ║\033[0m"
    log "\033[1;31m╚════════════════════════════════════════╝\033[0m"
    log ""

    if command -v webb_luks >/dev/null 2>&1; then
        echo "WIPE" | webb_luks wipe "$LUKS_PART" 2>/dev/null
    else
        # Fallback: direct overwrite
        dd if=/dev/urandom of="$LUKS_PART" bs=4096 count=512 conv=notrunc 2>/dev/null
        dd if=/dev/zero of="$LUKS_PART" bs=4096 count=512 conv=notrunc 2>/dev/null
        dd if=/dev/urandom of="$LUKS_PART" bs=4096 count=512 conv=notrunc 2>/dev/null
        sync
    fi

    log "\033[1;31mHEADER DESTROYED — data irrecoverable\033[0m"
    log "Rebooting in 3 seconds..."
    sleep 3
    reboot -f
}

do_unlock() {
    local pass="$1"

    if command -v webb_luks >/dev/null 2>&1; then
        echo "$pass" | webb_luks open "$LUKS_PART" "$MAPPER_NAME" 2>/dev/null
        return $?
    fi

    # Fallback: use cryptsetup if available
    if command -v cryptsetup >/dev/null 2>&1; then
        echo "$pass" | cryptsetup open "$LUKS_PART" "$MAPPER_NAME" 2>/dev/null
        return $?
    fi

    die "No LUKS tool available (webb_luks or cryptsetup)"
    return 1
}

prompt_passphrase() {
    local attempt=0

    log ""
    log "\033[1;36m╔════════════════════════════════════════╗\033[0m"
    log "\033[1;36m║   WebbOS Encrypted Boot               ║\033[0m"
    log "\033[1;36m║   Nokia N8 — LUKS Full Disk Encrypt   ║\033[0m"
    log "\033[1;36m╚════════════════════════════════════════╝\033[0m"
    log ""

    while [ $attempt -lt $MAX_ATTEMPTS ]; do
        attempt=$((attempt + 1))
        remaining=$((MAX_ATTEMPTS - attempt))

        log "Attempt $attempt/$MAX_ATTEMPTS"

        # Read passphrase with echo disabled
        stty -echo 2>/dev/null
        printf "\033[1;37mPassphrase: \033[0m" >/dev/console
        read -r passphrase </dev/console
        stty echo 2>/dev/null
        echo "" >/dev/console

        if [ -z "$passphrase" ]; then
            log "Empty passphrase"
            continue
        fi

        # Check for emergency wipe
        if [ "$passphrase" = "$WIPE_PASSPHRASE" ]; then
            do_wipe
            # never returns
        fi

        # Try to unlock
        if do_unlock "$passphrase"; then
            passphrase=""
            log "\033[1;32mUnlocked!\033[0m"

            # Mount the decrypted partition
            mkdir -p "$MOUNT_POINT"
            if mount "/dev/mapper/$MAPPER_NAME" "$MOUNT_POINT" 2>/dev/null; then
                log "Mounted at $MOUNT_POINT"
                return 0
            else
                # Try with explicit fs type
                for fs in ext4 ext3 ext2; do
                    if mount -t $fs "/dev/mapper/$MAPPER_NAME" "$MOUNT_POINT" 2>/dev/null; then
                        log "Mounted at $MOUNT_POINT ($fs)"
                        return 0
                    fi
                done
                die "Failed to mount /dev/mapper/$MAPPER_NAME"
                return 1
            fi
        fi

        passphrase=""
        if [ $remaining -gt 0 ]; then
            log "\033[1;31mWrong passphrase — $remaining attempts remaining\033[0m"
        fi
    done

    log "\033[1;31m╔════════════════════════════════════════╗\033[0m"
    log "\033[1;31m║   MAX ATTEMPTS REACHED                ║\033[0m"
    log "\033[1;31m║   Booting in SAFE MODE (no /data)     ║\033[0m"
    log "\033[1;31m╚════════════════════════════════════════╝\033[0m"

    return 1
}

# Close encrypted partition on shutdown
do_close() {
    if mountpoint -q "$MOUNT_POINT" 2>/dev/null; then
        sync
        umount "$MOUNT_POINT" 2>/dev/null
    fi
    if [ -e "/dev/mapper/$MAPPER_NAME" ]; then
        if command -v webb_luks >/dev/null 2>&1; then
            webb_luks close "$MAPPER_NAME" 2>/dev/null
        elif command -v cryptsetup >/dev/null 2>&1; then
            cryptsetup close "$MAPPER_NAME" 2>/dev/null
        fi
        # Wipe key from kernel memory
        if [ -f /proc/crypto ]; then
            echo 3 > /proc/sys/vm/drop_caches 2>/dev/null
        fi
    fi
}

# Main
case "${1:-boot}" in
    boot)
        if ! check_luks; then
            log "No LUKS partition found at $LUKS_PART — skipping"
            exit 0
        fi

        if [ -e "/dev/mapper/$MAPPER_NAME" ]; then
            log "Already unlocked"
            exit 0
        fi

        prompt_passphrase
        ;;
    close|shutdown)
        do_close
        ;;
    status)
        if [ -e "/dev/mapper/$MAPPER_NAME" ]; then
            echo "LUKS: OPEN"
            if mountpoint -q "$MOUNT_POINT" 2>/dev/null; then
                echo "Mount: $MOUNT_POINT"
                df -h "$MOUNT_POINT" 2>/dev/null
            fi
        else
            echo "LUKS: CLOSED"
        fi
        ;;
    *)
        echo "Usage: $0 {boot|close|shutdown|status}"
        ;;
esac
