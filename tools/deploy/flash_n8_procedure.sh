#!/bin/bash
# ============================================================================
# Nokia N8 (RM-596) — Complete Flash & Deploy Procedure
#
# This script guides through the full deployment of WebbOS on a Nokia N8.
# Run each step manually — this is a guided procedure, not fully automated.
#
# Prerequisites:
#   - Nokia N8 phone with USB cable
#   - Phoenix Service Software (via Wine) or 0xFFFF flasher
#   - WebbOS firmware artifacts in Build-Artifacts/n8-firmware/
#   - MicroSD card (optional, for Linux boot)
# ============================================================================

set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="$ROOT/Build-Artifacts/n8-firmware"

RED='\033[1;31m'
GREEN='\033[1;32m'
YELLOW='\033[1;33m'
CYAN='\033[1;36m'
NC='\033[0m'

echo -e "${CYAN}"
echo "╔══════════════════════════════════════════════════════╗"
echo "║   Nokia N8 (RM-596) — WebbOS Flash Procedure        ║"
echo "║   FOLLOW EACH STEP CAREFULLY                         ║"
echo "╚══════════════════════════════════════════════════════╝"
echo -e "${NC}"

# --- Pre-flight checks ---
echo -e "${YELLOW}=== PRE-FLIGHT CHECKS ===${NC}"
echo ""

echo -n "  [1] CORE FPSX:   "
if [ -f "$BUILD/RM-596_webb.core.fpsx" ]; then
    echo -e "${GREEN}FOUND${NC} ($(stat -c%s "$BUILD/RM-596_webb.core.fpsx") bytes)"
else
    echo -e "${RED}MISSING${NC} — run make_webb_firmware.sh first"
fi

echo -n "  [2] VPL:         "
if [ -f "$BUILD/RM596_webb.vpl" ]; then
    echo -e "${GREEN}FOUND${NC}"
else
    echo -e "${RED}MISSING${NC}"
fi

echo -n "  [3] Linux zImage: "
if [ -f "$ROOT/Linux/build/zImage" ]; then
    echo -e "${GREEN}FOUND${NC} ($(stat -c%s "$ROOT/Linux/build/zImage") bytes)"
else
    echo -e "${RED}MISSING${NC}"
fi

echo -n "  [4] Initramfs:   "
INITRD=$(ls -t "$BUILD"/webb_initramfs_v*.cpio.gz 2>/dev/null | head -1)
if [ -n "$INITRD" ]; then
    echo -e "${GREEN}FOUND${NC} ($(basename "$INITRD"), $(stat -c%s "$INITRD") bytes)"
else
    echo -e "${RED}MISSING${NC}"
fi

echo -n "  [5] N8 DTS:      "
if [ -f "$ROOT/Linux/kernel/nokia-n8.dts" ]; then
    echo -e "${GREEN}FOUND${NC}"
else
    echo -e "${YELLOW}OPTIONAL${NC} — using generic OMAP3 DTB"
fi

echo ""
echo -e "${CYAN}═══════════════════════════════════════════════════════${NC}"
echo ""

# --- Step 1: Backup ---
echo -e "${YELLOW}STEP 1: BACKUP ORIGINAL FIRMWARE${NC}"
echo ""
echo "  Before ANY modification, dump the original firmware:"
echo ""
echo "  Option A — Phoenix Service Software (Windows/Wine):"
echo "    1. Connect N8 via USB"
echo "    2. Open Phoenix → File → Open Product"
echo "    3. Select RM-596"
echo "    4. Flashing → Firmware Data Package → Read from phone"
echo "    5. Save to $BUILD/backup/"
echo ""
echo "  Option B — 0xFFFF (Linux native):"
echo "    1. Put phone in flash mode (hold power during USB connect)"
echo "    2. sudo 0xFFFF -r  (read all partitions)"
echo "    3. Save to $BUILD/backup/"
echo ""
echo "  Option C — if phone boots normally:"
echo "    1. adb pull /dev/mtd*  (if accessible)"
echo "    2. Or use dd over SSH if Linux already boots"
echo ""
echo -e "${RED}  ⚠ DO NOT PROCEED WITHOUT A BACKUP ⚠${NC}"
echo ""

read -p "  Press Enter when backup is complete (or Ctrl-C to abort)..."
echo ""

# --- Step 2: Test flash chain ---
echo -e "${YELLOW}STEP 2: TEST FLASH CHAIN (stock firmware)${NC}"
echo ""
echo "  Flash the ORIGINAL stock firmware to verify the flash chain works:"
echo ""
echo "  Stock firmware: $ROOT/Nokia N8 (Delight v6.7)/RM-596/"
echo ""
echo "  1. Flash stock CORE FPSX (unchanged)"
echo "  2. Verify phone boots normally"
echo "  3. This confirms the flash tool works correctly"
echo ""

read -p "  Press Enter when test flash is verified..."
echo ""

# --- Step 3: Flash modified ROFS1 ---
echo -e "${YELLOW}STEP 3: FLASH MODIFIED ROFS1 (cosmetic test)${NC}"
echo ""
echo "  Flash ONLY the modified ROFS1 (bloatware stripped, Webb configs):"
echo "  This is a LOW-RISK test — the kernel is unchanged."
echo ""
echo "  File: $BUILD/RM-596_webb_rofs1.fpsx"
echo "  CRC32 updated in VPL"
echo ""
echo "  1. Flash modified ROFS1"
echo "  2. Phone should boot with stock kernel but modified system partition"
echo "  3. Some S60 apps will be missing (intentional)"
echo ""

read -p "  Press Enter when ROFS1 test is verified..."
echo ""

# --- Step 4: Flash modified CORE ---
echo -e "${YELLOW}STEP 4: FLASH MODIFIED CORE (custom kernel)${NC}"
echo ""
echo "  ${RED}THIS IS THE CRITICAL STEP${NC}"
echo ""
echo "  File: $BUILD/RM-596_webb.core.fpsx"
echo "  VPL:  $BUILD/RM596_webb.vpl"
echo ""
echo "  The CORE contains our modified EKA2 kernel with:"
echo "  - Webb BSP (N8 ASSP + Variant)"
echo "  - Hardened IPC/exec monitoring"
echo "  - Automatic handoff to Linux"
echo ""
echo "  Risk: If the NALO signatures block this, the phone will NOT boot."
echo "  Recovery: Dead USB mode → reflash stock firmware"
echo ""
echo "  1. Connect phone in flash mode"
echo "  2. Flash modified CORE FPSX"
echo "  3. Phone should attempt to boot with our kernel"
echo ""

read -p "  Press Enter when CORE flash is attempted..."
echo ""

# --- Step 5: Linux deployment ---
echo -e "${YELLOW}STEP 5: DEPLOY LINUX TO MICROSD OR eMMC${NC}"
echo ""
echo "  Option A — MicroSD boot (safest):"
echo "    1. Format microSD: boot(128MB FAT32) + root(rest ext4)"
echo "    2. Copy to FAT32 partition:"
echo "       cp $ROOT/Linux/build/zImage /mnt/sdcard/boot/"
echo "       cp $ROOT/Linux/build-n8-hw/nokia-n8.dtb /mnt/sdcard/boot/ 2>/dev/null"
echo "       cp $INITRD /mnt/sdcard/boot/initramfs.cpio.gz"
echo "    3. The Symbian handoff code looks for these files"
echo ""
echo "  Option B — eMMC deployment (after WiFi verified):"
echo "    1. SSH into the phone (via WiFi)"
echo "    2. Partition eMMC: boot(128MB) + encrypted_root(rest)"
echo "    3. Format encrypted_root with LUKS"
echo "    4. Deploy rootfs to encrypted partition"
echo ""

read -p "  Press Enter when Linux is deployed..."
echo ""

# --- Step 6: Verify WiFi ---
echo -e "${YELLOW}STEP 6: VERIFY WIFI (the lifeline)${NC}"
echo ""
echo "  WiFi is THE critical connection. Without it, nothing works."
echo ""
echo "  1. After Linux boots, check: ip link show wlan0"
echo "  2. Load WiFi module: modprobe wl12xx_sdio"
echo "  3. Configure: wpa_supplicant -i wlan0 -c /etc/wpa_supplicant.conf"
echo "  4. Get IP: udhcpc -i wlan0"
echo "  5. Test: ping 8.8.8.8"
echo "  6. SSH from PC: ssh -i key root@<phone-ip>"
echo ""

read -p "  Press Enter when WiFi is verified..."
echo ""

# --- Step 7: Neutralize PA_SWD ---
echo -e "${YELLOW}STEP 7: NEUTRALIZE PA_SWD WATCHDOG${NC}"
echo ""
echo "  The modem watchdog resets the phone after 20-90s."
echo "  Must be neutralized for Linux to stay running."
echo ""
echo "  Try in order:"
echo "  1. OMAP3 WDT2 at 0x48314000:"
echo "     devmem 0x48314048 32 0x0000AAAA"
echo "     devmem 0x48314048 32 0x00005555"
echo ""
echo "  2. If that doesn't work, try MCE ISI message to modem"
echo "     (see watchdog_pet utility)"
echo ""
echo "  3. If still resetting, try disabling modem entirely"
echo "     (we don't use GSM/3G anyway)"
echo ""

read -p "  Press Enter when watchdog is handled..."
echo ""

# --- Step 8: Full validation ---
echo -e "${GREEN}STEP 8: FULL VALIDATION${NC}"
echo ""
echo "  Run from SSH:"
echo ""
echo "  webb_sys info           # System hardware check"
echo "  webb_scan -sT -p 1-100 127.0.0.1   # Port scan"
echo "  webb_dns A google.com   # DNS works"
echo "  webb_crypto hash sha256 /bin/busybox  # Crypto works"
echo "  webb_avkon              # Nokia UI on framebuffer"
echo ""
echo "  Check all hardware:"
echo "  cat /proc/cpuinfo       # Should show ARM1176 or Cortex-A8"
echo "  cat /dev/fb0 > /dev/null  # Framebuffer accessible"
echo "  cat /dev/input/event*   # Touch events"
echo "  ls /sys/class/net/wlan0 # WiFi interface"
echo "  ls /sys/class/bluetooth # BT adapter"
echo "  dmesg | grep -i 'wl12xx\|omap\|musb\|mmc\|i2c'"
echo ""

echo -e "${CYAN}"
echo "╔══════════════════════════════════════════════════════╗"
echo "║   DEPLOYMENT COMPLETE                                ║"
echo "║                                                      ║"
echo "║   Your Nokia N8 is now a WebbOS terminal.            ║"
echo "║   SSH, VoIP, encrypted messaging, pentest tools.     ║"
echo "║   100% over WiFi. No GSM/3G. Full encryption.        ║"
echo "╚══════════════════════════════════════════════════════╝"
echo -e "${NC}"
