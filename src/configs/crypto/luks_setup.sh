#!/bin/sh
# WebbOS LUKS/dm-crypt Setup — Nokia N8/N95
# Encrypts the data partition with AES-256-XTS + Argon2id KDF
#
# Target partition: /dev/mmcblk0p3 (data partition on eMMC/SD)
# Mount point: /data
#
# Usage: luks_setup.sh [format|open|close|status|backup-header|restore-header]
#
# CAUTION: 'format' DESTROYS ALL DATA on the partition.

set -e

PART="${WEBB_DATA_PART:-/dev/mmcblk0p3}"
MAPPER_NAME="webb_data"
MOUNT_POINT="/data"
HEADER_BACKUP="/etc/luks/webb_data_header.img"
CIPHER="aes-xts-plain64"
KEY_SIZE="512"
HASH="sha512"
ITER_TIME="5000"
LABEL="WebbData"

log() {
    echo "[webb-luks] $*" >&2
}

die() {
    log "FATAL: $*"
    exit 1
}

check_root() {
    [ "$(id -u)" -eq 0 ] || die "Must run as root"
}

check_tools() {
    for tool in cryptsetup mkfs.ext4 mount umount blkid; do
        command -v "$tool" >/dev/null 2>&1 || die "Missing tool: $tool"
    done
}

do_format() {
    check_root
    check_tools

    [ -b "$PART" ] || die "Partition not found: $PART"

    log "WARNING: This will DESTROY ALL DATA on $PART"
    log "Partition: $PART"
    log "Cipher: $CIPHER"
    log "Key size: $KEY_SIZE bits"
    log "Hash: $HASH"
    log ""
    printf "Type YES to confirm: "
    read -r confirm
    [ "$confirm" = "YES" ] || die "Aborted"

    log "Formatting LUKS container..."
    cryptsetup luksFormat \
        --type luks2 \
        --cipher "$CIPHER" \
        --key-size "$KEY_SIZE" \
        --hash "$HASH" \
        --iter-time "$ITER_TIME" \
        --pbkdf argon2id \
        --pbkdf-memory 65536 \
        --pbkdf-parallel 2 \
        --label "$LABEL" \
        --batch-mode \
        "$PART"

    log "Opening LUKS container..."
    cryptsetup open "$PART" "$MAPPER_NAME"

    log "Creating ext4 filesystem..."
    mkfs.ext4 \
        -L "$LABEL" \
        -m 1 \
        -O ^huge_file,^dir_nlink \
        -E lazy_itable_init=0,lazy_journal_init=0 \
        "/dev/mapper/$MAPPER_NAME"

    log "Creating mount point..."
    mkdir -p "$MOUNT_POINT"
    mount "/dev/mapper/$MAPPER_NAME" "$MOUNT_POINT"

    log "Creating directory structure..."
    mkdir -p "$MOUNT_POINT"/{keys,config,messages,voip,gps,logs,backup}
    chmod 700 "$MOUNT_POINT"/keys
    chmod 700 "$MOUNT_POINT"/config
    chmod 700 "$MOUNT_POINT"/messages
    chmod 700 "$MOUNT_POINT"/voip
    chmod 755 "$MOUNT_POINT"/gps
    chmod 700 "$MOUNT_POINT"/logs
    chmod 700 "$MOUNT_POINT"/backup

    log "Backing up LUKS header..."
    mkdir -p "$(dirname "$HEADER_BACKUP")"
    cryptsetup luksHeaderBackup "$PART" --header-backup-file "$HEADER_BACKUP"
    chmod 400 "$HEADER_BACKUP"

    log "Syncing..."
    sync

    log "Done! Encrypted data partition mounted at $MOUNT_POINT"
    log "LUKS header backed up to $HEADER_BACKUP"
    log ""
    log "Directory structure:"
    ls -la "$MOUNT_POINT"/
    log ""
    cryptsetup status "$MAPPER_NAME"
}

do_open() {
    check_root
    check_tools

    [ -b "$PART" ] || die "Partition not found: $PART"

    if [ -e "/dev/mapper/$MAPPER_NAME" ]; then
        log "Already open"
    else
        log "Opening LUKS container on $PART..."
        cryptsetup open "$PART" "$MAPPER_NAME"
    fi

    if mountpoint -q "$MOUNT_POINT" 2>/dev/null; then
        log "Already mounted at $MOUNT_POINT"
    else
        mkdir -p "$MOUNT_POINT"
        mount "/dev/mapper/$MAPPER_NAME" "$MOUNT_POINT"
        log "Mounted at $MOUNT_POINT"
    fi
}

do_close() {
    check_root

    if mountpoint -q "$MOUNT_POINT" 2>/dev/null; then
        log "Unmounting $MOUNT_POINT..."
        sync
        umount "$MOUNT_POINT"
    fi

    if [ -e "/dev/mapper/$MAPPER_NAME" ]; then
        log "Closing LUKS container..."
        cryptsetup close "$MAPPER_NAME"
        log "Closed"
    else
        log "Not open"
    fi
}

do_status() {
    check_root

    if [ -e "/dev/mapper/$MAPPER_NAME" ]; then
        cryptsetup status "$MAPPER_NAME"
        echo ""
        if mountpoint -q "$MOUNT_POINT" 2>/dev/null; then
            echo "Mount: $MOUNT_POINT"
            df -h "$MOUNT_POINT"
        else
            echo "Mount: not mounted"
        fi
    else
        echo "LUKS container: closed"
        if [ -b "$PART" ]; then
            cryptsetup luksDump "$PART" 2>/dev/null || echo "Not a LUKS partition"
        fi
    fi
}

do_backup_header() {
    check_root
    [ -b "$PART" ] || die "Partition not found: $PART"

    mkdir -p "$(dirname "$HEADER_BACKUP")"
    cryptsetup luksHeaderBackup "$PART" --header-backup-file "$HEADER_BACKUP"
    chmod 400 "$HEADER_BACKUP"
    log "Header backed up to $HEADER_BACKUP"
    log "Size: $(wc -c < "$HEADER_BACKUP") bytes"
}

do_restore_header() {
    check_root
    [ -b "$PART" ] || die "Partition not found: $PART"
    [ -f "$HEADER_BACKUP" ] || die "No header backup at $HEADER_BACKUP"

    log "WARNING: This will overwrite the LUKS header on $PART"
    printf "Type YES to confirm: "
    read -r confirm
    [ "$confirm" = "YES" ] || die "Aborted"

    cryptsetup luksHeaderRestore "$PART" --header-backup-file "$HEADER_BACKUP"
    log "Header restored from $HEADER_BACKUP"
}

case "${1:-}" in
    format)         do_format ;;
    open)           do_open ;;
    close)          do_close ;;
    status)         do_status ;;
    backup-header)  do_backup_header ;;
    restore-header) do_restore_header ;;
    *)
        echo "Usage: $0 {format|open|close|status|backup-header|restore-header}"
        echo ""
        echo "  format          Format partition as LUKS2 + ext4 (DESTROYS DATA)"
        echo "  open            Open and mount encrypted partition"
        echo "  close           Unmount and close encrypted partition"
        echo "  status          Show LUKS and mount status"
        echo "  backup-header   Backup LUKS header to $HEADER_BACKUP"
        echo "  restore-header  Restore LUKS header from backup"
        echo ""
        echo "Environment:"
        echo "  WEBB_DATA_PART  Override partition (default: $PART)"
        exit 1
        ;;
esac
