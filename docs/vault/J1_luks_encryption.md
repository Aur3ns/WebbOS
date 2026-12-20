# J1 — LUKS1 Full Disk Encryption for WebbOS

**Date:** 2026-12-20
**Status:** PASS — webb_luks compiled, self-test OK, format/dump validated in QEMU

## webb_luks Tool (611K ARM EABI5 static)

Full LUKS1 implementation from scratch — no libcryptsetup dependency.

### Crypto Stack (all from-scratch C, no external libs)
| Algorithm | Use | Implementation |
|-----------|-----|----------------|
| SHA-256 | PBKDF2 KDF for key slot | Full FIPS 180-4 |
| SHA-1 | LUKS1 MK digest verification | Full FIPS 180-4 |
| HMAC-SHA256 | PBKDF2-HMAC-SHA256 | RFC 2104 |
| HMAC-SHA1 | PBKDF2-HMAC-SHA1 | RFC 2104 |
| AES-256 | Block cipher | Full FIPS 197 (encrypt + decrypt) |
| AES-256-XTS | Sector encryption | IEEE 1619 (GF(2^128) tweak) |
| AES-256-CBC | Key slot material | IV=0 per LUKS1 spec |
| PBKDF2-SHA256 | Key derivation | RFC 8018 |
| PBKDF2-SHA1 | MK digest | RFC 8018 |
| AF-split | Anti-forensic | LUKS1 diffuse-merge |

### Commands
| Command | Description |
|---------|-------------|
| `format <dev>` | Format as LUKS1 (AES-256-XTS, 512-bit key, 4000 AF stripes) |
| `open <dev> <name>` | Unlock with passphrase, create dm-crypt device |
| `close <name>` | Close dm-crypt device |
| `dump <dev>` | Display LUKS1 header (all 8 key slots) |
| `wipe <dev>` | 3-pass emergency header destruction |
| `backup <dev> <file>` | Save LUKS header |
| `restore <dev> <file>` | Restore LUKS header from backup |
| `benchmark` | Crypto performance test |
| `test <file>` | Create 16MB test disk image |

### Boot Integration Script
`webb_luks_boot.sh` — Called from rcS during boot:
- Displays encrypted boot banner on /dev/console
- 3 passphrase attempts with countdown
- Emergency wipe passphrase (`!!!WIPE!!!`) triggers 3-pass header destruction
- Safe mode boot (no /data) on max attempts
- Automatic shutdown cleanup (unmount + close + drop caches)

### QEMU Benchmark Results
```
PBKDF2-SHA256:
    1000 iterations:    17.3 ms
   10000 iterations:   158.6 ms
   50000 iterations:   972.2 ms
  100000 iterations:  1656.2 ms

AES-256-XTS:
  Decrypt 1MB: 3862.1 ms (0.3 MB/s)
  Encrypt 1MB: 1527.4 ms (0.7 MB/s)

SHA-256: Hash 1MB: 20.2 ms (49.6 MB/s)

Self-test:
  AES-256-XTS roundtrip: PASS
  PBKDF2-SHA256 (RFC 7914): PASS
```

### LUKS1 Format Test
```
UUID:    b6b86d0e-fec0-4aee-9e9d-e943406af627
Cipher:  aes-xts-plain64
Key:     512 bits
Hash:    sha256
Payload: sector 4096 (2MB reserved)
Slots:   0=ENABLED (200K iter), 1-7=DISABLED
```

### Nokia N8 Target
- Data partition: `/dev/mmcblk0p3`
- dm-crypt mapper: `/dev/mapper/webb_data`
- Mount point: `/data`
- Directories: keys/, config/, messages/, voip/, gps/, logs/, backup/
- All permissions 700 (private)

### Files
- Source: `Linux/apps/systools/src/webb_luks.c` (~1500 lines)
- Binary: `Linux/build/webb_luks` (611K)
- Boot script: `Linux/configs/crypto/webb_luks_boot.sh`
- Setup script: `Linux/configs/crypto/luks_setup.sh` (cryptsetup wrapper)
- Initramfs: `Build-Artifacts/n8-firmware/webb_initramfs_v3.1_luks.cpio.gz` (33MB)

### WebbOS Binary Count: 22
All 22 webb_* tools confirmed in QEMU /usr/bin/.
