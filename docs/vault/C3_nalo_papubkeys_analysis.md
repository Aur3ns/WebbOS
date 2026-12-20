# C3 — NALO + PAPUBKEYS Deep Analysis

**Date:** 2026-12-19
**Status:** COMPLETE
**Verdict:** SOS+CORE and ROFS are UNPROTECTED — modification requires CRC32 recalc only

## NALO Block Structure

28 blocks total, 4 groups × 7 blocks, spaced at 1074-byte intervals.

```
Block layout (1074 bytes):
  +0:    'NALO' magic (4 bytes)
  +4:    Flags 0x0080 (8 bytes)
  +12:   Reserved zeros (492 bytes)
  +504:  RSA-1024 signature (128 bytes, high entropy)
  +632:  ARM code fragment (64 bytes, real opcodes)
  +696:  Zero padding (8 bytes)
  +704:  Partition name (ASCII, null-terminated)
  +716:  NAND metadata (address, size, flags)
  +822:  Reserved zeros (236 bytes)
  +1058: Tail metadata (16 bytes)
```

## NALO Protection Map

| Group | Blocks | Partition | Purpose | Protected? |
|-------|--------|-----------|---------|------------|
| 0 | 0-6 | ADA | Authentication Data Area | **RSA-1024** |
| 1 | 7-13 | RAP3NAND | 1st stage NAND bootloader | **RSA-1024** |
| 2 | 14-20 | SOS+PMML | Power Management Loader | **RSA-1024** |
| 3 | 21-27 | SOS+DECOMP | Decompression engine | **RSA-1024** |

**NOT protected by NALO (no signatures):**
- SOS+CORE — Symbian kernel + ROM
- SOS,ROFS1 — Main filesystem (2888 files)
- SOS,ROFS2/3 — Locale/operator
- SOS+IVE3A/B — Camera firmware
- SOS*ENO — Modem firmware
- SOS*DSP0 — DSP baseband
- PAPUBKEYS, GENIO_INIT, LDSP, SOS+SASW, SOS-USER, SOS-PMM

## PAPUBKEYS Analysis

- 7 UPAP certificates: "RAP Certificate 103 v1"
- 42 OPKI descriptors with "HASHHASHHASH" placeholders
- Nokia OPKI proprietary format (not X.509)
- Purpose: firmware UPDATE authentication by Phoenix flash tool
- NOT used in boot chain verification

## Boot Chain Security Model

```
OMAP BootROM ──RSA──→ X-Loader ──RSA──→ NOLO (RAP3NAND, NALO-protected)
                                            │
                                            ├──CRC32 only──→ SOS+CORE (kernel)
                                            ├──no check──→ SOS,ROFS1
                                            ├──no check──→ SOS,ROFS2/3
                                            └──no check──→ everything else
```

NOLO loads SOS+CORE without signature verification. CRC32 is integrity, not security.

## Modification Strategy

1. Extract SOS+CORE from FPSX
2. Modify kernel/ROFS1 (strip DRM+SMS, add Webb components)
3. Recalculate CRC32 (Python `zlib.crc32`)
4. Repack into FPSX
5. Flash via 0xFFFF or direct NAND (bypasses Phoenix PAPUBKEYS check)

Risk: LOW — USB dead mode allows recovery reflash to stock

## Key Finding

The NALO RSA-1024 signatures protect ONLY the early boot chain (ADA, RAP3NAND, PMML, DECOMP).
We never need to touch those components. Everything we want to modify (kernel, ROFS, drivers)
is protected by CRC32 only. Zero crypto barriers to full firmware modification.

## Files

- FPSX: `RM-596_111.040.1511_79u_prd.core.fpsx`
- Toolkit: `Tools/firmware/fpsx_toolkit.py` (nalo subcommand)
- ROFS extractor: `Tools/firmware/rofs_extractor.py`
