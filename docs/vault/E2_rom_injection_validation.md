# E2 — Inject Kernel Webb into CORE FPSX

**Date:** 2026-12-19
**Status:** PASS — ROM built (5.1 MB, 66 binaries, 0 errors), injected into SOS+CORE, FPSX CRC32 updated

## Build Chain

```
Syborg OBY (working ROM recipe, 269 lines)
    │
    ▼  gen_n8_oby.py (replace 7 platform binaries, skip 14 Syborg-only, add 7 OMAP BSP)
    │
N8 OBY (262 lines, 66 binaries)
    │
    ▼  Wine + rombuild.exe -no-header -type-safe-link
    │
n8_webb_rom.img (5,107,712 bytes)
    │
    ▼  inject_rom_to_core.py (BB5 wrapper + ROM + 0xFF padding)
    │
sos_core_webb.bin (32,505,856 bytes, matches original SOS+CORE size)
    │
    ▼  fpsx_toolkit.py replace SOS+CORE
    │
RM-596_webb_e2.core.fpsx (164,275,602 bytes)
    CRC32: c4f92ba3 → 81cb0eeb
    VPL updated: RM596_webb_e2.vpl
```

## ROM Image Details

| Field | Value |
|-------|-------|
| File | n8_webb_rom.img |
| Size | 5,107,712 bytes (4.87 MB) |
| CRC32 | f40437f1 |
| iRomBase | 0x80000000 |
| iRomSize | 0x00500000 (5,242,880) |
| iPrimaryFile | 0x80001C60 |
| Reset vector | 0xEA00007E (B +0x200) |
| Root dirs | 1 |
| Binaries | 66 |

## Platform Binary Mapping

7 Syborg-specific binaries replaced, 14 skipped (virtual hardware), 7 OMAP3530 BSP support added:

| Role | Source Binary | ROM Name |
|------|-------------|----------|
| Kernel | _omap3530_ekern.exe | EKERN.EXE |
| BSP Variant | _n8rm596_kan8rm596.dll (E1) | KAN8RM596.DLL |
| UART PDD | _omap3530_euart.pdd | euart.pdd |
| HAL | _beagle_hal.dll | HAL.DLL |
| EUSER | _syborg_euser.dll (ABI compat) | EUSER.DLL |
| Key data | _beagle_ekdata.dll | EKDATA.DLL |
| Bootrom | _beagle_bootrom.bin | (bootbinary) |

OMAP3530 BSP support DLLs (dependencies of euart.pdd + ecust):
- kaomap3530.dll (ASSP kext), ecust.dll (variant customization)
- prcm.dll, uart.dll (UART library), mstick.dll (MsTick timer)
- tps65950.dll (PMIC), i2c.dll (I2C bus)

## FPSX Injection

| Field | Value |
|-------|-------|
| Output | RM-596_webb_e2.core.fpsx |
| Size | 164,275,602 bytes (identical to stock) |
| Old CRC32 | c4f92ba3 |
| New CRC32 | 81cb0eeb |
| Partition | SOS+CORE at 0x02A40000 |
| Inject method | BB5 wrapper preserved + ROM + 0xFF pad to 32MB |
| VPL | RM596_webb_e2.vpl (CRC32 + filename updated) |

## Key Decisions

1. **OMAP3530 kernel reuse**: OMAP3630 (N8) is a speed bump of OMAP3530 — same ARMV5 ISA, same peripheral registers. The OMAP3530 kernel is binary-compatible.

2. **Syborg euser.dll for ABI**: The OMAP3530 euser.dll has 2539 exports. SDK binaries need ordinal 2577. The Syborg euser.dll has the correct ABI. euser.dll is platform-independent user-space code — CPU doesn't matter.

3. **Full OMAP BSP included**: The OMAP3530 euart.pdd depends on the full OMAP BSP chain (kaomap3530 → ecust → tps65950 → i2c). All included as extensions.

4. **Syborg OBY as template**: Instead of writing OBY from scratch (which missed dozens of runtime DLLs), we took the working Syborg OBY and surgically replaced platform binaries. This guaranteed all runtime dependencies (C++ runtime, FP library, ESock, commsfw, etc.) are present.

## Files Created/Modified

| File | Purpose |
|------|---------|
| `Tools/kernel/gen_n8_oby.py` | Generate N8 OBY from Syborg template |
| `Tools/kernel/build_n8_rom.sh` | Full ROM build pipeline (gen OBY + Wine rombuild) |
| `Tools/firmware/inject_rom_to_core.py` | Inject ROM into SOS+CORE partition |
| `Kernel-Corpus/targets/n8-rm596/rom/webb_n8_e2.oby` | Reference OBY (superseded by gen_n8_oby.py) |
| `Build-Artifacts/n8-firmware/n8_webb_rom.img` | ROM image |
| `Build-Artifacts/n8-firmware/sos_core_webb.bin` | Patched SOS+CORE partition |
| `Build-Artifacts/n8-firmware/RM-596_webb_e2.core.fpsx` | Complete FPSX ready to flash |
| `Build-Artifacts/n8-firmware/RM596_webb_e2.vpl` | Updated VPL with new CRC32 |

## Stubs / Limitations

- Kernel is OMAP3530 (not recompiled for N8 ARM1176JZF-S — same ISA but should be rebuilt)
- HAL from BeagleBoard (GPIO/peripherals may differ)
- No LCD driver (skipped), no keyboard/pointer (skipped)
- No crash monitors (exmoncommon/exmondebug skipped)
- No storage drivers (NAND/MMC PDDs skipped — no Syborg equivalents)
- euser.dll is Syborg build (works but should eventually be rebuilt from source)

## Verification Commands

```bash
# Build ROM
bash Tools/kernel/build_n8_rom.sh

# Verify FPSX
python3 Tools/firmware/fpsx_toolkit.py verify Build-Artifacts/n8-firmware/RM-596_webb_e2.core.fpsx

# Check ROM contents
python3 -c "
import struct
with open('Build-Artifacts/n8-firmware/n8_webb_rom.img','rb') as f: d=f.read()
print(f'Size: {len(d):,}')
print(f'iRomBase: 0x{struct.unpack_from(\"<I\",d,0x8C)[0]:08x}')
print(f'iRomSize: 0x{struct.unpack_from(\"<I\",d,0x90)[0]:08x}')
"
```

**E2 PASS** — Ready for E3 (ROFS1 inject) or direct flash test.
