# E1 — BSP N8 ROM Build Validation

**Date:** 2026-12-19
**Status:** PASS — DLL compiles, links, 31 exports

## Build Output

```
_n8rm596_kan8rm596.dll  9078 bytes  (E32Image, compressed)
_n8rm596_kan8rm596.dll.sym  302254 bytes  (ELF before elf2e32)
```

## Architecture Decision

**Combined ASSP+Variant in single DLL** (type `var`), identical to Syborg pattern.
- Avoids cross-DLL typeinfo/RTTI linking issues
- Single `VariantInitialise()` entry point returns `N8Variant` (inherits `N8Assp` → `Asic`)

Previous 2-DLL approach (separate `kext` ASSP + `var` variant) failed on:
- `typeinfo for N8Assp` not exported from DSO (elf2e32 only exports EXPORT_C functions)
- DSO not auto-copied to `epoc32/release/armv5/lib/` by SBS for unfrozen exports

## Files (all in `Kernel-Corpus/targets/n8-rm596/`)

| File | Lines | Purpose |
|------|-------|---------|
| `kan8rm596.mmp` | 25 | Combined MMP (like Syborg kasyborg.mmp) |
| `bld.inf` | 7 | Single MMP reference |
| `variant.mmh` | ~160 | ARM1176JZF-S + OMAP3630 config + naming macros |
| `assp/inc/assp.mmh` | ~18 | ASSP-specific macros (included by variant.mmh) |
| `assp/inc/n8rm596_assp_priv.h` | 103 | INTC registers, N8Interrupt, N8Assp classes |
| `assp/src/interrupts.cpp` | 183 | OMAP3630 INTC driver — 96 flat IRQs |
| `assp/src/assp.cpp` | 94 | ASSP init, CPU ID, NanoWait, 680MHz hardcoded |
| `assp/src/register.cpp` | 63 | AsspRegister::Modify* spinlock-protected |
| `variant/inc/n8rm596_variant.h` | 93 | UART defs, N8Variant class (all Asic virtuals) |
| `variant/src/variant.cpp` | ~235 | UART3 debug, Idle (WFI), HAL, USB/ext-int stubs |

## Exported Symbols (31 total)

```
AsicInitialise, VariantInitialise
N8Assp: C1, C2, Init1, Init3, MsTickPeriod, NanoWaitCalibration,
        ProcessorPeriodInPs, GetXtalFrequency, StartupReason, DebugPortNumber
N8Interrupt: IsInterruptEnabled
AsspRegister: Modify8, Modify16, Modify32, Modify64, Read64, Write64
Interrupt: Bind, Unbind, Enable, Disable, Clear, SetPriority
Variant: UartInit, PowerReset, Switches, GetMsTickPeriod, BaseLinAddress, MarkDebugPortOff
```

## Build Issues Fixed

1. **CPP `##` token pasting** — `_n8rm596_##name##.##ext` → split into `AsspTargetName(name)` + `.ext` (Syborg pattern)
2. **AsspRegister redefinition** — removed duplicate class from our header (SDK has it)
3. **TSpinLock default constructor** — always pass order enum
4. **Abstract N8Variant** — added `Init2AP()`, `SystemTimeInSecondsFrom2000()`, `SetSystemTimeInSecondsFrom2000()`
5. **typeinfo cross-DLL** — merged into single DLL
6. **ArmWaitForInterrupt undefined** — replaced with inline `mcr p15,0,r0,c7,c0,4`
7. **DebugPortNumber not exported** — added `EXPORT_C`

## Stubs / TODOs

- **PRCM**: clocks hardcoded (680MHz ARM, 332MHz CORE, 26MHz SYS)
- **GPT2 MsTick timer**: stubbed at 1000µs
- **SystemTime**: returns 0 (needs RTC or modem time)
- **USB**: all returns KErrNone (no actual USB init)
- **External interrupts**: none exposed (N8 doesn't have board-level external IRQ mux)

## Verification

```
$ ls -la Kernel-Corpus/src/epoc32/release/armv5/udeb/_n8rm596_kan8rm596.dll
-rw-rw-r-- 1 aur3ns aur3ns 9078 Dec 19 16:55 _n8rm596_kan8rm596.dll

$ arm-none-symbianelf-nm .sym | grep " T " | wc -l
31
```

**E1 PASS** — ready for E2 (inject into CORE FPSX).
