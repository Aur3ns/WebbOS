# D2 — FPSX CRC32 Fixer + VPL Updater

**Date:** 2026-12-19
**Status:** COMPLETE

## Confirmation

CRC32 is standard `zlib.crc32` over the entire file.
- CORE FPSX: `54996cc0` — MATCH
- ROFS2 FPSX: `8e25a9c6` — MATCH
- ROFS3 FPSX: `f015ae39` — MATCH
- UDA FPSX: `51f42cd5` — MATCH
- ENO FPSX: `110b34e0` — MATCH

5/5 all match. No custom algorithm, no salt, no HMAC.

## Tool

`Tools/firmware/fpsx_crc_fixer.py` — 3 subcommands:
- `check`: compute CRC32 and compare with VPL
- `fix`: update VPL with new CRC after FPSX modification
- `batch`: verify/update all FPSX files in a directory

## Usage for modified firmware

```bash
# After modifying CORE FPSX:
python3 Tools/firmware/fpsx_crc_fixer.py fix modified.core.fpsx --vpl output.vpl
```

## Files

- `Tools/firmware/fpsx_crc_fixer.py`
