# C3 — FPSX Firmware Toolkit: COMPLETE

**Date:** 2026-12-19
**Status:** PASS
**File:** `Tools/firmware/fpsx_toolkit.py`

## Description

Unified CLI toolkit for Nokia BB5 FPSX flash image analysis and modification.
Consolidates and extends the existing `fpsx_parser.py`, `fpsx_extract.py`,
`fpsx_packer.py` and `vpl_updater.py` into a single tool with 7 subcommands.

## Subcommands

| Command | Description |
|---------|-------------|
| `info` | Header, TOC NAND (26 partitions), data signatures, NALO summary, CRC/SHA256, VPL auto-match |
| `verify` | CRC32 verification vs VPL (auto-discovered) or explicit expected value |
| `extract` | Extract all discoverable partitions: SOS+CORE (EPOCARM5ROM), ROFS images, NALO region, driver inventory |
| `extract-partition` | Single partition by name: SOS+CORE, ROFS1, ROFS2, ROFS3 |
| `replace` | Replace partition/ROM in-place (SOS+CORE or raw offset), recompute CRC32, optionally update VPL |
| `nalo` | Full NALO signature block analysis: 28 blocks in 4 groups, 1074-byte spacing |
| `vpl` | VPL operations: show, verify all files, update CRC after modification |

## Verification against real firmware

```
=== Tested on RM-596_111.040.1511_79u_prd.core.fpsx (164,275,602 bytes) ===

info:              26 partitions parsed, CRC32 54996cc0 matches VPL
verify:            PASS — CRC32 matches expected 54996cc0
verify (VPL):      6/6 files in directory verified OK
nalo:              28 NALO blocks in 4 groups of 7, spacing=1074 bytes
extract-partition: SOS+CORE extracted (32,505,856 bytes, CRC32=61aae7c1)
vpl show:          17 components listed with CRC, type, signed status
vpl verify:        6/6 files match expected CRC32
```

## TOC NAND Partition Map (26 entries)

```
RAP3NAND, SOS+PMML, SOS+DECOMP, PASUBTOC, PAPUBKEYS, GENIO_INIT,
SOS+IVE3A, SOS+IVE3B, SOS*UPDAPP, NPC, CCC, HWC, PARTNERC,
SUSD1, SUSD2, SOS*ENO, SOS*DSP0, LDSP, SOS*ISASW, SOS+CORE,
SOS,ROFS1, SOS,ROFS2, SOS,ROFS3, SOS-USER, SOS-PMM, SOS-CRASH
```

## Key Technical Details

- FPSX magic: `0xb2000002` (Elf2flash 12.05.000, CMT PI 103, BB5, XSR 1.6)
- TOC NAND starts at offset `0x8F0`, 32-byte entries (7-byte prefix + 12-byte name + offsets + flags)
- TOC offsets are NAND block addresses, not raw file offsets
- EPOCARM5ROM at file offset `0x70BED2` (iRomBase=0x80000000, iRomSize=32MB)
- 2 ROFx images in core FPSX
- NALO: 4 groups x 7 blocks, 1074-byte interval within groups
- VPL CRC32 uses standard zlib.crc32

## Usage

```bash
# Full analysis
python3 Tools/firmware/fpsx_toolkit.py info firmware.core.fpsx --json

# Verify integrity
python3 Tools/firmware/fpsx_toolkit.py verify firmware.core.fpsx --expected 54996cc0

# Extract kernel
python3 Tools/firmware/fpsx_toolkit.py extract-partition firmware.core.fpsx SOS+CORE -o kernel.bin

# Extract everything
python3 Tools/firmware/fpsx_toolkit.py extract firmware.core.fpsx -o ./extracted/ --rofs-files

# Modify and repack
python3 Tools/firmware/fpsx_toolkit.py replace input.fpsx SOS+CORE modded_kernel.bin output.fpsx --update-vpl file.vpl

# NALO analysis
python3 Tools/firmware/fpsx_toolkit.py nalo firmware.core.fpsx --hex --json

# VPL operations
python3 Tools/firmware/fpsx_toolkit.py vpl file.vpl show
python3 Tools/firmware/fpsx_toolkit.py vpl file.vpl verify
```
