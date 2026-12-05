#!/bin/bash
# ============================================================================
# WebbOS Final Firmware Assembly Script
# Combines all build outputs into deployable firmware packages
#
# Output: Build-Artifacts/n8-firmware/ and Build-Artifacts/n95-firmware/
# ============================================================================

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
N8_OUT="$ROOT/Build-Artifacts/n8-firmware"
N95_OUT="$ROOT/Build-Artifacts/n95-firmware"
INITRAMFS_DIR="$ROOT/Build-Artifacts/initramfs-work"

RED='\033[1;31m'
GREEN='\033[1;32m'
YELLOW='\033[1;33m'
CYAN='\033[1;36m'
NC='\033[0m'

log() { echo -e "${CYAN}[$(date +%H:%M:%S)]${NC} $*"; }
ok()  { echo -e "${GREEN}  [OK]${NC} $*"; }
err() { echo -e "${RED}  [ERR]${NC} $*"; }

echo -e "${CYAN}"
echo "╔══════════════════════════════════════════════════════╗"
echo "║   WebbOS Final Firmware Assembly                     ║"
echo "║   Nokia N8 (OMAP3630) + Nokia N95 (OMAP2420)        ║"
echo "╚══════════════════════════════════════════════════════╝"
echo -e "${NC}"

mkdir -p "$N8_OUT" "$N95_OUT" "$INITRAMFS_DIR"

# ── Step 1: Inventory check ──
log "Step 1: Inventory check"

MISSING=0
check() {
    local label="$1" path="$2"
    if [ -f "$path" ] || [ -d "$path" ]; then
        ok "$label: $(basename "$path")"
    else
        err "$label: MISSING ($path)"
        MISSING=$((MISSING + 1))
    fi
}

echo ""
echo -e "${YELLOW}  Nokia N8 components:${NC}"
check "Kernel zImage"      "$ROOT/Linux/build/zImage"
check "Device tree"        "$ROOT/Linux/kernel/n8.dts"
check "Kernel config (HW)" "$ROOT/Linux/kernel/n8_hardware.config.fragment"
check "Handoff code"       "$ROOT/Linux/handoff/n8boot.cpp"
check "Handoff trampoline" "$ROOT/Linux/handoff/n8boot_asm.S"
check "Handoff LDD"        "$ROOT/Linux/handoff/n8boot_ldd.cpp"
check "Watchdog pet"       "$ROOT/Linux/handoff/watchdog_pet.cpp"
check "Watchdog driver"    "$ROOT/Linux/handoff/rapuyama_wdt.c"
check "Reboot utility"     "$ROOT/Linux/handoff/reboot_symbian_arm"
check "LUKS boot script"   "$ROOT/Linux/configs/crypto/luks_boot.sh"
check "HW validate script" "$ROOT/Tools/deploy/hw_validate.sh"

echo ""
echo -e "${YELLOW}  Nokia N95 components:${NC}"
check "N95 kernel config"  "$ROOT/Linux/kernel/n95_omap2420.config"
check "N95 device tree"    "$ROOT/Linux/kernel/n95.dts"
check "N95 QEMU config"    "$ROOT/Linux/kernel/n95_qemu_realview.config"
check "N95 handoff code"   "$ROOT/Linux/handoff/n95boot.cpp"

echo ""
echo -e "${YELLOW}  Shared components:${NC}"
check "Webb Avkon UI"      "$ROOT/Linux/apps/avkon/webb_avkon"
check "Webb VoIP"          "$ROOT/Linux/apps/voip/webb_voip"
check "Webb Messaging"     "$ROOT/Linux/apps/messaging/webb_msg"
check "Flash procedure"    "$ROOT/Tools/deploy/flash_n8_procedure.sh"

# Check all Webb tools
TOOLS_OK=0
TOOLS_MISS=0
for dir in "$ROOT"/Linux/apps/*/; do
    for bin in "$dir"webb_*; do
        [ -x "$bin" ] 2>/dev/null || continue
        TOOLS_OK=$((TOOLS_OK + 1))
    done
done
echo ""
ok "Webb tools compiled: $TOOLS_OK"

echo ""
if [ "$MISSING" -gt 0 ]; then
    echo -e "${YELLOW}  $MISSING components missing — assembly will be partial${NC}"
else
    echo -e "${GREEN}  All components present!${NC}"
fi

# ── Step 2: Build N8 initramfs (if base exists) ──
log "Step 2: Locate latest initramfs"

LATEST_INITRD=$(ls -t "$N8_OUT"/webb_initramfs_v*.cpio.gz 2>/dev/null | head -1)
if [ -n "$LATEST_INITRD" ]; then
    SZ=$(stat -c%s "$LATEST_INITRD")
    ok "Latest N8 initramfs: $(basename "$LATEST_INITRD") ($((SZ / 1048576))MB)"
else
    err "No N8 initramfs found — build one first"
fi

# ── Step 3: Package N8 firmware ──
log "Step 3: Package N8 firmware"

# Copy kernel
if [ -f "$ROOT/Linux/build/zImage" ]; then
    cp "$ROOT/Linux/build/zImage" "$N8_OUT/zImage"
    ok "zImage copied"
fi

# Copy handoff binary
if [ -f "$ROOT/Linux/handoff/reboot_symbian_arm" ]; then
    cp "$ROOT/Linux/handoff/reboot_symbian_arm" "$N8_OUT/"
    ok "reboot_symbian_arm copied"
fi

# Copy deploy tools
cp "$ROOT/Tools/deploy/hw_validate.sh" "$N8_OUT/" 2>/dev/null && ok "hw_validate.sh" || true
cp "$ROOT/Tools/deploy/flash_n8_procedure.sh" "$N8_OUT/" 2>/dev/null && ok "flash_n8_procedure.sh" || true
cp "$ROOT/Linux/configs/crypto/luks_boot.sh" "$N8_OUT/" 2>/dev/null && ok "luks_boot.sh" || true

# Copy WiFi modules if they exist
if [ -d "$ROOT/Linux/build/modules/wifi" ]; then
    mkdir -p "$N8_OUT/modules"
    cp "$ROOT"/Linux/build/modules/wifi/*.ko "$N8_OUT/modules/" 2>/dev/null
    ok "WiFi modules copied"
fi

# ── Step 4: Package N95 firmware ──
log "Step 4: Package N95 firmware"

# Copy N95-specific configs
cp "$ROOT/Linux/kernel/n95_omap2420.config" "$N95_OUT/" 2>/dev/null && ok "n95_omap2420.config" || true
cp "$ROOT/Linux/kernel/n95.dts" "$N95_OUT/" 2>/dev/null && ok "n95.dts" || true
cp "$ROOT/Linux/kernel/n95_qemu_realview.config" "$N95_OUT/" 2>/dev/null && ok "n95_qemu_realview.config" || true

# Copy N95 kernel if built
N95_ZIMAGE=$(find "$ROOT/Linux/build-n95" -name "zImage" 2>/dev/null | head -1)
if [ -n "$N95_ZIMAGE" ]; then
    cp "$N95_ZIMAGE" "$N95_OUT/zImage"
    ok "N95 zImage"
fi

# ── Step 5: Summary ──
log "Step 5: Summary"

echo ""
echo -e "${CYAN}  Nokia N8 firmware package:${NC}"
ls -lhS "$N8_OUT"/ 2>/dev/null | tail -n +2 | while read -r line; do
    echo "    $line"
done

echo ""
echo -e "${CYAN}  Nokia N95 firmware package:${NC}"
ls -lhS "$N95_OUT"/ 2>/dev/null | tail -n +2 | while read -r line; do
    echo "    $line"
done

echo ""
N8_TOTAL=$(du -sh "$N8_OUT" 2>/dev/null | cut -f1)
N95_TOTAL=$(du -sh "$N95_OUT" 2>/dev/null | cut -f1)
echo -e "${GREEN}  N8 total: $N8_TOTAL  |  N95 total: $N95_TOTAL${NC}"

echo ""
echo -e "${CYAN}╔══════════════════════════════════════════════════════╗"
echo "║   ASSEMBLY COMPLETE                                  ║"
echo "╚══════════════════════════════════════════════════════╝${NC}"
