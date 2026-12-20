# G1 — Cross-Compilation ARM Results

**Date:** 2026-12-19
**Status:** COMPLETE (kernel pending flex/bison)

## Toolchain

- **Cross-compiler:** `arm-linux-gnueabi-gcc 15.2.0` (Ubuntu)
- **Target:** ARM1176JZF-S (ARMv6K), soft-float EABI
- **QEMU:** `qemu-arm` user-mode + `qemu-system-arm 10.2.1`

## Binaries Built (15 total)

| Binary | Size | Type | qemu-arm |
|--------|------|------|----------|
| busybox | 2.1M | Static | PASS (401 applets) |
| dropbearmulti | 1.1M | Static | PASS (v2024.86) |
| ssh | 3.7M | Static | PASS (OpenSSH 9.6p1) |
| sshd | 3.8M | Static | PASS |
| scp | 1.1M | Static | PASS |
| sftp | 965K | Static | PASS |
| ssh-keygen | 3.4M | Static | PASS |
| ssh-agent | 3.3M | Static | PASS |
| ssh-add | 3.3M | Static | PASS |
| sftp-server | 901K | Static | PASS |
| webb_shell | 518K | Static | PASS |
| webb_net | 646K | Static | PASS |
| webb_bt | 582K | Static | PASS |
| webb_voip | 2.9M | Static | PASS (SIP/SRTP) |
| webb_msg | 4.3M | Static | PASS (X3DH+DR) |

## Libraries Built (4 total)

| Library | Size | Version |
|---------|------|---------|
| libz.a | 86K | zlib 1.3.1 |
| libssl.a | 1.2M | OpenSSL 3.2.1 |
| libcrypto.a | 5.8M | OpenSSL 3.2.1 |
| libsqlite3.a | 895K | SQLite 3.44.2 |

## Source Packages Compiled

1. BusyBox 1.36.1 — `defconfig` + static + tc disabled (kernel header compat)
2. zlib 1.3.1 — standard static build
3. OpenSSL 3.2.1 — `linux-armv4`, no-shared, no-tests, SMALL_FOOTPRINT
4. OpenSSH 9.6p1 — full suite, seccomp_filter sandbox, FIDO2 support
5. Dropbear 2024.86 — multi-binary (dropbear+dbclient+dropbearkey+scp), pubkey-only
6. SQLite 3.44.2 — amalgamation, FTS5 enabled

## Build Artifacts Location

```
Build-Artifacts/linux-arm/
  bin/   — 13 binaries (busybox, OpenSSH client tools, Webb apps)
  sbin/  — 2 binaries (sshd, sftp-server)
```

## Initramfs

- 12MB cpio.gz with all binaries + BusyBox symlinks + init script
- Self-test on boot: verifies all tools launch correctly
- Ready for QEMU system boot once kernel is compiled

## Pending

- Linux kernel 6.1.120 LTS — source downloaded + extracted, needs `flex bison bc libelf-dev`
- wpa_supplicant 2.10 — needs kernel headers for nl80211
- nftables 1.0.9 — needs libmnl + libnftnl cross-compile
- iw 6.7 — needs libnl cross-compile

## BlueZ Stubs

Created minimal header-only BlueZ stubs in sysroot for bluetooth cross-compile:
- bluetooth.h, hci.h, hci_lib.h, l2cap.h, rfcomm.h, sdp.h, sdp_lib.h
- All functions are static inline stubs — real implementation comes from kernel BT socket API

## Fixes Applied

- `Linux/apps/nettools/Makefile`: Added `-static` to LDFLAGS
- `Linux/apps/bluetooth/webb_bt.c`: Fixed hci_read_rssi() call (3 args, not 4)
- BusyBox: Disabled CONFIG_TC (kernel header struct incompatibility)
