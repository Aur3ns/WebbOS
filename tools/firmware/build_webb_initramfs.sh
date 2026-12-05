#!/bin/bash
# ============================================================================
# build_webb_initramfs.sh — Build WebbOS Linux initramfs for Nokia N8
#
# Assembles: kernel + all Webb apps + NetHunter tools + system tools +
#            Nokia assets + SSH + security hardening
#
# Output: Build-Artifacts/n8-firmware/webb_initramfs_v2.4_full.cpio.gz
# ============================================================================

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="$ROOT/Build-Artifacts/n8-firmware"
APPS="$ROOT/Linux/apps"
WORK="$(mktemp -d)"
VERSION="2.4"

echo "============================================"
echo " WebbOS Initramfs Builder v$VERSION"
echo " Nokia N8 RM-596 — Hardened Research Terminal"
echo "============================================"

# --- Step 1: Base system from existing initramfs ---
echo "[1/8] Extracting base system..."
if [ -f "$BUILD/webb_initramfs_v2.3_nokia.cpio.gz" ]; then
    cd "$WORK"
    gzip -dc "$BUILD/webb_initramfs_v2.3_nokia.cpio.gz" | cpio -idm 2>/dev/null
    echo "  Base: $(find . -type f | wc -l) files"
else
    echo "ERROR: Base initramfs not found"
    exit 1
fi

# --- Step 2: Webb applications ---
echo "[2/8] Installing Webb applications..."
for app in "$APPS"/*/webb_*; do
    [ -x "$app" ] || continue
    bn=$(basename "$app")
    cp "$app" "$WORK/usr/bin/$bn"
    echo "  + $bn ($(stat -c%s "$app") bytes)"
done

# --- Step 3: NetHunter tools ---
echo "[3/8] Installing NetHunter tools..."
if [ -d "$APPS/nethunter" ]; then
    for tool in "$APPS/nethunter"/webb_*; do
        [ -x "$tool" ] || continue
        bn=$(basename "$tool")
        cp "$tool" "$WORK/usr/bin/$bn"
        echo "  + $bn ($(stat -c%s "$tool") bytes)"
    done
fi

# --- Step 4: System tools ---
echo "[4/8] Installing system tools..."
if [ -d "$APPS/systools" ]; then
    for tool in "$APPS/systools"/webb_*; do
        [ -x "$tool" ] || continue
        bn=$(basename "$tool")
        cp "$tool" "$WORK/usr/bin/$bn"
        echo "  + $bn ($(stat -c%s "$tool") bytes)"
    done
fi

# --- Step 5: Nokia assets ---
echo "[5/8] Verifying Nokia assets..."
FONTS=$(ls "$WORK/usr/share/fonts/"*.ttf 2>/dev/null | wc -l)
SKINS=$(ls "$WORK/usr/share/avkon/skins/"*.mbm 2>/dev/null | wc -l)
echo "  Fonts: $FONTS TTFs"
echo "  Skins: $SKINS MBMs"

# --- Step 6: Security hardening ---
echo "[6/8] Verifying security scripts..."
for script in firewall.sh fail2ban.sh harden.sh thermal.sh power.sh; do
    if [ -x "$WORK/etc/init.d/$script" ]; then
        echo "  + $script"
    else
        echo "  ! $script missing"
    fi
done

# --- Step 7: Generate inventory ---
echo "[7/8] Generating inventory..."
TOTAL_FILES=$(find "$WORK" -type f | wc -l)
TOTAL_BINS=$(find "$WORK" -type f -executable | wc -l)
WEBB_BINS=$(ls "$WORK/usr/bin/webb_"* 2>/dev/null | wc -l)
echo "  Total files: $TOTAL_FILES"
echo "  Executables: $TOTAL_BINS"
echo "  Webb tools:  $WEBB_BINS"

# --- Step 8: Pack initramfs ---
echo "[8/8] Packing initramfs..."
cd "$WORK"
find . | cpio -o -H newc 2>/dev/null | gzip -9 > "$BUILD/webb_initramfs_v${VERSION}_full.cpio.gz"
SIZE=$(stat -c%s "$BUILD/webb_initramfs_v${VERSION}_full.cpio.gz")
echo ""
echo "============================================"
echo " BUILD COMPLETE"
echo ""
echo " Output: webb_initramfs_v${VERSION}_full.cpio.gz"
echo " Size:   $SIZE bytes ($(($SIZE / 1048576))MB)"
echo " Files:  $TOTAL_FILES"
echo " Bins:   $TOTAL_BINS ($WEBB_BINS Webb tools)"
echo "============================================"

# Cleanup
rm -rf "$WORK"
