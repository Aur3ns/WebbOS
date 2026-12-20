# K3 — Rich Views, Unique Icons, Settings Expansion (v4.1)

**Date:** 2026-12-20
**Status:** COMPLET — 7 stub views replaced, 14 unique icon glyphs, 8 settings items

## Changes

### 1. Rich custom draws replace minimal stubs (7 views)

| View | Before | After |
|------|--------|-------|
| Camera | 3 lines of text | Viewfinder grid (rule-of-thirds), focus square, Carl Zeiss overlay, capture button |
| Maps | 3 lines of text | Dark map grid, compass circle with N/S pointer, GPS status |
| Radio | 3 lines of text | Frequency display (87.5-108MHz), slider with tick marks, Tune buttons, interactive |
| Web | 3 lines of text | URL bar with https://, page area, WiFi required message |
| Mail | 3 lines of text | Inbox header "(0)", envelope illustration, setup prompt |
| Recorder | 3 lines of text | Microphone icon, Record (red)/Stop/Play buttons with shapes |
| Videos | gallery_draw reuse | Widescreen player, play triangle, progress bar, timestamps |

### 2. Unique procedural icon glyphs (14 new)

- `glyph_gallery` — landscape with mountains + sun
- `glyph_music` — music note with flag
- `glyph_videos` — play button in screen
- `glyph_maps` — compass rose with N pointer (red)
- `glyph_calendar_icon` — calendar grid with header
- `glyph_calc` — calculator with display + button grid
- `glyph_notes` — notepad with ruled lines
- `glyph_profiles` — speaker with sound waves
- `glyph_converter` — bidirectional arrows
- `glyph_recorder` — microphone with arc
- `glyph_radio_icon` — antenna with radio waves
- `glyph_webbtools` — shield with W

### 3. Settings expanded to 8 items

WiFi, Bluetooth, Display, Sound & Profiles (-> Profiles view), Security (LUKS info),
Date & Time (-> Clock view), Language, About Phone (-> About view)

### 4. s60_app_icons[] fixed

All 24 app entries now reference correct unique glyphs (was reusing glyph_files, glyph_voip, etc.)

## Build

- **wavk_main.c:** 3985 lines (was 3454)
- **Binary:** 973K ARM static
- **Initramfs:** v4.1 (33MB)
- **QEMU:** Boot PASS, PID 153, framebuffer active, app grid with real Nokia icons

## Files modified

| File | Change |
|------|--------|
| `Linux/apps/avkon/src/wavk_main.c` | +531 lines: 7 rich draws, 14 glyphs, 4 CMD_SET enums, settings items |
| `Linux/build/webb_avkon` | 973K recompiled |
| `Build-Artifacts/n8-firmware/webb_initramfs_v4.1.cpio.gz` | Updated binary |

## QEMU command

```bash
qemu-system-arm -M vexpress-a9 -m 256 -smp 1 \
  -kernel Linux/build/zImage \
  -dtb Linux/build/vexpress-v2p-ca9.dtb \
  -initrd Build-Artifacts/n8-firmware/webb_initramfs_v4.1.cpio.gz \
  -append "console=ttyAMA0 rdinit=/sbin/init loglevel=0 quiet" \
  -serial stdio -display gtk -no-reboot \
  -monitor tcp:localhost:4453,server,nowait \
  -net nic -net user,hostfwd=tcp::2228-:22
```
