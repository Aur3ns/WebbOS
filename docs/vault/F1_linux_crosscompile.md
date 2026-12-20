# F1 — Linux Cross-Compile

**Date:** 2026-12-19
**Status:** COMPLETE

## Contenu

### Kernel
| Fichier | Description |
|---------|------------|
| `Linux/kernel/n8.config` | Kernel config ARM1176JZF-S: WiFi, BT, nftables, crypto, USB gadget, fb, security |
| `Linux/kernel/n8.dts` | Device Tree complet: tous les périphériques N8 (CPU, RAM, UART, MMC, WiFi, BT, USB, display, HDMI, audio, sensors, GPIO keys, watchdog) |
| `Linux/kernel/build_linux_kernel.sh` | Cross-compile: auto-detect toolchain, download kernel 6.1 LTS, build zImage+modules+DTB |
| `Linux/kernel/build_initramfs.sh` | Initramfs builder: PID 1 init, WiFi, SSH, firewall, USB gadget, watchdog |

### Rootfs (17 fichiers)
- `init` — PID 1 emergency init (mount, modules, WiFi, SSH, watchdog, shell)
- `etc/inittab` — BusyBox inittab (3 gettys: fb, serial, USB gadget)
- `etc/init.d/rcS` — System startup
- `etc/init.d/firewall` — nftables rules
- `etc/wpa_supplicant.conf` — WPA2/CCMP, PMF
- `etc/ssh/sshd_config` — Hardened: pubkey, ed25519, modern ciphers
- `etc/ssh/banner` — WebbOS ASCII art
- `etc/{hostname,hosts,passwd,shadow,group,profile,resolv.conf,fstab}`
- `sbin/webb_wdt_service` — PA_SWD watchdog daemon
- `data/webb/version.txt` — Version info

### Packages (11 scripts)
| Script | Package | Notes |
|--------|---------|-------|
| `build_all.sh` | Master | Dependency order, install to rootfs |
| `build_zlib.sh` | zlib 1.3.1 | Static, SHA256 verified |
| `build_openssl.sh` | OpenSSL 3.2.1 | linux-armv4, hardened |
| `build_openssh.sh` | OpenSSH 9.6p1 | Full: sshd, ssh, scp, sftp, ssh-keygen |
| `build_busybox.sh` | BusyBox 1.36.1 | Static, ~150 applets |
| `busybox_config` | Config | Full coreutils+networking+init |
| `build_dropbear.sh` | Dropbear 2024.86 | Backup SSH, ~110KB |
| `build_wpa.sh` | wpa_supplicant 2.10 | WPA2/WPA3, SAE, OWE |
| `build_iw.sh` | iw 6.7 + libnl | WiFi config tool |
| `build_nftables.sh` | nftables 1.0.9 | Static firewall |
| `make_rootfs_image.sh` | Rootfs builder | 64MB ext4 image |

### Hardware Configs
| Script | Périphérique |
|--------|-------------|
| `configs/wifi.sh` | WL1271 SDIO: modules, scan, connect, monitor |
| `configs/hdmi.sh` | OMAP3630 DSS: configure, mirror, extend, 720p |
| `configs/audio.sh` | TPA6130A2: configure, test, volume, mute |
| `configs/gps.sh` | RapuYama ISI GPS: configure, gpsd, NMEA |

## Prérequis

```bash
# Installer le cross-compiler
sudo apt install gcc-arm-linux-gnueabi
# Ou: le script détecte arm-linux-gnu-, arm-linux-gnueabi-, arm-none-eabi-
```

## Usage

```bash
# 1. Build kernel
bash Linux/kernel/build_linux_kernel.sh

# 2. Build packages
bash Linux/packages/build_all.sh

# 3. Build initramfs
bash Linux/kernel/build_initramfs.sh

# 4. Create rootfs image
bash Linux/tools/make_rootfs_image.sh
```
