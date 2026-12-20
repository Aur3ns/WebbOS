# J2 — WL1271 WiFi Kernel Module Cross-Compilation

**Date:** 2026-12-20
**Status:** PASS — 3 kernel modules compiled + 7 firmware blobs staged

## Kernel Modules (ARM EABI5, stripped)

| Module | Size | Function |
|--------|------|----------|
| `wlcore.ko` | 187K | TI WLAN core framework (cfg80211/mac80211 interface) |
| `wl12xx.ko` | 32K | WL1271/1273/1281/1283 chipset driver |
| `wlcore_sdio.ko` | 14K | SDIO transport for wlcore |

**Load order:** wlcore → wlcore_sdio → wl12xx

**Kernel:** Linux 6.12.123, ARM EABI5, built against full kernel tree
**Config:** CONFIG_WLCORE=m, CONFIG_WL12XX=m, CONFIG_WLCORE_SDIO=m, CONFIG_CFG80211=y, CONFIG_MAC80211=y

## Firmware Blobs (from linux-firmware)

| File | Size | Purpose |
|------|------|---------|
| `wl127x-fw-4-mr.bin` | 255K | Multi-role firmware v4 |
| `wl127x-fw-4-plt.bin` | 256K | PLT firmware v4 |
| `wl127x-fw-4-sr.bin` | 271K | Single-role firmware v4 |
| `wl127x-fw-5-mr.bin` | 349K | Multi-role firmware v5 |
| `wl127x-fw-5-plt.bin` | 338K | PLT firmware v5 |
| `wl127x-fw-5-sr.bin` | 356K | Single-role firmware v5 |
| `wl127x-nvs.bin` | 912B | NVS calibration data (device-specific, needs N8 calibration on HW) |

## Load Script: `Linux/scripts/load_wifi.sh`

Full WiFi management: `load_wifi.sh {up|down|scan|connect <ssid> [pass]|status}`
- WPA2-PSK via wpa_supplicant, DHCP via udhcpc
- Module load/unload in correct order
- Network scanning, status reporting

## Build Notes

```bash
# Space-free build path needed (kernel Makefile rejects spaces in path)
cp -a Linux/kernel/linux-6.12.123 /tmp/webb-kbuild/linux

# Key fix: CONFIG_NETDEVICES=y was missing, blocking entire WLAN menu
./scripts/config --enable CONFIG_NETDEVICES CONFIG_WLAN CONFIG_WLAN_VENDOR_TI
./scripts/config --module CONFIG_WL12XX CONFIG_WLCORE CONFIG_WLCORE_SDIO

# Full kernel build needed for Module.symvers
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- -j$(nproc)
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- M=drivers/net/wireless/ti -j$(nproc)
arm-linux-gnueabi-strip --strip-debug *.ko  # 5.2MB→187K, 2MB→32K, 415K→14K
```

## File Locations

- Modules: `Linux/build/modules/lib/modules/6.12.123/kernel/drivers/net/wireless/ti/`
- Firmware: `Linux/firmware/ti-connectivity/`
- Script: `Linux/scripts/load_wifi.sh`
- modules.dep: `Linux/build/modules/lib/modules/6.12.123/modules.dep`

## Initramfs Integration

Add ~2MB to initramfs:
1. Copy modules to `lib/modules/$(uname -r)/kernel/drivers/net/wireless/ti/`
2. Copy firmware to `lib/firmware/ti-connectivity/`
3. Copy `load_wifi.sh` to `/usr/sbin/`
4. Add `load_wifi.sh up` to rcS after network init

## Hardware Notes

- Nokia N8: TI WL1271 on SDIO (MMC3 on OMAP3630)
- rapuyama-linux confirms WPA2 + DHCP works with this chip
- NVS calibration needs extraction from actual device (MAC, TX power tables)
- QEMU: modules load OK, no wlan0 (no SDIO bus emulation) — validation is hardware-only
- N95: uses TI WL1251 instead — separate module (wl1251.ko), same build process
