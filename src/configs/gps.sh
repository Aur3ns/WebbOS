#!/bin/bash
# GPS configuration for Nokia N8
# GPS is integrated in the RapuYama SoC
# Communication via ISI (Intelligent Service Interface) over Phonet
#
# Under Linux, GPS is exposed via the rapuyama ISI bridge:
# /dev/isiN or /sys/class/gnss/gnss0
#
# Protocol: ISI GPS_MEASUREMENT messages from modem → NMEA conversion
# Alternative: use gpsd with the ISI GPS driver

set -euo pipefail

GPS_DEV=/dev/gnss0
GPS_ISI=/dev/isi_gps
NMEA_PIPE=/tmp/webb_gps_nmea

configure_gps() {
    echo "=== GPS Configuration ==="

    # Check for GNSS subsystem
    if [ -c "$GPS_DEV" ]; then
        echo "GNSS device found: $GPS_DEV"
        # Start reading NMEA sentences
        echo "NMEA output:"
        cat "$GPS_DEV" &
        GPS_PID=$!
        sleep 5
        kill $GPS_PID 2>/dev/null
        return 0
    fi

    # Check for ISI GPS interface (rapuyama)
    if [ -c "$GPS_ISI" ]; then
        echo "ISI GPS interface found: $GPS_ISI"
        echo "GPS data via ISI protocol — needs isi_gps_to_nmea converter"
        return 0
    fi

    # Check /dev/cdc-wdm* (USB modem GPS)
    for dev in /dev/cdc-wdm*; do
        if [ -c "$dev" ]; then
            echo "CDC-WDM device found: $dev (potential GPS interface)"
        fi
    done

    # Nokia-specific: GPS power via sysfs
    for gps_power in /sys/devices/platform/*/gps_power \
                     /sys/class/rfkill/rfkill*/; do
        if [ -e "$gps_power" ]; then
            type=$(cat "${gps_power}type" 2>/dev/null || true)
            if [ "$type" = "gps" ]; then
                echo "GPS rfkill found: $gps_power"
                echo 0 > "${gps_power}soft" 2>/dev/null || true  # unblock
                echo "GPS unblocked"
            fi
        fi
    done

    echo "GPS: no device found yet — requires rapuyama ISI GPS driver"
    echo "On hardware: load isi_gps.ko module or start gpsd"
}

# Start gpsd daemon
start_gpsd() {
    if ! command -v gpsd >/dev/null 2>&1; then
        echo "gpsd not installed"
        return 1
    fi

    local dev="${1:-$GPS_DEV}"
    if [ ! -c "$dev" ]; then
        echo "GPS device $dev not found"
        return 1
    fi

    echo "Starting gpsd on $dev"
    gpsd -n -G "$dev"
    echo "gpsd started — connect with cgps or gpsmon"
}

# ISI GPS → NMEA converter (rapuyama-specific)
# The RapuYama modem sends GPS fixes via ISI protocol
# This converts them to standard NMEA for gpsd
isi_to_nmea() {
    echo "ISI GPS → NMEA converter"
    echo "Reading ISI GPS messages from modem..."

    # Create FIFO for gpsd
    rm -f "$NMEA_PIPE"
    mkfifo "$NMEA_PIPE"

    # In production: read from /dev/isi_gps, parse ISI GPS_MEASUREMENT_IND,
    # convert to NMEA $GPGGA/$GPRMC/$GPGSV, write to FIFO
    # gpsd reads from the FIFO

    echo "NMEA FIFO: $NMEA_PIPE"
    echo "Start gpsd with: gpsd -n $NMEA_PIPE"
}

# Get current position (one-shot)
get_position() {
    if command -v gpspipe >/dev/null 2>&1; then
        echo "Waiting for GPS fix..."
        timeout 60 gpspipe -w | while read -r line; do
            if echo "$line" | grep -q '"class":"TPV"'; then
                echo "$line" | python3 -c "
import json, sys
try:
    d = json.load(sys.stdin)
    lat = d.get('lat', 'N/A')
    lon = d.get('lon', 'N/A')
    alt = d.get('alt', 'N/A')
    speed = d.get('speed', 0) * 3.6  # m/s to km/h
    print(f'Position: {lat}°N, {lon}°E')
    print(f'Altitude: {alt}m')
    print(f'Speed: {speed:.1f} km/h')
    print(f'Time: {d.get(\"time\", \"N/A\")}')
except: pass
"
                break
            fi
        done
    else
        echo "gpspipe not installed — install gpsd-clients"
    fi
}

case "${1:-configure}" in
    configure) configure_gps ;;
    start)     start_gpsd "${2:-}" ;;
    isi)       isi_to_nmea ;;
    fix)       get_position ;;
    *)
        echo "Usage: $0 {configure|start [device]|isi|fix}"
        ;;
esac
