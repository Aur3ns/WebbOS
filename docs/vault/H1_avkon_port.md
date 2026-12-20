# H1 — Avkon UI Port to Linux Framebuffer

**Date:** 2026-12-19
**Status:** HOST BUILD PASS — 560K x86-64, cross-compile pending

## Architecture

Nokia S60 Avkon UI framework reimplemented from 1322 Avkon headers + WServ/BitGDI/FBS source code, targeting Linux framebuffer (/dev/fb0) on Nokia N8 (360x640 nHD AMOLED).

```
Avkon Widgets (13 types from CAkn* headers)
    ↓
CONE Shim (CCoeControl → WavkControl)
    ↓
WServ Lite (single-process compositor)
    ↓
BitGDI (2D primitives, ported from Symbian source)
    ↓
FBS (TrueType fonts via stb_truetype + Nokia S60 TTFs)
    ↓
Linux framebuffer (mmap /dev/fb0, double-buffered)
```

## Source Files (4779 lines)

| File | Lines | Description |
|------|-------|-------------|
| `webb_avkon.h` | 508 | Complete API — all types, all widgets |
| `wavk_gfx.c` | 1359 | Framebuffer + BitGDI + font + MBM + input + CONE |
| `wavk_widgets.c` | 1740 | 13 Avkon widgets + WServ compositor + app framework |
| `wavk_main.c` | 1172 | Nokia S60 home screen (idle, grid, terminal, files, settings) |
| `stb_truetype.h` | 5321 | Public domain TTF rasterizer |

## Widgets Implemented (from Nokia Avkon headers)

1. **CEikStatusPane** → WavkStatusPane — signal/WiFi/battery/clock/title
2. **CAknNavigationDecorator** → WavkNaviPane — tab bar with active indicator
3. **CEikButtonGroupContainer** → WavkSoftkeys — LSK/MSK/RSK touch bar
4. **CAknSingleStyleListBox** → WavkListBox — scrollable list, single/double line
5. **CAknGrid** → WavkGrid — icon grid (3x4 app launcher)
6. **CAknPopupList** → WavkPopup — modal popup with overlay
7. **CAknDialog** → WavkDialog — form dialog with fields
8. **CAknToolbar** → WavkToolbar — touch button bar
9. **CAknNotificationDialog** → WavkNotification — toast with slide animation
10. **Virtual Keyboard** → WavkVKB — QWERTY 4-row, shift/symbols
11. **CEikScrollBar** → WavkScrollbar — proportional scrollbar
12. **Idle Screen** → WavkIdleScreen — large clock, date, operator
13. **CCoeControl** → WavkControl — base control with draw/touch/children

## Nokia Assets Bundled

**Fonts (8 TTF from ROFS2):**
- nosnr60.ttf (324K) — Nokia Sans Regular (main UI font)
- nstsb60.ttf (218K) — Nokia Sans Bold
- nssb60.ttf (423K) — Nokia Sans Semi-Bold
- S60ZDIGI.ttf (21K) — S60 digital clock font
- S60SC_C.ttf (3.1M) — Nokia Sans CJK
- verdana.ttf, verdanab.ttf, Calibri.ttf — fallbacks

**Skins (MBM+MIF from ROFS2):**
- series60skin.mbm/mif — Default S60 skin
- haze.mbm/mif — Haze theme
- Symbian.mbm/mif — Symbian theme
- avkon2.mbm/mif — Avkon icons (233 bitmaps + 598K vectors)

## App Views

- **Idle**: Large digital clock, date, WiFi/battery, "WebbOS" operator, tap-to-unlock
- **App Grid**: 3x4 — Terminal, SSH, VoIP, Messages, Network, Bluetooth, Files, Settings, Contacts, Camera, Clock, About
- **Terminal**: forkpty→bash, 45x20 screen, 200-line scrollback, VKB wired to PTY
- **Files**: directory browser with opendir/readdir
- **Settings**: WiFi, Bluetooth, Display, About Phone
- **Clock**: full-screen digital display
- **About**: WebbOS v2.1 system info dialog

## Build

```bash
# Host (PC testing)
make host    # → webb_avkon_host (560K)

# ARM cross-compile (for N8)
make CROSS_COMPILE=arm-linux-gnueabi-   # → webb_avkon (static ARM)
```

## QEMU Validation

```
WebbOS v2.2 — QEMU vexpress-a9:
  webb_avkon: 774K ARM static, runs clean
  Fonts: 5x DejaVu TTF (Nokia GDR files are NOT real TTF — need conversion)
  Fallback: virtual 360x640 framebuffer when no /dev/fb0
  SSH: OpenSSH 9.6p1, port 22
  108 binaries, kernel 6.12.123
```

Initramfs: `Build-Artifacts/n8-firmware/webb_initramfs_v2.2_avkon.cpio.gz` (24MB)

## Known Issues

- Nokia ROFS2 font files (nosnr60.ttf, etc) are Symbian GDR format, NOT real TrueType
  - stb_truetype rejects them (bad magic)
  - Using DejaVu TTF as fallback for now
  - Need: convert Nokia GDR → TTF, or find actual Nokia Sans TTF online

## Next Steps

1. Find/convert real Nokia Sans TTF fonts
2. MIF vector icon loader (SVG compiled format — avkon2.mif has 598K of icons)
3. Skin MBM texture loader for authentic S60 backgrounds
4. Test on real N8 with /dev/fb0 + touch
