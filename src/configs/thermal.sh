#!/bin/sh
# WebbOS v2.0 — Nokia N8 thermal management
# OMAP3630 ARM1176JZF-S @ 1GHz, 256MB RAM (93MB usable)
# Target: prevent overheating on sustained load

echo "[WEBB-THERMAL] Configuring thermal management..."

# --- CPU frequency governor ---
# Conservative: ramps up slowly, drops fast — ideal for phone thermals
if [ -d /sys/devices/system/cpu/cpu0/cpufreq ]; then
    # Try conservative first (gentle ramp), fall back to ondemand
    if echo conservative > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null; then
        echo "[WEBB-THERMAL] Governor: conservative"
        # Ramp up at 80% load, drop at 20% — stays cool under bursty SSH/VoIP
        echo 80 > /sys/devices/system/cpu/cpu0/cpufreq/up_threshold 2>/dev/null
        echo 20 > /sys/devices/system/cpu/cpu0/cpufreq/down_threshold 2>/dev/null
        echo 5  > /sys/devices/system/cpu/cpu0/cpufreq/freq_step 2>/dev/null
        echo 200000 > /sys/devices/system/cpu/cpu0/cpufreq/sampling_rate 2>/dev/null
    elif echo ondemand > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null; then
        echo "[WEBB-THERMAL] Governor: ondemand (fallback)"
        echo 85 > /sys/devices/system/cpu/cpu0/cpufreq/up_threshold 2>/dev/null
        echo 10 > /sys/devices/system/cpu/cpu0/cpufreq/sampling_down_factor 2>/dev/null
    fi

    # Cap max freq to 800MHz to reduce heat (N8 can do 1GHz but runs hot)
    MAX_FREQ=$(cat /sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq 2>/dev/null)
    if [ -n "$MAX_FREQ" ] && [ "$MAX_FREQ" -gt 800000 ] 2>/dev/null; then
        echo 800000 > /sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq 2>/dev/null
        echo "[WEBB-THERMAL] Max freq capped: 800MHz"
    fi
else
    echo "[WEBB-THERMAL] cpufreq not available (QEMU), skipping governor"
fi

# --- Kernel thermal zones ---
THERMAL_BASE=/sys/class/thermal
if [ -d "$THERMAL_BASE" ]; then
    for tz in "$THERMAL_BASE"/thermal_zone*; do
        [ -d "$tz" ] || continue
        TYPE=$(cat "$tz/type" 2>/dev/null)
        TEMP=$(cat "$tz/temp" 2>/dev/null)
        echo "[WEBB-THERMAL] Zone $TYPE: ${TEMP:-?} m°C"

        # Set step_wise policy if available
        if [ -f "$tz/policy" ]; then
            echo step_wise > "$tz/policy" 2>/dev/null
        fi

        # Configure trip points if writable (SoC-specific)
        for trip in "$tz"/trip_point_*_temp; do
            [ -f "$trip" ] || continue
            TNUM=$(echo "$trip" | grep -o '[0-9]*_temp' | grep -o '[0-9]*')
            case "$TNUM" in
                0) echo 75000 > "$trip" 2>/dev/null ;; # 75°C — throttle start
                1) echo 85000 > "$trip" 2>/dev/null ;; # 85°C — aggressive throttle
                2) echo 95000 > "$trip" 2>/dev/null ;; # 95°C — emergency shutdown
            esac
        done
    done
else
    echo "[WEBB-THERMAL] No thermal zones (QEMU), skipping"
fi

# --- ZRAM swap (critical for 93MB usable RAM) ---
if [ -e /sys/block/zram0 ] && [ "$(cat /sys/block/zram0/disksize 2>/dev/null)" != "0" ]; then
    echo "[WEBB-THERMAL] ZRAM already configured"
elif modprobe zram 2>/dev/null || [ -e /sys/block/zram0 ]; then
    # 64MB compressed swap — fits ~128MB uncompressed in 93MB RAM budget
    echo lz4 > /sys/block/zram0/comp_algorithm 2>/dev/null
    echo 67108864 > /sys/block/zram0/disksize 2>/dev/null
    mkswap /dev/zram0 >/dev/null 2>&1
    swapon -p 100 /dev/zram0 2>/dev/null
    echo "[WEBB-THERMAL] ZRAM: 64MB lz4 swap enabled"
else
    echo "[WEBB-THERMAL] ZRAM not available, skipping"
fi

# --- Kernel memory tuning for low-RAM ---
# Aggressive page reclaim — don't let caches eat our 93MB
echo 100 > /proc/sys/vm/swappiness 2>/dev/null
echo 50  > /proc/sys/vm/vfs_cache_pressure 2>/dev/null
echo 5   > /proc/sys/vm/dirty_ratio 2>/dev/null
echo 2   > /proc/sys/vm/dirty_background_ratio 2>/dev/null
echo 1   > /proc/sys/vm/overcommit_memory 2>/dev/null
echo "[WEBB-THERMAL] VM tuning: swappiness=100 dirty=5%/2%"

# --- Kernel scheduler tuning ---
# Reduce timer frequency impact on thermals
echo 1 > /proc/sys/kernel/sched_child_runs_first 2>/dev/null

# --- I/O scheduler ---
for dev in /sys/block/mmcblk*/queue/scheduler; do
    [ -f "$dev" ] || continue
    echo noop > "$dev" 2>/dev/null
done
echo "[WEBB-THERMAL] I/O: noop scheduler (flash storage)"

echo "[WEBB-THERMAL] Configuration complete"
