# J1 — Nokia N8 Device Tree Source

**Date:** 2026-12-20
**Status:** COMPLETE — `Linux/kernel/n8.dts` (579 lines)

## Summary

Full DTS for Nokia N8-00 (RapuYama D2800 / ARM1176JZF-S), based on rapuyama-linux findings. Single file — no `.dtsi` split needed.

## Coverage

| Node | Peripheral | Address | Status |
|------|-----------|---------|--------|
| cpu@0 | ARM1176JZF-S 680MHz | — | ready |
| memory@11600000 | 234MB Linux RAM | 0x11600000 | ready |
| reserved-memory | earlycon + modem SHM | 0x1f000000, 0x1f8b0000 | ready |
| intc | Interrupt controller | 0x20400000 | ready |
| l2c | L220 cache | 0x20500000 | **disabled** (unverified on N8) |
| timer | ms tick + 32k counter | 0x20033780 | ready |
| gpio | 5 in/out + 2 out banks | 0x20031900 | ready |
| uart_bt | BT/console UART | 0x20025a00 | ready |
| watchdog | SoC + PMIC + PA_SWD | 0x20030700 | SoC+PMIC ready, **PA_SWD disabled** |
| modem | CMT keepalive | 0x20040000 | ready |
| usb_otg | MUSB OTG | 0x20038800 | ready (peripheral mode) |
| mmc1 | 16GB eMMC | 0x20032800 | ready |
| mmc2 | MicroSD slot | 0x20032900 | ready |
| mmc3 + wl1271 | WiFi SDIO | 0x20032a00 | ready (**WiFi confirmed by rapuyama**) |
| i2c0 | Main peripheral bus | 0x20032200 | ready |
| — touch@4a | Capacitive touch | I2C 0x4a | ready (pin TBD) |
| — accel@1d | LIS302DL | I2C 0x1d | **confirmed working** |
| — mag@f | AK8974 | I2C 0x0f | **confirmed working** |
| — light@38 | SFH7770 | I2C 0x38 | **confirmed working** |
| — audio@60 | TPA6130A2 amp | I2C 0x60 | ready |
| — nfc@28 | PN544 | I2C 0x28 | **disabled** (address TBD) |
| i2c3 | HS I2C bus | 0x20032500 | ready |
| — charger@6b | BQ24153 | I2C 0x6b | ready |
| battery | Gazoo ADC | — | ready |
| mcbsp2 | I2S audio | 0x20025c00 | ready (base TBD) |
| videocore | BCM2727 display | 0x20025800 | ready (360x640 nHD) |
| hdmi | Mini HDMI | — | **disabled** (needs VC init) |
| gps | RapuYama integrated | ISI | **disabled** (needs ISI reverse) |
| fm-radio | TI BTFM | — | **disabled** |
| camera-rear | 12MP + IVE3 | — | **disabled** |
| camera-front | VGA | — | **disabled** |
| gpio-keys | Vol+/Vol-/Camera | GPIO 50-52 | ready (pins TBD) |
| vibrator | GPIO motor | GPIO 60 | ready (pin TBD) |
| leds | Notification LED | GPIO 61 | ready (pin TBD) |

## Unknowns (need hardware verification)

1. **PA_SWD pet address** — E6 is 0xc6262b38, N8 firmware has a different address
2. **L220 cache controller** — 0x20500000 unverified on N8
3. **MMC3 (WiFi) base** — estimated at 0x20032a00 from stride pattern
4. **McBSP2 base** — estimated at 0x20025c00
5. **Exact GPIO pins** for touch IRQ, volume buttons, camera button, vibrator, LED, NFC, WiFi IRQ
6. **Touch controller model** — likely Atmel mXT or Synaptics, I2C address 0x4a TBD
7. **NFC controller model/address** — PN544 at 0x28 is a guess
8. **HDMI init sequence** — requires VideoCore firmware reverse engineering

## Memory Map

```
0x10000000 - 0x101fffff  bootloader reserved
0x10200000 - 0x1047ffff  BB5 CDSP (baseband DSP)
0x10480000 - 0x1077ffff  BB5 CMCU (modem MCU firmware)
0x108c0000 - 0x10900000  PRIMAPP/NPC/CCC/HWC/LDSP/GENIO_INIT
0x11525000 - 0x11526fff  shared memory (modem <-> ARM)
0x11600000 - 0x1fffffff  Linux kernel + userspace (~234 MB)
0x1f000000 - 0x1f0fffff  RAM earlycon buffer (1 MB, survives reset)
0x1f8b0000 - 0x1fcfcfff  modem SHM (kept mapped, NOT no-map)
0x1ffe0000 - 0x1fffffff  modem SHM tail
```
