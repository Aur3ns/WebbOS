# G4 — Phase 6 UI Framebuffer Complete

**Date:** 2026-12-19
**Status:** PASS — Binary compiled, 688K ARM static

## Overview

WebbOS framebuffer UI for Nokia N8 (360x640 AMOLED nHD, capacitive touch).

## Source Files

| File | Lines | Description |
|------|-------|-------------|
| `webb_ui.h` | ~200 | Framebuffer structs, colors, widget types, font decl |
| `webb_ui.c` | ~800 | Main engine: fb_open, draw primitives, touch input, main loop |
| `webb_ui_font.c` | ~600 | Embedded 8x16 bitmap font (ASCII 32-126, 95 glyphs) |
| `webb_ui_widgets.c` | ~300 | Status bar, buttons, lists, text input, notifications |
| `webb_ui_terminal.c` | ~400 | VT100 emulator: ESC parsing, cursor, colors, PTY, scroll |
| `Makefile` | ~25 | Cross-compile: `make CROSS_COMPILE=arm-linux-gnueabi-` |

## Features

- **Dark AMOLED theme**: Black background (zero power for OLED pixels), cyan/green accents
- **Lock screen**: Large clock (HH:MM), date, "swipe up to unlock"
- **Home screen**: 2x3 app grid with status bar (time, battery, WiFi, hostname)
- **Terminal**: Full VT100 emulator with PTY, touch virtual keyboard (QWERTY 4 rows)
- **App launcher**: fork+exec with PTY redirect for each app

### App Grid
1. Terminal (webb_shell)
2. SSH (ssh client)
3. VoIP (webb_voip)
4. Messages (webb_msg)
5. Network (webb_net)
6. Bluetooth (webb_bt)

## Binary

```
webb_ui: ELF 32-bit LSB executable, ARM, EABI5, statically linked
Size: 688K
Target: 360x640 16bpp/32bpp framebuffer
Touch: /dev/input/event0 (ABS_MT_POSITION_X/Y, BTN_TOUCH)
```

## Build

```
cd Linux/apps/ui
make CROSS_COMPILE=arm-linux-gnueabi-
# → webb_ui (688K static ARM)
```

## Artifacts

- `Linux/apps/ui/webb_ui` — 688K ARM static binary
- `Linux/apps/ui/webb_ui.h` — Header
- `Linux/apps/ui/webb_ui.c` — Main engine
- `Linux/apps/ui/webb_ui_font.c` — Bitmap font
- `Linux/apps/ui/webb_ui_widgets.c` — Widgets
- `Linux/apps/ui/webb_ui_terminal.c` — VT100 terminal emulator
- `Linux/apps/ui/Makefile` — Build system
