# G1 — QEMU Validation Results

**Date:** 2026-12-19
**Status:** ALL PASS

## Symbian (Syborg QEMU)

**Boot:** PASS — Full Symbian EKA2 boot with ESHELL prompt `C:\>`

```
WEBB-AUDIT: initialized slots=32 budget=10000
WEBB-ESTART E32Main enter → Init done → Run done → HostFS done
WEBB-EWSRV scheduler → server → window → event → key translator
WEBB-VT100 LoadPhysicalDevice r=0 → Open port=1 r=0
WEBB-SERIAL DoCreate done unit=1 err=0 irq=6 base=c6007000
WEBB-ESHELL E32Main enter → NewL r=0
ESHELL 0.01(4011) CFG=UDEB
C:\>
```

**WEBBAUDIT command:** PASS
```
WEBBAUDIT: dumping audit state (see debug port for full output)
WEBB-AUDIT: user requested dump from shell
WEBBAUDIT: per-process IPC/exec/memory counters
WEBBAUDIT: budget alerts on IPC flood (default 10000/process)
WEBBAUDIT: hooks installed in: sipc.cpp (IPC send)
```

**Traces count:** 33 WEBB-* traces during boot sequence

## Linux ARM (QEMU vexpress-a9) — Full Interactive Boot

**Boot:** PASS — Full Linux boot with BusyBox + WebbOS apps

**WebbOS v0.3 banner:**
```
╔══════════════════════════════════════════════╗
║            WebbOS v0.3 ARM                   ║
║      Nokia N8 Research Terminal              ║
╠══════════════════════════════════════════════╣
║  RAM:  236 MB                                ║
║  Kern: 6.1.0-50-armmp                        ║
║  apps: webb_shell webb_net webb_bt            ║
║  tools: BusyBox 401 applets                  ║
║  Status: BOOT OK                             ║
╚══════════════════════════════════════════════╝
```

**Interactive commands tested:**
```
~ # free -m        → 236MB total, 9MB used, 217MB free
~ # ls /bin        → 42 binaries (BusyBox symlinks + 3 Webb apps)
~ # webb_net info  → Full help: ifconfig, scan, trace, dns, http, listen...
~ # ps             → PID 1 init + kernel threads + /bin/sh
~ # cat /proc/version → Linux 6.1.0-50-armmp (Debian)
~ # echo ALL TESTS PASS → ALL TESTS PASS
~ # poweroff       → Clean shutdown, reboot: Power down
```

**Setup:**
- Machine: `vexpress-a9` with Cortex-A9 (closest to ARM1176JZF-S)
- Kernel: Debian Bookworm armhf 6.1.0-50-armmp (5.4MB)
- DTB: `vexpress-v2p-ca9.dtb` (14KB)
- Initramfs: WebbOS v0.3 (2MB cpio.gz) — BusyBox 401 applets + 3 Webb apps
- RAM: 256MB

## Cross-Compilation Results

| Binary | Type | Size | QEMU Test |
|--------|------|------|-----------|
| BusyBox 1.36.1 | static ARM | 2.1MB | 401 applets, uname/echo/ls OK |
| webb_shell | static ARM | 518K | echo + exit OK |
| webb_net | static ARM | 646K | Help menu + subcommands OK |
| webb_bt | static ARM | 582K | Help menu OK |

- Compiler: `arm-linux-gnueabi-gcc 15.2.0`
- Target: ARM EABI5, soft-float, static linked
- qemu-arm user mode: verified
- qemu-system-arm full boot: verified

## Artifacts

- `Build-Artifacts/n8-firmware/webb_initramfs_v03.cpio.gz` — 2MB bootable initramfs
- `Linux/packages/busybox/busybox` — BusyBox ARM static binary
- `Linux/apps/shell/webb_shell` — Webb shell ARM binary
- `Linux/apps/nettools/webb_net` — Webb nettools ARM binary
- `Linux/apps/bluetooth/webb_bt` — Webb bluetooth ARM binary

## Logs

- `Build-Logs/syborg/webb_f2_test_serial0.log` — Symbian boot traces
- `Build-Logs/syborg/qemu_serial0_webb_audit_test.log` — WEBBAUDIT output
- `Build-Logs/linux/webb_qemu_ultimate_boot.log` — Full WebbOS v0.3 interactive boot
