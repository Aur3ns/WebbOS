# J5 — LUKS Encrypted Boot

**Date:** 2026-12-20
**Status:** COMPLETE — boot script + setup script + kernel DM-Crypt config

## Summary

Full-disk encryption for WebbOS: initramfs boots from RAM, prompts for passphrase, unlocks eMMC /data partition via dm-crypt, mounts ext4.

## Deliverables

| File | Size | Description |
|------|------|-------------|
| `Linux/configs/crypto/luks_boot.sh` | 7.4K | Initramfs boot hook: scan LUKS, passphrase prompt, unlock, mount /data, optional pivot_root |
| `Linux/configs/crypto/luks_setup.sh` | 5.9K | First-time setup: format LUKS2 + ext4, header backup, directory structure |
| `Linux/configs/crypto/webb_luks_boot.sh` | 6.4K | Alternative boot script (agent-written) |

## Boot Flow

```
Power on → Symbian → n8boot.sis/n95boot.exe
    → Linux kernel boots from RAM (initramfs)
    → rcS init script starts
    → Hardware init (mounts, entropy, loopback, hardening)
    → luks_boot.sh called:
        1. Scan /dev/mmcblk0p* for LUKS magic (4c554b53babe)
        2. Wait for eMMC (up to 5s for block devices to appear)
        3. Display "WebbOS Encrypted Boot" banner
        4. Prompt for passphrase (3 attempts max, no echo)
        5. cryptsetup open → dm-crypt /dev/mapper/webb_data
        6. mount -t ext4 /data
        7. Create Webb dirs: keys/, config/, messages/, voip/, gps/, logs/, backup/
        8. If /data/sbin/init exists → pivot_root (full rootfs on eMMC)
        9. Otherwise → continue in RAM mode with /data as persistent storage
    → Services start (SSH, firewall, fail2ban, webb_avkon)
```

## Encryption Specs

| Parameter | Value |
|-----------|-------|
| Format | LUKS2 |
| Cipher | aes-xts-plain64 |
| Key size | 512 bits (256-bit AES key + 256-bit XTS tweak key) |
| Hash | SHA-512 |
| KDF | Argon2id |
| KDF memory | 64 MB (matches ZRAM budget) |
| KDF parallel | 2 threads |
| PBKDF2 iter-time | 5000 ms |
| Filesystem | ext4, 1% reserved |

## Kernel Config

Both N8 and N95 configs include:
```
CONFIG_BLK_DEV_DM=y      (device-mapper built-in)
CONFIG_DM_CRYPT=y         (dm-crypt built-in, not module)
CONFIG_CRYPTO_XTS=y       (XTS mode)
CONFIG_CRYPTO_ESSIV=y     (ESSIV IV generation)
CONFIG_CRYPTO_SHA256=y    (key derivation)
CONFIG_CRYPTO_SHA512=y    (LUKS2 header hash)
CONFIG_CRYPTO_AES=y       (block cipher)
```

## Passphrase Handling

- Input via `stty -echo` (no visual feedback)
- 3 attempts before falling back to RAM-only mode
- Passphrase wiped from memory after use (overwritten with /dev/urandom)
- No passphrase stored anywhere on device
- Failed unlock → system still boots (RAM-only, no persistent data)

## Shutdown

`luks_shutdown` called from halt/poweroff script:
1. `sync` all pending writes
2. `umount /data`
3. `cryptsetup close webb_data`
4. `dmsetup wipe_table` (clear key from kernel memory)

## Directory Structure on /data

```
/data/
├── keys/      (700) — SSH keys, VoIP keys, messaging keys
├── config/    (700) — Webb app configs, wpa_supplicant.conf
├── messages/  (700) — Encrypted message store
├── voip/      (700) — VoIP call logs, contacts
├── gps/       (755) — GPS logs, waypoints
├── logs/      (700) — System logs, fail2ban logs
└── backup/    (700) — LUKS header backup, key escrow
```

## Integration with rcS

Add to initramfs `/etc/init.d/rcS` after hardware init, before services:

```sh
# LUKS unlock
if [ -x /etc/luks_boot.sh ]; then
    /etc/luks_boot.sh boot
fi
```

## First-Time Setup (on hardware)

```bash
# After SSH'ing into the device:
export WEBB_DATA_PART=/dev/mmcblk0p3  # adjust to actual partition
/etc/luks_setup.sh format
# Enter passphrase (minimum 12 chars recommended)
# Creates LUKS2 container + ext4 + directory structure
# Backs up LUKS header to /etc/luks/webb_data_header.img
```
