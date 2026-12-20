# G3 — Phase 6 UI + sshd Fix + Network Fix

**Date:** 2026-12-19
**Status:** PASS — Full WebbOS v2.0 boot with sshd + eth0 DHCP + UI binary

## Phase 6: Framebuffer UI

Built complete touchscreen UI for Nokia N8 (360x640 AMOLED).

### Files Created
- `Linux/apps/ui/webb_ui.h` — Header: framebuffer, colors, drawing, font, touch, screens, terminal, widgets, keyboard
- `Linux/apps/ui/webb_ui.c` — Main engine: fb mmap, pixel ops, font rendering, touch input, screen state machine, app launcher, event loop, PPM dump mode
- `Linux/apps/ui/webb_ui_font.c` — Embedded 8x16 bitmap font (ASCII 32-126, VGA CP437 style)
- `Linux/apps/ui/webb_ui_widgets.c` — Status bar (clock, uptime), buttons, progress bar, virtual keyboard (4-row QWERTY + shift/space/del/enter)
- `Linux/apps/ui/webb_ui_terminal.c` — VT100 terminal emulator with PTY, 44x26 chars, 500-line scrollback, CSI sequences (cursor, erase, SGR colors), blinking cursor
- `Linux/apps/ui/Makefile` — ARM cross-compile (ARMv6K, static, -Os)

### Design
- **Dark theme** (black background = AMOLED power saving)
- **Cyan/Green accents** (WebbOS brand)
- **Screens:** Lock → Home → Terminal/App
- **Home:** 2x3 app grid (Terminal, SSH, Network, VoIP, Messages, Bluetooth)
- **48px minimum touch targets** (N8 capacitive screen)
- **Virtual keyboard:** 4 rows + bottom bar, shift toggle
- **Serial fallback:** Works via ttyAMA0 in QEMU (q=quit, t=terminal, 0-5=apps, Ctrl-A=back)

### Binary
- `webb_ui`: 688K ARM static binary
- Tested: `qemu-arm webb_ui --dump` → 360x640 PPM output validated

## sshd Fix

**Problem:** sshd binary at `/sbin/sshd` but init looked for `/usr/sbin/sshd`.
**Fix:** Dynamic path search (`/usr/sbin/sshd` → `/sbin/sshd` → `/bin/sshd`).
Also added `mkdir -p /var/empty /var/run/sshd` for privilege separation.

**Files modified:**
- `Linux/kernel/build_initramfs.sh` — Fixed sshd path search + privsep dirs
- `Linux/rootfs/etc/init.d/rcS` — Same fix

## Network (DHCP) Fix

**Problem:** eth0 detected in QEMU but no IP (no DHCP client started).
**Fix:** Added eth0/usb0 DHCP loop after WiFi section.

**Files modified:**
- `Linux/kernel/build_initramfs.sh` — Added wired interface DHCP
- `Linux/rootfs/etc/init.d/rcS` — Same fix

## Init Console Fix

**Problem:** Init output went to /dev/console before it existed.
**Fix:** Mount proc/sysfs/devtmpfs FIRST, then `exec > /dev/console 2>&1`.

## Boot Result (QEMU)

```
==========================================
  WebbOS v2.0 — Nokia N8 (RM-596)
  Kernel: 6.1.119
  RAM:    246212 kB
==========================================

[init] Phase 1: Hardware
[init] Phase 2: Network
[init] DHCP: eth0 up
[init] Configuring firewall...
[init] Phase 3: Services
[init] Generating SSH host keys...
[init] sshd running on port 22 (/sbin/sshd)
──────────────────────────────────────────
  SSH:   port 22
──────────────────────────────────────────
```

## Validated
- [x] webb_ui compiles for ARM (688K static)
- [x] webb_ui renders 360x640 framebuffer (PPM dump test)
- [x] sshd starts successfully (port 22)
- [x] eth0 gets DHCP IP in QEMU
- [x] SSH host keys generated (ED25519 + RSA4096)
- [x] Firewall configured (DROP default + SSH/VoIP allowed)
- [x] Init console output visible on ttyAMA0
- [x] 16 ARM binaries + 85 BusyBox symlinks in initramfs
- [x] Full interactive boot in QEMU vexpress-a9

## Artifacts
- `Build-Artifacts/linux-arm/bin/webb_ui` — 688K
- `Build-Artifacts/n8-firmware/webb_initramfs_v2.0.cpio.gz` — 17MB
- `Build-Logs/linux/webb_v2_final_boot.log` — Full boot log
- `Linux/apps/ui/` — 6 source files + Makefile
