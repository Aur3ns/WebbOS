# C1 — ROFS1/ROFS2/ROFS3 Full Extraction

**Date:** 2026-12-19
**Status:** COMPLETE

## Root Cause of Parser Bugs

Two bugs in the initial `rofs_extractor.py`:

1. **`sizeof(TCheckedUid)` = 16, not 12.** `TCheckedUid` = `TUidType` (3 × `TUid` = 12 bytes) + `TUint32 iCheck` (4 bytes). This shifted all field offsets in `TRofsEntry` by 4 bytes.

2. **No alignment padding between entries.** Entries in ROFS directories are packed consecutively — `iStructSize` bytes each, no 4-byte alignment. The old parser was 4-byte aligning, skipping past real entries.

Corrected `TRofsEntry` layout (30-byte header):
```
+0:  iStructSize   (uint16)
+2:  iUids[16]     (TCheckedUid = TUidType(12) + TUint32(4))
+18: iNameOffset   (uint8)
+19: iAtt          (uint8)  — 0x10 = dir
+20: iFileSize     (uint32)
+24: iFileAddress  (uint32) — offset from ROFS image base
+28: iAttExtra     (uint8)
+29: iNameLength   (uint8)  — count of UTF-16LE chars
+30: iName[...]
```

## Extraction Results

| Layer | Source | Offset | Files | Size | Root Dirs |
|-------|--------|--------|-------|------|-----------|
| ROFS1 | core.fpsx | 0x01eb003d | 2,888 | 77.2 MB | resource, sys, Private, vlls, system, dcc, testdata, data |
| ROFS2 | rofs2.fpsx | 0x00002a6c | 2,957 | 27.1 MB | private, system, resource, Predic, data, sys, vlls |
| ROFS3 | rofs3.fpsx | 0x00002a74 | 2 | 160 B | (operator stub) |

**Total: 5,847 files, 104.3 MB, 0 extraction failures.**

## ROFS1 Breakdown (System Layer)

| Type | Count | Notes |
|------|-------|-------|
| .dll | 2,337 | System DLLs (demand-paged NAND format) |
| .exe | 387 | Executables |
| .rsc | 139 | Symbian resource files |
| .drv | 3 | Drivers |
| .ldd | 2 | Logical device drivers |
| .pdd | 1 | Physical device driver |
| .agt | 1 | Agent plugin |
| .prt | 1 | Protocol module |
| Other | 17 | .txt, .cfg, .ini, .wav, .html, .dat, .mbm, .pxy, .pxt |

Key subsystem DLLs found: WiFi (wlanengine, wlansniffer, cmpluginwlan), Audio (HxMmfaudioctrl 153KB, advancedaudiocontroller, dspmdfaud 48KB), Camera (cameraapp 213KB, gscameraplugin), GPS (cfmwgpssrv, nlagpspsy, nlaagpspsy), Bluetooth (javabluetoothcommons 28KB), Display (gsdisplayplugin), Phone (PhoneServer, PHONEENGINE, phoneuiview 63KB), Cellular (cellulardatastate), NFC (pbknfcaiwinterface), DSP (mediadsprovider, dspmdfaud).

## ROFS2 Breakdown (Locale Layer)

| Type | Count |
|------|-------|
| .r01 | 722 | Locale resource variants |
| .r16 | 719 | Locale resource variants |
| .png | 351 | UI graphics |
| .pyc | 238 | Python bytecode (Python for S60) |
| .xml | 211 | Config/metadata |

## DLL/EXE Binary Format

Executables in ROFS1 are stored in **NAND demand-paged format**: compressed page tables + bytepair-compressed code pages. They do NOT start with standard E32Image UIDs (0x10000079/0x1000007a) at byte 0. Decompression is needed for static analysis.

Data files (.txt, .cfg, .wav, .html, .rsc) are stored uncompressed and extract correctly.

## File Addresses

`iFileAddress` is an offset relative to the ROFS image base. Verified correct:
- `.txt` files: delta=0, content reads correctly
- `.wav` files: RIFF/WAVE headers found at exact addresses
- `.html`: binary Symbian resource preamble (611 bytes) followed by HTML — correct file content
- `.dll/.exe`: demand-paged format (expected)

## Artifacts

| Path | Description |
|------|-------------|
| `Build-Artifacts/n8-firmware/rofs1/` | 2,888 extracted files |
| `Build-Artifacts/n8-firmware/rofs2/` | 2,957 extracted files |
| `Build-Artifacts/n8-firmware/rofs3/` | 2 extracted files |
| `Build-Artifacts/n8-firmware/rofs1-manifest.tsv` | SHA256 manifest (2,889 lines) |
| `Build-Artifacts/n8-firmware/rofs2-manifest.tsv` | SHA256 manifest (2,959 lines) |
| `Build-Artifacts/n8-firmware/rofs3-manifest.tsv` | SHA256 manifest (4 lines) |
| `Tools/firmware/rofs_extractor.py` | Fixed ROFS parser (info/list/extract/manifest) |

## Tool Usage

```bash
# List all ROFS images in a file
python3 Tools/firmware/rofs_extractor.py info <file>

# Extract at specific offset
python3 Tools/firmware/rofs_extractor.py extract <file> <outdir> --offset 0x01eb003d

# Generate SHA256 manifest
python3 Tools/firmware/rofs_extractor.py manifest <file> --offset 0x01eb003d > manifest.tsv
```
