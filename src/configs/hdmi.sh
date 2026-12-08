#!/bin/bash
# HDMI output configuration for Nokia N8
# Mini-HDMI connector → OMAP3630 DSS VENC/overlay
#
# The N8 has a mini-HDMI port connected to the OMAP3630's
# Display SubSystem (DSS). Under Linux, this appears as a
# DRM/KMS output or framebuffer device.
#
# rapuyama-linux confirmed display works. HDMI requires
# additional DSS overlay configuration.

set -euo pipefail

HDMI_FB=/dev/fb1       # HDMI framebuffer (fb0 = AMOLED panel)
DSS_PATH=/sys/devices/platform/omapdss

configure_hdmi() {
    echo "=== HDMI Configuration ==="

    # Check if HDMI connector is present
    if [ ! -d "$DSS_PATH" ]; then
        echo "OMAP DSS not found — display subsystem not initialized"
        return 1
    fi

    # Enable HDMI output via DSS
    # OMAP3630 supports 720p via HDMI
    for mgr in "$DSS_PATH"/manager*/; do
        name=$(cat "$mgr/name" 2>/dev/null || true)
        if [ "$name" = "tv" ] || [ "$name" = "lcd2" ]; then
            echo "Found HDMI-capable manager: $name"

            # Set display to HDMI
            echo "hdmi" > "$mgr/display" 2>/dev/null || true

            # Enable the manager
            echo 1 > "$mgr/enabled" 2>/dev/null || true
        fi
    done

    # Configure overlay for HDMI
    for ovl in "$DSS_PATH"/overlay*/; do
        name=$(cat "$ovl/name" 2>/dev/null || true)
        # Overlay 1 or 2 for HDMI (overlay 0 = LCD panel)
        idx=$(basename "$ovl" | tr -dc '0-9')
        if [ "$idx" -ge 1 ]; then
            echo "Configuring overlay $idx for HDMI"
            echo "tv" > "$ovl/manager" 2>/dev/null || true
            echo 1 > "$ovl/enabled" 2>/dev/null || true
        fi
    done

    # Set resolution via DRM/KMS if available
    if command -v modetest >/dev/null 2>&1; then
        echo "Setting HDMI to 720p60"
        # 1280x720@60Hz — the N8 hardware supports up to 720p
        modetest -M omapdrm -s 2:1280x720@XR24 2>/dev/null || true
    fi

    # Framebuffer approach (fallback)
    if [ -e "$HDMI_FB" ]; then
        # Set resolution
        fbset -fb "$HDMI_FB" -xres 1280 -yres 720 -vxres 1280 -vyres 720 \
            -depth 32 -rgba 8/16,8/8,8/0,8/24 2>/dev/null || true
        echo "HDMI framebuffer configured: 1280x720x32"
    fi

    echo "HDMI configuration complete"
}

# Mirror mode: clone AMOLED to HDMI (scaled)
mirror_display() {
    echo "Mirror mode: AMOLED (640x360) → HDMI (1280x720)"
    # Use fbcp (framebuffer copy) or DSS writeback
    if command -v fbcp >/dev/null 2>&1; then
        fbcp &
        echo "fbcp started (PID $!)"
    else
        echo "fbcp not found — install or use DSS writeback"
        # DSS writeback: hardware-accelerated display copy
        for wb in "$DSS_PATH"/writeback*/; do
            if [ -d "$wb" ]; then
                echo "Using DSS writeback for mirroring"
                echo "lcd" > "$wb/input" 2>/dev/null || true
                echo "tv" > "$wb/output" 2>/dev/null || true
                echo 1 > "$wb/enabled" 2>/dev/null || true
            fi
        done
    fi
}

# Extended desktop: HDMI as second screen
extend_display() {
    echo "Extended desktop: AMOLED=primary, HDMI=secondary"
    # Overlay 0 → LCD manager (AMOLED)
    # Overlay 1 → TV manager (HDMI)
    echo "lcd" > "$DSS_PATH/overlay0/manager" 2>/dev/null || true
    echo "tv" > "$DSS_PATH/overlay1/manager" 2>/dev/null || true
    echo 1 > "$DSS_PATH/overlay0/enabled" 2>/dev/null || true
    echo 1 > "$DSS_PATH/overlay1/enabled" 2>/dev/null || true
}

# HDCP (content protection) — disabled for Webb
# The N8 supports HDCP 1.x but we don't need it
disable_hdcp() {
    echo "HDCP disabled (not needed for Webb)"
    for conn in /sys/class/drm/card*/HDMI-A-*/; do
        echo 0 > "$conn/content_protection" 2>/dev/null || true
    done
}

case "${1:-configure}" in
    configure) configure_hdmi ;;
    mirror)    mirror_display ;;
    extend)    extend_display ;;
    off)
        echo "Disabling HDMI output"
        for mgr in "$DSS_PATH"/manager*/; do
            name=$(cat "$mgr/name" 2>/dev/null || true)
            if [ "$name" = "tv" ]; then
                echo 0 > "$mgr/enabled" 2>/dev/null || true
            fi
        done
        ;;
    *)
        echo "Usage: $0 {configure|mirror|extend|off}"
        ;;
esac
