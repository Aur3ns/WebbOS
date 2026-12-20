# D3+D4 — FPSX Packer + Modified Firmware Validation

**Date:** 2026-12-19
**Status:** COMPLETE

## D3 — FPSX Packer

Already implemented in `Tools/firmware/fpsx_toolkit.py` `replace` subcommand.
Supports: SOS+CORE replacement, arbitrary offset patching, VPL CRC auto-update.

No new tool needed — existing toolkit handles it.

## D4 — Modified Firmware Validation

### First Modified Firmware Produced

`Build-Artifacts/n8-firmware/RM-596_webb.core.fpsx` (164.2 MB)

### Validation Results

| Check | Result |
|-------|--------|
| File size preserved | PASS (164,275,602 bytes) |
| FPSX header/TOC | PASS (26 partitions intact) |
| ROFS1 verify | PASS (2833 files, 0 errors) |
| Kernel EPOCARM5ROM | PASS (at 0x0070bed2) |
| NALO blocks | PASS (28/28 unchanged) |
| DRM stripped | PASS (0 DRM DLLs, 1 RSC residual) |
| SMS/MMS stripped | PASS (22/24 removed, 2 codec DLLs kept) |
| S60 keepers | PASS (browser, Qt, Java, GPS, apps all present) |
| CRC32 recalculated | c4f92ba3 (ready for VPL update) |

### Comparison

| Metric | Original | Webb |
|--------|----------|------|
| ROFS1 files | 2,888 | 2,833 |
| ROFS1 image | 131.9 MB | 76.9 MB |
| DRM | 31 DLLs | 0 |
| SMS/MMS | 24 DLLs | 2 codecs |
| Everything else | intact | intact |

### Flash Procedure (when device available)

```bash
# 1. Update VPL with new CRC
python3 Tools/firmware/fpsx_crc_fixer.py fix \
  Build-Artifacts/n8-firmware/RM-596_webb.core.fpsx \
  --vpl output_webb.vpl

# 2. Flash via 0xFFFF or Phoenix
# (bypasses PAPUBKEYS check since SOS+CORE is Signed=false)
```

## Files

- Modified FPSX: `Build-Artifacts/n8-firmware/RM-596_webb.core.fpsx`
- FPSX toolkit: `Tools/firmware/fpsx_toolkit.py` (replace command)
- CRC fixer: `Tools/firmware/fpsx_crc_fixer.py`
- ROFS repacker: `Tools/firmware/rofs_repacker.py`
- Strip list: `Build-Artifacts/n8-firmware/strip-drm-sms.txt`
