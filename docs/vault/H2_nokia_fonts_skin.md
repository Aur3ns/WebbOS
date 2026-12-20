# H2 — Nokia Fonts Extraction + S60 Skin Loader

**Date:** 2026-12-19
**Status:** PASS — Nokia fonts + S60 skin textures validated in QEMU

## Nokia Font Extraction (GDR → standalone TTF)

**Discovery:** Nokia ROFS2 `.ttf` files are NOT standard TrueType. They are
GDR-wrapped (Symbian proprietary bitmap font format with embedded TTF data).

**Format analysis:**
- Each file has a Symbian GDR header of variable length (266-779 bytes)
- Real TTF offset table starts partway through (found via 0x00010000 magic scan)
- TTF table offsets are **relative to the TTF header position**, not absolute
- Some TTF table data (head, hhea, hmtx, maxp, OS/2) lives BEFORE the TTF header,
  interleaved with GDR data

**Extraction method:**
1. Find TTF offset table (scan for 0x00010000 magic with valid numTables 5-30)
2. Read each table's offset and length from the directory
3. Copy table DATA from original file at the directory-specified offset
   (treating offsets as absolute within the original file)
4. Rebuild a clean standalone TTF with fresh offset table pointing to packed data

**GDR header offsets per font:**

| Font | GDR header | TTF offset | Tables | Glyphs |
|------|-----------|------------|--------|--------|
| nosnr60.ttf | 722 bytes | 722 | 18 | 2228 |
| nstsb60.ttf | 779 bytes | 779 | 16 | 1443 |
| nssb60.ttf | 741 bytes | 741 | 18 | 2228 |
| S60ZDIGI.ttf | 779 bytes | 779 | 16 | 73 |
| S60SC_C.ttf | 266 bytes | 266 | 14 | 39999 |

**All 5 fonts pass stb_truetype validation after extraction.**

Font names from embedded TTF `name` table:
- Nokia Sans S60 Regular (v6.08) — nosnr60.ttf
- Nokia Sans TitleSmBd S60 — nstsb60.ttf
- Nokia Sans S60 Semi-Bold — nssb60.ttf
- Series 60 ZDigi — S60ZDIGI.ttf (clock digits)
- Nokia Sans S60 CJK — S60SC_C.ttf

## MBM Loader Fix

**Bug:** Previous header parsing was wrong. Fixed:
- uid1 check: `0x10000037` (direct file store), not `0x10000041`
- Trailer offset at byte 16 (after TCheckedUid), not byte 12
- Bitmap header layout:
  ```
  [0]  total_size, [4] header_size (40),
  [8]  width_px, [12] height_px,
  [16] width_twips, [20] height_twips,
  [24] bits_per_pixel, [28] is_color,
  [32] palette_entries, [36] compression
  ```
- data_size = total_size - header_size (not stored separately)
- stride = ((width * bpp + 31) / 32) * 4 (calculated, not stored)
- Added support for 1bpp, 2bpp, 4bpp modes (monochrome masks)
- Added `wavk_mbm_count()` function

## S60 Skin Loader

New `WavkSkin` type loads `series60skin.mbm` textures:
- bg_main (143x111 16bpp) — scaled to screen for backgrounds
- bg_idle (143x111) — idle screen variant
- status_bar (24x226) — status pane texture
- panel_top / panel_bottom (166x101) — panel textures
- Each has an alpha mask (1bpp or 8bpp gray)

Skin textures applied during server redraw, behind windows.

## Initramfs v2.3

```
Build: webb_initramfs_v2.3_nokia.cpio.gz (23MB, 83 files)
  Nokia fonts: nosnr60.ttf, nstsb60.ttf, nssb60.ttf, S60ZDIGI.ttf (all real Nokia TTFs)
  Skins: series60skin.mbm, haze.mbm, Symbian.mbm
  webb_avkon: 792K ARM static
  SSH: OpenSSH 9.6p1, kernel 6.12.123
```

## QEMU Validation

```
[wavk] No /dev/fb0, using virtual 360x640 framebuffer
[wavk] skin: loaded 5 textures from /usr/share/avkon/skins/series60skin.mbm
(no stbtt errors — all Nokia fonts load clean)
```

## Files Modified

- `Linux/apps/avkon/assets/fonts/*.ttf` — 5 extracted Nokia TTFs
- `Linux/apps/avkon/src/wavk_gfx.c` — Fixed MBM loader, added skin loader
- `Linux/apps/avkon/include/webb_avkon.h` — Added WavkSkin type, wavk_mbm_count
- `Linux/apps/avkon/src/wavk_widgets.c` — Skin in server create/destroy/redraw, Nokia Bold for titles, S60ZDIGI for clock

---

## H2b — Nokia Boot Splash + S60 Icons (2026-12-19)

**Status:** PASS — QEMU validated

### Nokia Boot Splash

Authentic N8 startup sequence added to `wavk_main.c`:

1. **Phase 1 (2.5s)**: Black → Nokia deep blue gradient (bg_top=#002A5C, bg_bot=#001432)
   - "NOKIA" text fades in (Nokia Sans Bold 48px, white) at 15% progress
   - "Connecting People" subtitle at 50% (Nokia Sans 16px, light blue)
2. **Phase 2 (0.5s)**: Hold splash
3. **Phase 3 (0.5s)**: Fade out to black

Fonts: nstsb60.ttf for logo (Bold), nosnr60.ttf fallback + subtitle

### S60 Bitmap Icons

12 procedural S60-style app icons generated at startup (40x40px):
- Rounded rect background (radius=size/6) in app-specific Nokia colors
- White glyph overlay drawn per-app:
  - Terminal: ">_" cursor on dark screen
  - SSH: padlock with shackle
  - VoIP: phone handset
  - Messages: envelope with V-flap
  - Network: globe with grid lines
  - Bluetooth: BT rune
  - Files: folder
  - Settings: gear with teeth
  - Contacts: person silhouette
  - Camera: body + lens
  - Clock: circular face with hands
  - About: (i) info circle

Color palette matches Nokia S60 5th Ed "Starter" theme:
- Terminal: Nokia blue #002A5C
- SSH: green #287838
- VoIP: dark orange #B43C1E
- Messages: blue-gray #3C6EB4
- Network: purple #643296
- Bluetooth: Nokia blue #1E50A0
- Files: gold #AA8C28
- Settings: gray #50505A
- Contacts: teal #328C6E
- Camera: red #AA3232
- Clock: gold #A08232
- About: steel blue #46648C

### Shutdown Splash

"Shutting down" text (Nokia Sans 20px, dim white) for 0.8s before cleanup.

### QEMU Validation (v2.3)

```
[wavk] Nokia boot splash...
[wavk] Boot splash complete
[wavk] skin: loaded 5 textures from /usr/share/avkon/skins/series60skin.mbm
[wavk] WebbOS Avkon UI starting — 360x640
[wavk] Views: idle, apps(3x4), terminal, settings, files, clock, about
Memory: 11MB / 243MB
```

### Files Modified

- `Linux/apps/avkon/src/wavk_main.c` — Nokia boot splash, 12 S60 icon generators, shutdown splash
