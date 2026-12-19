#!/bin/sh
# ============================================================================
# WebbOS Hardware Validation Suite
# Run on the Nokia N8 after Linux boot to verify every subsystem
# Usage: sh hw_validate.sh [--full]
# ============================================================================

PASS=0
FAIL=0
WARN=0
FULL="${1:-}"

pass() { PASS=$((PASS+1)); printf "  [\033[32mPASS\033[0m] %s\n" "$1"; }
fail() { FAIL=$((FAIL+1)); printf "  [\033[31mFAIL\033[0m] %s\n" "$1"; }
warn() { WARN=$((WARN+1)); printf "  [\033[33mWARN\033[0m] %s\n" "$1"; }

section() { printf "\n\033[1;36m=== %s ===\033[0m\n" "$1"; }

section "CPU / SoC"
if grep -q "OMAP3630\|ARM1176\|Cortex-A8\|v7l" /proc/cpuinfo 2>/dev/null; then
    CPU=$(grep "^model name\|^Processor\|^Hardware" /proc/cpuinfo | head -1)
    pass "CPU detected: $CPU"
else
    warn "CPU identification unclear"
    cat /proc/cpuinfo 2>/dev/null | head -5
fi

BOGOMIPS=$(grep -o "BogoMIPS.*" /proc/cpuinfo | head -1)
[ -n "$BOGOMIPS" ] && pass "$BOGOMIPS" || warn "BogoMIPS not found"

section "Memory"
TOTAL=$(grep MemTotal /proc/meminfo 2>/dev/null | awk '{print $2}')
FREE=$(grep MemAvailable /proc/meminfo 2>/dev/null | awk '{print $2}')
if [ -n "$TOTAL" ]; then
    TOTAL_MB=$((TOTAL / 1024))
    FREE_MB=$((FREE / 1024))
    pass "RAM: ${TOTAL_MB}MB total, ${FREE_MB}MB available"
    [ "$TOTAL_MB" -lt 80 ] && warn "Very low RAM — ZRAM swap essential"
else
    fail "Cannot read /proc/meminfo"
fi

if [ -f /sys/block/zram0/disksize ]; then
    ZRAM=$(($(cat /sys/block/zram0/disksize) / 1048576))
    pass "ZRAM: ${ZRAM}MB configured"
else
    warn "ZRAM not active"
fi

section "Storage"
for DEV in mmcblk0 mmcblk1; do
    if [ -b "/dev/$DEV" ]; then
        SZ=$(cat "/sys/block/$DEV/size" 2>/dev/null)
        SZ_MB=$((SZ / 2048))
        pass "/dev/$DEV: ${SZ_MB}MB"
        # List partitions
        for P in /sys/block/$DEV/${DEV}p*; do
            [ -d "$P" ] || continue
            PSZ=$(($(cat "$P/size") / 2048))
            PN=$(basename "$P")
            pass "  $PN: ${PSZ}MB"
        done
    fi
done
[ ! -b /dev/mmcblk0 ] && [ ! -b /dev/mmcblk1 ] && fail "No MMC block device found"

section "Display"
if [ -d /dev/fb0 ] || [ -c /dev/fb0 ]; then
    FBINFO=$(cat /sys/class/graphics/fb0/virtual_size 2>/dev/null)
    pass "Framebuffer: /dev/fb0 ($FBINFO)"
    BPP=$(cat /sys/class/graphics/fb0/bits_per_pixel 2>/dev/null)
    [ -n "$BPP" ] && pass "  Depth: ${BPP}bpp"
else
    warn "No framebuffer at /dev/fb0"
fi

if [ -d /sys/class/drm ]; then
    for CARD in /sys/class/drm/card*-*; do
        [ -d "$CARD" ] || continue
        STATUS=$(cat "$CARD/status" 2>/dev/null)
        pass "DRM: $(basename $CARD) — $STATUS"
    done
fi

section "Touchscreen"
TOUCH_FOUND=0
for EV in /sys/class/input/event*; do
    NAME=$(cat "$EV/device/name" 2>/dev/null)
    case "$NAME" in
        *[Tt]ouch*|*[Tt]s*|*capacitive*)
            pass "Touch: $NAME ($(basename $EV))"
            TOUCH_FOUND=1
            ;;
    esac
done
[ "$TOUCH_FOUND" = "0" ] && warn "No touchscreen input device detected"

section "WiFi"
if [ -d /sys/class/net/wlan0 ]; then
    MAC=$(cat /sys/class/net/wlan0/address 2>/dev/null)
    STATE=$(cat /sys/class/net/wlan0/operstate 2>/dev/null)
    pass "WiFi: wlan0 [$MAC] state=$STATE"

    # Check driver
    DRIVER=$(readlink /sys/class/net/wlan0/device/driver 2>/dev/null | xargs basename 2>/dev/null)
    [ -n "$DRIVER" ] && pass "  Driver: $DRIVER"

    # Check if wl12xx module is loaded
    if lsmod 2>/dev/null | grep -q wl12xx; then
        pass "  wl12xx module loaded"
    elif lsmod 2>/dev/null | grep -q wlcore; then
        pass "  wlcore module loaded"
    else
        warn "  wl12xx/wlcore not in lsmod"
    fi

    # Scan test
    if [ "$FULL" = "--full" ]; then
        if command -v iw >/dev/null 2>&1; then
            NETS=$(iw wlan0 scan 2>/dev/null | grep -c "^BSS")
            [ "$NETS" -gt 0 ] && pass "  Scan: $NETS networks found" || warn "  Scan returned 0 networks"
        fi
    fi
else
    fail "WiFi: wlan0 not found"
    # Check if module exists but not loaded
    if find /lib/modules -name "wl12xx*.ko" 2>/dev/null | grep -q .; then
        warn "  wl12xx module exists — try: modprobe wl12xx_sdio"
    fi
fi

section "Bluetooth"
if [ -d /sys/class/bluetooth/hci0 ]; then
    BT_ADDR=$(cat /sys/class/bluetooth/hci0/address 2>/dev/null)
    pass "Bluetooth: hci0 [$BT_ADDR]"
    BT_TYPE=$(cat /sys/class/bluetooth/hci0/type 2>/dev/null)
    [ -n "$BT_TYPE" ] && pass "  Type: $BT_TYPE"
else
    warn "Bluetooth: hci0 not found"
fi

section "Audio"
if [ -d /proc/asound ]; then
    CARDS=$(cat /proc/asound/cards 2>/dev/null)
    if [ -n "$CARDS" ]; then
        pass "ALSA sound cards:"
        echo "$CARDS" | while read -r line; do
            [ -n "$line" ] && pass "  $line"
        done
    else
        warn "ALSA: no sound cards"
    fi
else
    warn "ALSA: /proc/asound not present"
fi

# Check TPA6130A2 amp
if [ -d /sys/bus/i2c/drivers/tpa6130a2 ]; then
    pass "TPA6130A2 headphone amp driver loaded"
fi

section "USB"
if [ -d /sys/class/udc ]; then
    for UDC in /sys/class/udc/*; do
        [ -d "$UDC" ] || continue
        STATE=$(cat "$UDC/state" 2>/dev/null)
        pass "USB gadget: $(basename $UDC) state=$STATE"
    done
fi

if lsusb >/dev/null 2>&1; then
    USB_COUNT=$(lsusb 2>/dev/null | wc -l)
    pass "USB host: $USB_COUNT devices"
fi

section "Sensors (I2C/IIO)"
# I2C bus scan
if [ -d /sys/bus/i2c/devices ]; then
    I2C_COUNT=$(ls /sys/bus/i2c/devices/ 2>/dev/null | wc -l)
    pass "I2C: $I2C_COUNT devices"
    for DEV in /sys/bus/i2c/devices/*; do
        NAME=$(cat "$DEV/name" 2>/dev/null)
        [ -n "$NAME" ] && [ "$NAME" != "dummy" ] && pass "  $(basename $DEV): $NAME"
    done
fi

# IIO sensors
if [ -d /sys/bus/iio ]; then
    for IIO in /sys/bus/iio/devices/iio:device*; do
        [ -d "$IIO" ] || continue
        NAME=$(cat "$IIO/name" 2>/dev/null)
        pass "IIO sensor: $NAME"
    done
fi

section "GPS"
GPS_FOUND=0
for TTY in /dev/ttyO* /dev/ttyS*; do
    [ -c "$TTY" ] || continue
    # Try to read a NMEA sentence (1 second timeout)
    if [ "$FULL" = "--full" ]; then
        NMEA=$(timeout 2 cat "$TTY" 2>/dev/null | head -1)
        if echo "$NMEA" | grep -q '^\$G'; then
            pass "GPS: NMEA on $TTY"
            GPS_FOUND=1
            break
        fi
    fi
done
[ "$GPS_FOUND" = "0" ] && [ "$FULL" = "--full" ] && warn "GPS: no NMEA data detected"
[ "$FULL" != "--full" ] && warn "GPS: skip (use --full to probe UARTs)"

section "HDMI"
HDMI_FOUND=0
for CONN in /sys/class/drm/card*-HDMI*; do
    [ -d "$CONN" ] || continue
    STATUS=$(cat "$CONN/status" 2>/dev/null)
    pass "HDMI: $(basename $CONN) — $STATUS"
    HDMI_FOUND=1
done
[ "$HDMI_FOUND" = "0" ] && warn "HDMI: no DRM connector found"

# Check SiI9022
if [ -d /sys/bus/i2c/drivers/sii902x ]; then
    pass "SiI9022 HDMI transmitter driver loaded"
fi

section "LEDs"
for LED in /sys/class/leds/*; do
    [ -d "$LED" ] || continue
    BRIGHT=$(cat "$LED/brightness" 2>/dev/null)
    MAX=$(cat "$LED/max_brightness" 2>/dev/null)
    pass "LED: $(basename $LED) ($BRIGHT/$MAX)"
done

section "NFC"
if [ -d /sys/class/nfc ]; then
    for NFC in /sys/class/nfc/nfc*; do
        [ -d "$NFC" ] || continue
        pass "NFC: $(basename $NFC)"
    done
else
    warn "NFC: not detected"
fi

section "Power / Battery"
if [ -d /sys/class/power_supply ]; then
    for PS in /sys/class/power_supply/*; do
        [ -d "$PS" ] || continue
        TYPE=$(cat "$PS/type" 2>/dev/null)
        STATUS=$(cat "$PS/status" 2>/dev/null)
        CAP=$(cat "$PS/capacity" 2>/dev/null)
        VOLT=$(cat "$PS/voltage_now" 2>/dev/null)
        pass "Power: $(basename $PS) type=$TYPE status=$STATUS"
        [ -n "$CAP" ] && pass "  Capacity: ${CAP}%"
        [ -n "$VOLT" ] && pass "  Voltage: $((VOLT / 1000))mV"
    done
fi

section "Watchdog"
if [ -c /dev/watchdog ]; then
    pass "Watchdog: /dev/watchdog present"
else
    warn "Watchdog: /dev/watchdog not found"
fi

# Check OMAP WDT
if [ -d /sys/bus/platform/drivers/omap_wdt ]; then
    pass "OMAP watchdog driver loaded"
fi

section "Thermal"
for TZ in /sys/class/thermal/thermal_zone*; do
    [ -d "$TZ" ] || continue
    TYPE=$(cat "$TZ/type" 2>/dev/null)
    TEMP=$(cat "$TZ/temp" 2>/dev/null)
    [ -n "$TEMP" ] && TEMP_C=$((TEMP / 1000)) || TEMP_C="?"
    pass "Thermal: $TYPE = ${TEMP_C}°C"
done

section "Kernel / Modules"
KVER=$(uname -r 2>/dev/null)
pass "Kernel: $KVER"
MODS=$(lsmod 2>/dev/null | wc -l)
pass "Loaded modules: $((MODS - 1))"

if [ "$FULL" = "--full" ]; then
    section "Network Connectivity"
    if ping -c 1 -W 2 8.8.8.8 >/dev/null 2>&1; then
        pass "Internet: ping 8.8.8.8 OK"
    else
        fail "Internet: cannot reach 8.8.8.8"
    fi

    if ping -c 1 -W 2 google.com >/dev/null 2>&1; then
        pass "DNS: ping google.com OK"
    else
        warn "DNS: cannot resolve google.com"
    fi
fi

section "LUKS / Encryption"
if [ -b /dev/mapper/webb_root ]; then
    pass "LUKS: /dev/mapper/webb_root active"
    if command -v webb_luks >/dev/null 2>&1; then
        pass "  webb_luks tool available"
    fi
else
    warn "LUKS: no encrypted root (initramfs-only boot)"
fi

if grep -q "dm_crypt\|dm-crypt" /proc/modules 2>/dev/null; then
    pass "dm-crypt module loaded"
fi

section "Webb Tools"
WEBB_TOOLS="webb_avkon webb_voip webb_msg webb_shell webb_net webb_bt webb_scan webb_sniff webb_nc webb_arp webb_crack webb_mitm webb_wifi webb_exploit webb_fw webb_crypto webb_dns webb_http webb_tunnel webb_sys webb_luks"
WEBB_OK=0
WEBB_MISS=0
for T in $WEBB_TOOLS; do
    if command -v "$T" >/dev/null 2>&1; then
        WEBB_OK=$((WEBB_OK + 1))
    else
        WEBB_MISS=$((WEBB_MISS + 1))
    fi
done
pass "Webb tools: $WEBB_OK available, $WEBB_MISS missing"

# Summary
echo ""
printf "\033[1m╔═══════════════════════════════════════╗\033[0m\n"
printf "\033[1m║  VALIDATION SUMMARY                   ║\033[0m\n"
printf "\033[1m╠═══════════════════════════════════════╣\033[0m\n"
printf "\033[1m║\033[0m  \033[32mPASS: %-4d\033[0m \033[33mWARN: %-4d\033[0m \033[31mFAIL: %-4d\033[0m \033[1m║\033[0m\n" "$PASS" "$WARN" "$FAIL"
printf "\033[1m╚═══════════════════════════════════════╝\033[0m\n"

[ "$FAIL" -gt 0 ] && exit 1
exit 0
