# J4 — Nokia N95 Linux Kernel

**Date:** 2026-12-20
**Status:** COMPLETE — config + DTS + build script + handoff code

## Summary

N95 (OMAP2420/ARMv6/64MB) full kernel preparation for WebbOS.

## Deliverables

| File | Size | Description |
|------|------|-------------|
| `Linux/kernel/n95_omap2420.config` | 7K | Kernel config: OMAP2420, ARMv6, 64MB RAM, WL1251, -Os |
| `Linux/kernel/n95.dts` | 11K | Full device tree: OMAP2420 peripherals, WL1251, D-pad, keypad |
| `Linux/kernel/build_n95_kernel.sh` | 3K | Build script: zImage + DTB + modules |
| `Linux/kernel/n95_qemu_realview.config` | 109K | QEMU test config (RealView/ARMv6) |
| `Linux/handoff/n95boot.cpp` | 11K | Symbian handoff code (OMAP2420 memory map) |
| `Linux/handoff/n95boot_asm.S` | 2.4K | ARM1136 trampoline (same ISA as N8) |

## Key Differences from N8

| Aspect | N8 | N95 |
|--------|----|----|
| SoC | RapuYama (OMAP3630-like) | TI OMAP 2420 |
| CPU | ARM1176JZF-S (ARMv6K) | ARM1136JF-S (ARMv6) |
| RAM | 256 MB (93 MB usable) | 64 MB (all usable) |
| PHYS_OFFSET | 0x11600000 | 0x80000000 |
| WiFi | WL1271 | WL1251 |
| Display | 360x640 capacitive | 240x320 D-pad |
| Touch | Yes | No |
| L2 cache | L220 256K | None |
| NEON | No (ARM1176) | No (ARM1136) |
| Watchdog | Custom (SoC+PMIC+PA_SWD) | Standard OMAP2 WDT |
| Boot chain | X-Loader→NOLO→Symbian | NOLO→Symbian |

## N95 Config Highlights

- `-Os` throughout (optimize for size, 64 MB RAM)
- ZRAM mandatory (lz4 compressed swap)
- No CMA (can't afford memory reservation)
- BPF disabled (saves kernel memory)
- Bluetooth as modules (not built-in)
- LOG_BUF_SHIFT=14 (16K vs N8's 128K)
- No BTRFS, FUSE, overlay (space)
- Keyboard GPIO matrix for numeric keypad

## DTS Coverage

- CPU (ARM1136JF-S @ 332 MHz)
- 64 MB SDRAM at 0x80000000
- 3 UARTs (modem, BT, console)
- 4 GPIO banks (128 GPIOs)
- 2 I2C buses (sensors/codec, camera)
- SPI (LCD controller)
- 2 MMC (NAND+microSD, WiFi SDIO)
- USB OTG (MUSB peripheral)
- McBSP2 (I2S audio)
- DSS framebuffer (240x320)
- OMAP2 watchdog
- GPMC (NAND flash)
- GPIO keys: D-pad (5-way), softkeys, camera, volume, power, call
- Numeric keypad matrix (4×5)
- GPS, FM radio, cameras (disabled, need RE)

## Build

```bash
chmod +x Linux/kernel/build_n95_kernel.sh
./Linux/kernel/build_n95_kernel.sh
# Output: Linux/build-n95/arch/arm/boot/zImage + n95.dtb
```

## Constraints

- 64 MB RAM: kernel + initramfs must fit in ~48 MB
- zImage target: under 2.5 MB with -Os
- Initramfs: strip NetHunter tools for N95 (keep only essentials)
- No L2 cache: performance ~30% lower than N8
- 332 MHz clock: about half N8's 680 MHz
