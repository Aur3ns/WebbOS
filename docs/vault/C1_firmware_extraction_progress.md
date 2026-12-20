# C1 — Firmware Extraction: COMPLETE

**Date:** 2026-12-19
**Status:** COMPLETE

## Extracted Artifacts

| File | Size | SHA256 | Location |
|------|------|--------|----------|
| core-rom.bin | 23.6 MB | 51ae096f... | Build-Artifacts/n8-firmware/ |
| nokia_pubkey.der | 364 bytes | 967c2cd1... | Build-Artifacts/n8-firmware/ |
| rofs1-manifest.tsv | 329 KB | — | Build-Artifacts/n8-firmware/ |
| rofs2-manifest.tsv | 374 KB | — | Build-Artifacts/n8-firmware/ |
| rofs3-manifest.tsv | 362 B | — | Build-Artifacts/n8-firmware/ |

## ROFS Extraction Results

| Layer | Files | Size | Content |
|-------|-------|------|---------|
| ROFS1 | 2,888 | 77.2 MB | 2337 DLL, 387 EXE, 139 RSC, 3 LDD, 1 PDD |
| ROFS2 | 2,957 | 27.1 MB | Locale resources (.r01, .r16, PNGs) |
| ROFS3 | 2 | 160 B | Operator stub |
| **Total** | **5,847** | **104.3 MB** | |

## ROFS1 Location in CORE FPSX

- **ROFS1 header:** offset `0x01eb003d` in CORE FPSX
- Format version: 0x0200
- Image size: 131,928,240 bytes (125.8 MB)

## Parser Bug Fixes

- TCheckedUid = 16 bytes (not 12 — includes iCheck uint32)
- Entries packed with NO alignment padding
- First ROFx at 0x1b818 was format string, real ROFS at 0x01eb003d

## Tools

- `Tools/firmware/rofs_extractor.py` — list, extract, manifest commands
- `Tools/firmware/fpsx_toolkit.py` — info, verify, extract, nalo, vpl commands
