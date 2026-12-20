# G2 — Custom Kernel Boot Complete

**Date:** 2026-12-19
**Status:** PASS — Full interactive boot in QEMU

## Kernel Build

- **Version:** Linux 6.1.119
- **Config:** `n8_qemu.config` (vexpress base + WebbOS features)
- **Features:** crypto (AES, ChaCha20, Curve25519, SHA256/512, GCM), nftables, WiFi (wl12xx modules), Landlock, audit, stack protector, fortify, USB gadget, ZRAM, squashfs, overlayfs
- **zImage:** 5.5MB
- **DTB Nokia N8:** 7.8KB (n8.dtb)
- **DTB QEMU:** 14KB (vexpress-v2p-ca9.dtb)
- **Modules:** 12 .ko (WiFi, USB gadget, etc.)
- **Symbols:** 67,916

## Boot Result

```
╔══════════════════════════════════════════════════╗
║              WebbOS v1.0 ARM                     ║
║        Nokia N8 Research Terminal                 ║
╠══════════════════════════════════════════════════╣
║  CPU:  ARMv7 Processor rev 0 (v7l)               ║
║  RAM:  240 MB                                     ║
║  Kern: 6.1.119                                    ║
║  Bins: 84                                         ║
╠══════════════════════════════════════════════════╣
║  ssh/sshd     OpenSSH 9.6p1                       ║
║  webb_voip    SIP/SRTP encrypted calls             ║
║  webb_msg     X3DH+DR encrypted chat               ║
║  webb_shell   Advanced shell                       ║
║  webb_net     Network toolkit                      ║
║  webb_bt      Bluetooth toolkit                    ║
║  busybox      401 applets                          ║
║  Status: BOOT OK — All systems nominal             ║
╚══════════════════════════════════════════════════╝

webb@n8:/# uname -a
Linux webb-n8 6.1.119 #1 SMP Sat Dec 19 19:06:20 CET 2026 armv7l

webb@n8:/# ssh -V
OpenSSH_9.6p1, OpenSSL 3.2.1 30 Jan 2024

webb@n8:/# webb_net ifconfig
lo    LOOPBACK  mtu=65536
eth0  mtu=1500  ether 52:54:00:12:34:56

webb@n8:/# free -m
Mem: 240 total, 7 used, 189 free

webb@n8:/# poweroff
reboot: Power down
```

## Validated

- [x] Custom kernel 6.1.119 boots on QEMU vexpress-a9
- [x] SSH host keys generated (ED25519 + RSA 4096)
- [x] OpenSSH 9.6p1 binary runs (`ssh -V`)
- [x] Network interface detected (eth0 via QEMU virtio)
- [x] All 5 Webb apps present and runnable
- [x] BusyBox 401 applets functional
- [x] Clean shutdown via `poweroff`
- [x] 84 total binaries in rootfs

## Artifacts

- `Linux/build/zImage` — 5.5MB custom kernel
- `Linux/build/zImage-dtb` — kernel + N8 DTB appended (rapuyama boot)
- `Linux/build/n8.dtb` — Nokia N8 device tree
- `Linux/build/vexpress-v2p-ca9.dtb` — QEMU DTB
- `Linux/kernel/n8_qemu.config` — Working kernel config
- `Build-Artifacts/n8-firmware/webb_initramfs_v1.0.cpio.gz` — 20MB initramfs
- `Build-Artifacts/linux-arm/` — 15 ARM binaries (32MB)
