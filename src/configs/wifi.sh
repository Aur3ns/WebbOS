#!/bin/bash
# WiFi configuration for Nokia N8
# TI WL1271 on SDIO (MMC3)
# Driver: wlcore + wl12xx (mainline Linux)
# Firmware: /lib/firmware/ti-connectivity/wl1271-fw-4.bin
#
# This is THE lifeline of the phone. No WiFi = no SSH, no VoIP, no messaging.

set -euo pipefail

IFACE=wlan0
WPA_CONF=/etc/wpa_supplicant.conf
WPA_PID=/var/run/wpa_supplicant.pid
DHCP_PID=/var/run/udhcpc.${IFACE}.pid
FW_DIR=/lib/firmware/ti-connectivity

configure_wifi() {
    echo "=== WiFi Configuration (WL1271) ==="

    # Check firmware
    if [ ! -f "$FW_DIR/wl1271-fw-4.bin" ]; then
        echo "WARNING: WL1271 firmware missing!"
        echo "Copy firmware to $FW_DIR/"
        echo "Files needed:"
        echo "  wl1271-fw-4.bin  (main firmware)"
        echo "  wl1271-nvs.bin   (NVS calibration data)"
        echo "  TIInit_7.6.15.bts (Bluetooth init script)"
    fi

    # Load kernel modules
    echo "Loading WiFi modules..."
    modprobe cfg80211 2>/dev/null || true
    modprobe mac80211 2>/dev/null || true
    modprobe wlcore 2>/dev/null || true
    modprobe wl12xx 2>/dev/null || true
    modprobe wlcore_sdio 2>/dev/null || true

    # Wait for interface
    local timeout=10
    while [ ! -d "/sys/class/net/$IFACE" ] && [ $timeout -gt 0 ]; do
        sleep 1
        timeout=$((timeout - 1))
    done

    if [ ! -d "/sys/class/net/$IFACE" ]; then
        echo "ERROR: $IFACE not found after module load"
        echo "Check dmesg for errors:"
        dmesg | grep -i "wl12\|wlcore\|mmc" | tail -10
        return 1
    fi

    echo "Interface $IFACE found"
    ip link set "$IFACE" up

    # Check RF kill
    if command -v rfkill >/dev/null 2>&1; then
        rfkill unblock wifi 2>/dev/null || true
    fi

    echo "WiFi interface ready"
}

# Connect to a network
connect() {
    local ssid="${1:-}"
    local psk="${2:-}"

    if [ -z "$ssid" ]; then
        echo "Usage: wifi.sh connect <SSID> [PSK]"
        return 1
    fi

    # Stop existing connections
    disconnect 2>/dev/null || true

    if [ -n "$psk" ]; then
        # WPA2 with PSK
        echo "Connecting to '$ssid' (WPA2)..."
        wpa_passphrase "$ssid" "$psk" > /tmp/wpa_tmp.conf
        # Enforce CCMP only
        sed -i '/psk=/a\\tkey_mgmt=WPA-PSK\n\tproto=RSN\n\tpairwise=CCMP\n\tgroup=CCMP' /tmp/wpa_tmp.conf
    else
        # Open network (not recommended)
        echo "WARNING: Connecting to open network '$ssid'"
        cat > /tmp/wpa_tmp.conf << EOF
network={
    ssid="$ssid"
    key_mgmt=NONE
}
EOF
    fi

    wpa_supplicant -B -i "$IFACE" -c /tmp/wpa_tmp.conf -P "$WPA_PID"

    # Wait for association
    local timeout=15
    while [ $timeout -gt 0 ]; do
        local state
        state=$(wpa_cli -i "$IFACE" status 2>/dev/null | grep "wpa_state=" | cut -d= -f2)
        if [ "$state" = "COMPLETED" ]; then
            echo "Associated with $ssid"
            break
        fi
        sleep 1
        timeout=$((timeout - 1))
    done

    if [ "$timeout" -eq 0 ]; then
        echo "ERROR: Association timeout"
        return 1
    fi

    # DHCP
    echo "Requesting IP address..."
    udhcpc -i "$IFACE" -p "$DHCP_PID" -b -q 2>/dev/null
    sleep 2

    local ip
    ip=$(ip -4 addr show "$IFACE" | grep "inet " | awk '{print $2}')
    echo "Connected: $ip"

    # Verify connectivity
    if ping -c 1 -W 3 1.1.1.1 >/dev/null 2>&1; then
        echo "Internet: OK"
    else
        echo "Internet: NO CONNECTIVITY (check gateway/DNS)"
    fi

    rm -f /tmp/wpa_tmp.conf
}

# Disconnect
disconnect() {
    echo "Disconnecting WiFi..."
    if [ -f "$WPA_PID" ]; then
        kill "$(cat "$WPA_PID")" 2>/dev/null || true
        rm -f "$WPA_PID"
    fi
    if [ -f "$DHCP_PID" ]; then
        kill "$(cat "$DHCP_PID")" 2>/dev/null || true
        rm -f "$DHCP_PID"
    fi
    ip addr flush dev "$IFACE" 2>/dev/null || true
    echo "Disconnected"
}

# Scan for networks
scan() {
    echo "Scanning for WiFi networks..."
    ip link set "$IFACE" up 2>/dev/null

    if command -v iw >/dev/null 2>&1; then
        iw dev "$IFACE" scan 2>/dev/null | awk '
        /^BSS / { bss=$2; gsub(/\(.*/, "", bss) }
        /SSID:/ { ssid=$2 }
        /signal:/ { sig=$2" "$3 }
        /DS Parameter set: channel/ { ch=$NF }
        /RSN:/ { sec="WPA2" }
        /WPA:/ { sec="WPA" }
        /capability:.*ESS/ {
            if (ssid != "") printf "%-32s  %s  ch=%-3s  %s  %s\n", ssid, bss, ch, sig, sec
            ssid=""; sec="OPEN"; ch=""
        }'
    elif command -v wpa_cli >/dev/null 2>&1; then
        wpa_cli -i "$IFACE" scan 2>/dev/null
        sleep 3
        wpa_cli -i "$IFACE" scan_results 2>/dev/null
    else
        echo "No scan tool (iw or wpa_cli) available"
    fi
}

# Status
status() {
    echo "=== WiFi Status ==="

    if [ ! -d "/sys/class/net/$IFACE" ]; then
        echo "Interface $IFACE: NOT FOUND"
        return
    fi

    local state
    state=$(cat "/sys/class/net/$IFACE/operstate" 2>/dev/null || echo "unknown")
    echo "Interface: $IFACE ($state)"

    if command -v wpa_cli >/dev/null 2>&1; then
        local wpa_state
        wpa_state=$(wpa_cli -i "$IFACE" status 2>/dev/null)
        echo "$wpa_state" | grep -E "^(ssid|bssid|freq|key_mgmt|pairwise_cipher|ip_address|wpa_state)="
    fi

    # Signal strength
    if command -v iw >/dev/null 2>&1; then
        local signal
        signal=$(iw dev "$IFACE" link 2>/dev/null | grep "signal:" | awk '{print $2, $3}')
        if [ -n "$signal" ]; then
            echo "Signal: $signal"
        fi
    fi

    # IP info
    ip -4 addr show "$IFACE" 2>/dev/null | grep "inet "
    ip route show dev "$IFACE" 2>/dev/null | head -3
}

# Auto-connect from saved config
autoconnect() {
    echo "Auto-connecting from $WPA_CONF..."
    if [ ! -f "$WPA_CONF" ]; then
        echo "No saved config found"
        return 1
    fi

    configure_wifi
    wpa_supplicant -B -i "$IFACE" -c "$WPA_CONF" -P "$WPA_PID"

    # Wait and DHCP
    sleep 5
    udhcpc -i "$IFACE" -p "$DHCP_PID" -b -q 2>/dev/null
    sleep 2
    status
}

# Monitor mode (for authorized security testing only)
monitor() {
    echo "Entering monitor mode (authorized testing only)..."
    ip link set "$IFACE" down
    iw dev "$IFACE" set type monitor 2>/dev/null || {
        echo "Monitor mode not supported by this firmware"
        ip link set "$IFACE" up
        return 1
    }
    ip link set "$IFACE" up
    echo "Monitor mode active on $IFACE"
    echo "Use tcpdump -i $IFACE to capture"
}

# Managed mode (back to normal)
managed() {
    echo "Returning to managed mode..."
    ip link set "$IFACE" down
    iw dev "$IFACE" set type managed 2>/dev/null
    ip link set "$IFACE" up
    echo "Managed mode active"
}

case "${1:-status}" in
    configure)   configure_wifi ;;
    connect)     connect "$2" "${3:-}" ;;
    disconnect)  disconnect ;;
    scan)        scan ;;
    status)      status ;;
    auto)        autoconnect ;;
    monitor)     monitor ;;
    managed)     managed ;;
    *)
        echo "Webb WiFi Tool (WL1271)"
        echo "  wifi.sh configure    — load modules, init interface"
        echo "  wifi.sh connect <SSID> [PSK]"
        echo "  wifi.sh disconnect"
        echo "  wifi.sh scan"
        echo "  wifi.sh status"
        echo "  wifi.sh auto         — connect from saved config"
        echo "  wifi.sh monitor      — monitor mode (authorized testing)"
        echo "  wifi.sh managed      — return to managed mode"
        ;;
esac
