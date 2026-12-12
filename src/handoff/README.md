# Nokia N8 — Symbian→Linux Handoff (n8boot)

## Boot Chain

```
OMAP bootrom ─→ X-Loader (RSA signed) ─→ NOLO ─→ Symbian EKA2
                                                      │
                                                      ▼
                                               n8boot.exe loads:
                                               ├── zImage (kernel)
                                               ├── n8.dtb (device tree)
                                               └── initramfs.cpio.gz
                                                      │
                                                      ▼
                                               n8boot_ldd.ldd
                                               (supervisor mode)
                                                      │
                                               1. Copy to phys RAM
                                               2. Pet watchdogs
                                               3. Flush caches
                                               4. Disable MMU
                                               5. ARM boot protocol
                                                      │
                                                      ▼
                                               Linux kernel boots
                                               (POINT OF NO RETURN)
```

## Memory Layout

```
Physical Address   Size       Contents
─────────────────────────────────────────────
0x10000000         2 MB       Bootloader reserved
0x10200000         2.5 MB     BB5 CDSP (baseband DSP)
0x10480000         3 MB       BB5 CMCU (modem MCU FW)
0x108C0000         256 KB     PRIMAPP/NPC/HWC/LDSP
0x11525000         8 KB       Modem <-> ARM shared mem
─────────────────────────────────────────────
0x11600000         PHYS_OFFSET (Linux RAM starts here)
0x11604000         16 KB      Trampoline code
0x11608000         ~5 MB      zImage (kernel)
0x12400000         ~64 KB     Device tree blob
0x12500000         ~32 MB     Initramfs
─────────────────────────────────────────────
0x1F000000         1 MB       RAM earlycon buffer
0x1F8B0000         ~4 MB      Modem SHM (kept mapped)
0x20000000                    End of RAM (256 MB)
```

## Files

| File | Type | Purpose |
|------|------|---------|
| `n8boot.cpp` | Symbian EXE | Loads files, calls LDD, manages handoff |
| `n8boot_ldd.cpp` | Symbian LDD | Kernel-side: phys mem write, cache flush, jump |
| `n8boot_asm.S` | ARM assembly | Position-independent trampoline (ARMv6K) |
| `watchdog_pet.cpp` | Symbian EXE | Keeps phone alive by petting 3 watchdogs |
| `n8boot.mmp` | Build file | MMP for all 3 targets |

## Build

Requires Symbian^3 SDK or S60 5th Edition SDK with GCCE toolchain:

```
cd Linux/handoff
bldmake bldfiles
abld build gcce urel
```

Or with Raptor (SBS):
```
sbs -b bld.inf -c arm.v5.urel.gcce4_4_1
```

## Deploy

1. Sign n8boot.exe and n8boot_ldd.ldd with Open Signed Online (developer cert) or use CFW (Reborn/yamaCFW)
2. Place files on phone:
   ```
   E:\linux\zImage
   E:\linux\n8.dtb
   E:\linux\initramfs.cpio.gz
   E:\sys\bin\n8boot.exe
   E:\sys\bin\n8boot_ldd.ldd
   ```
3. Install n8boot.sis (or run directly on CFW)
4. Launch n8boot — phone boots into Linux

## Watchdogs

| Watchdog | Timeout | Address | Method |
|----------|---------|---------|--------|
| SoC WDT | 13s | 0x200336C4 | Direct register write |
| PMIC (Gazoo) | 48s | CBUS dev1 reg 0x17 | CBUS protocol |
| PA_SWD (modem) | 240s | TBD | MCE ISI message |

**PA_SWD is the main blocker.** The modem resets the entire SoC if not petted. Options:
1. Find the ISI message to pet it from Linux
2. Disable the modem entirely (we don't use GSM/3G)
3. Hardware mod (desolder modem, last resort)

## Hardware Verification Needed

- [ ] Physical→Virtual mapping offset (0xB0000000 from E6, unverified on N8)
- [ ] Exact watchdog register addresses on N8 silicon
- [ ] PA_SWD pet mechanism (ISI address, message format)
- [ ] Whether NALO blocks modified CORE flash
- [ ] Trampoline execution (does Symbian's 1:1 section mapping survive our code?)
