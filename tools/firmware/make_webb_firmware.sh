#!/bin/bash
# ============================================================================
# make_webb_firmware.sh — End-to-end Webb firmware build pipeline
#
# Produces a flashable Nokia N8 (RM-596) firmware package:
#   1. Build N8 ROM (kernel + system DLLs) via rombuild under Wine
#   2. Inject ROM into SOS+CORE partition
#   3. Strip ROFS1 bloatware
#   4. Inject Webb configs into ROFS1
#   5. Inject ROFS1 into CORE FPSX
#   6. Update VPL with new CRC32
#   7. Validate everything
#
# Output: Build-Artifacts/n8-firmware/RM-596_webb.core.fpsx + .vpl
# ============================================================================

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TOOLS="$ROOT/Tools"
BUILD="$ROOT/Build-Artifacts/n8-firmware"
WORK="$ROOT/Build-Work/n8-rom"
STOCK_FPSX="$ROOT/Nokia N8 (Delight v6.7)/RM-596/RM-596_111.040.1511_79u_prd.core.fpsx"
STOCK_VPL="$ROOT/Nokia N8 (Delight v6.7)/RM-596/RM596_0599842_111.040.1511_029.vpl"
INJECT_DIR="$WORK/inject"
TIMESTAMP="$(date +%Y%m%d_%H%M%S)"
VERSION="e3"  # Increment for each release

echo "============================================"
echo " Webb Firmware Builder — Nokia N8 (RM-596)"
echo " $(date)"
echo "============================================"

# ── Checks ──────────────────────────────────────────────────────────────────

echo ""
echo "[1/8] Checking prerequisites..."

check_file() {
    if [ ! -f "$1" ]; then
        echo "MISSING: $1"
        exit 1
    fi
}

check_file "$STOCK_FPSX"
check_file "$STOCK_VPL"
check_file "$TOOLS/kernel/gen_n8_oby.py"
check_file "$TOOLS/kernel/build_n8_rom.sh"
check_file "$TOOLS/firmware/inject_rom_to_core.py"
check_file "$TOOLS/firmware/rofs_repacker.py"
check_file "$TOOLS/firmware/inject_rofs1_to_fpsx.py"
check_file "$TOOLS/firmware/fpsx_toolkit.py"
check_file "$TOOLS/firmware/webb_rofs1_strip.py"

which python3 >/dev/null 2>&1 || { echo "python3 not found"; exit 1; }
which wine >/dev/null 2>&1 || { echo "wine not found (needed for rombuild)"; exit 1; }

mkdir -p "$BUILD" "$WORK" "$INJECT_DIR"
echo "  Prerequisites OK"

# ── Step 1: Build N8 ROM ────────────────────────────────────────────────────

echo ""
echo "[2/8] Building N8 ROM (gen_n8_oby.py + Wine rombuild)..."

cd "$ROOT"
bash "$TOOLS/kernel/build_n8_rom.sh" 2>&1 | tail -5

ROM_IMG="$BUILD/n8_webb_rom.img"
check_file "$ROM_IMG"
ROM_SIZE=$(stat -c%s "$ROM_IMG")
ROM_CRC=$(python3 -c "import zlib; print(f'{zlib.crc32(open(\"$ROM_IMG\",\"rb\").read())&0xFFFFFFFF:08x}')")
echo "  ROM: $ROM_SIZE bytes, CRC32=$ROM_CRC"

# ── Step 2: Inject ROM into SOS+CORE ────────────────────────────────────────

echo ""
echo "[3/8] Injecting ROM into SOS+CORE partition..."

SOS_CORE="$BUILD/sos_core_webb.bin"
python3 "$TOOLS/firmware/inject_rom_to_core.py" \
    "$STOCK_FPSX" \
    "$ROM_IMG" \
    "$SOS_CORE" 2>&1 | tail -3

check_file "$SOS_CORE"
echo "  SOS+CORE: $(stat -c%s "$SOS_CORE") bytes"

# ── Step 3: Replace SOS+CORE in FPSX ────────────────────────────────────────

echo ""
echo "[4/8] Replacing SOS+CORE in FPSX..."

FPSX_E2="$BUILD/RM-596_webb_e2.core.fpsx"
VPL_E2="$BUILD/RM596_webb_e2.vpl"

# Copy stock VPL as template
cp "$STOCK_VPL" "$VPL_E2"

python3 "$TOOLS/firmware/fpsx_toolkit.py" replace \
    "$STOCK_FPSX" \
    SOS+CORE \
    "$SOS_CORE" \
    "$FPSX_E2" \
    --update-vpl "$VPL_E2" 2>&1 | tail -3

# Update filename in VPL
sed -i "s|RM-596_111.040.1511_79u_prd.core.fpsx|RM-596_webb_e2.core.fpsx|g" "$VPL_E2"

check_file "$FPSX_E2"
echo "  FPSX E2: $(stat -c%s "$FPSX_E2") bytes"

# ── Step 4: Extract ROFS1 ───────────────────────────────────────────────────

echo ""
echo "[5/8] Extracting and modifying ROFS1..."

ROFS1_RAW="$BUILD/rofs1.bin"
python3 "$TOOLS/firmware/fpsx_toolkit.py" extract-partition \
    "$FPSX_E2" ROFS1 -o "$ROFS1_RAW" 2>&1 | tail -2

check_file "$ROFS1_RAW"

# Find ROFS offset in the raw file
ROFS_OFFSET=$(python3 -c "
import struct
data = open('$ROFS1_RAW', 'rb').read()
idx = 0
while True:
    idx = data.find(b'ROFS', idx)
    if idx < 0: break
    if idx + 48 <= len(data) and data[idx+4] == 48:
        fmt = struct.unpack_from('<H', data, idx+6)[0]
        if fmt == 0x0200:
            print(f'0x{idx:08x}')
            break
    idx += 4
")
echo "  ROFS offset in rofs1.bin: $ROFS_OFFSET"

# ── Step 5: Strip bloatware ─────────────────────────────────────────────────

echo ""
echo "[5b/8] Stripping S60 bloatware..."

# Generate strip list (only if ROFS1 was already extracted to files)
ROFS1_STRIPPED="$BUILD/rofs1_webb.bin"
python3 "$TOOLS/firmware/rofs_repacker.py" strip \
    "$ROFS1_RAW" \
    "$ROFS1_STRIPPED" \
    --offset "$ROFS_OFFSET" \
    --strip-list "$WORK/webb_rofs1_strip.txt" 2>&1 | tail -3

# ── Step 6: Inject Webb configs ─────────────────────────────────────────────

echo ""
echo "[6/8] Injecting Webb configs into ROFS1..."

# Create Webb config files
cat > "$INJECT_DIR/webb_version.txt" << 'WEBBEOF'
WebbOS 0.1.0-alpha
Build: $(date +%Y-%m-%d)
Target: Nokia N8 RM-596 (OMAP3630 / ARM1176JZF-S)
Kernel: EKA2 modified (Projet Webb)
BSP: kan8rm596.dll (OMAP3530 base + N8 adaptation)
Boot: Symbian → Linux handoff (rapuyama method)
Network: WiFi-only (WL1271), no GSM/3G
Security: Hardened IPC, encrypted comms, SSH
WEBBEOF

ROFS1_INJECTED="$BUILD/rofs1_webb_injected.bin"
python3 "$TOOLS/firmware/rofs_repacker.py" inject \
    "$ROFS1_STRIPPED" \
    "$ROFS1_INJECTED" \
    --offset "$ROFS_OFFSET" \
    --add-file "$INJECT_DIR/webb_version.txt:data/webb/version.txt" \
    --add-file "$INJECT_DIR/webb_wifi.ini:data/webb/wifi.ini" \
    --add-file "$INJECT_DIR/webb_autostart.ini:data/webb/autostart.ini" \
    --add-file "$INJECT_DIR/webb_security.ini:data/webb/security.ini" \
    2>&1 | tail -3

# ── Step 7: Inject ROFS1 into FPSX ──────────────────────────────────────────

echo ""
echo "[7/8] Building final FPSX (ROM + stripped ROFS1)..."

FPSX_FINAL="$BUILD/RM-596_webb_${VERSION}.core.fpsx"
VPL_FINAL="$BUILD/RM596_webb_${VERSION}.vpl"

python3 "$TOOLS/firmware/inject_rofs1_to_fpsx.py" \
    "$FPSX_E2" \
    "$ROFS1_INJECTED" \
    "$FPSX_FINAL" \
    --update-vpl "$VPL_FINAL" 2>&1 | tail -3

# Fix filename in VPL
sed -i "s|RM-596_webb_e2.core.fpsx|RM-596_webb_${VERSION}.core.fpsx|g" "$VPL_FINAL"

# ── Step 8: Validate ────────────────────────────────────────────────────────

echo ""
echo "[8/8] Validating final firmware..."

python3 -c "
import zlib, struct

with open('$FPSX_FINAL', 'rb') as f:
    data = f.read()

errors = 0

# 1. CRC32
crc = zlib.crc32(data) & 0xFFFFFFFF
print(f'  FPSX CRC32: {crc:08x}')

# 2. EPOCARM5ROM
idx = data.find(b'EPOCARM5ROM')
if idx >= 0:
    print(f'  EPOCARM5ROM: 0x{idx:08x} ✓')
else:
    print(f'  EPOCARM5ROM: NOT FOUND ✗')
    errors += 1

# 3. ROFS1
rofs_idx = 0x01eb003d  # Known offset from E3
magic = data[rofs_idx:rofs_idx+4]
if magic == b'ROFS':
    img_size = struct.unpack_from('<I', data, rofs_idx + 36)[0]
    print(f'  ROFS1: 0x{rofs_idx:08x} imgSize={img_size:,} ✓')
else:
    # Auto-detect
    found = False
    for off in range(0x01e00000, min(0x02000000, len(data)), 4):
        if data[off:off+4] == b'ROFS' and data[off+4] == 48:
            fmt = struct.unpack_from('<H', data, off+6)[0]
            if fmt == 0x0200:
                img_size = struct.unpack_from('<I', data, off + 36)[0]
                print(f'  ROFS1: 0x{off:08x} imgSize={img_size:,} ✓ (auto-detected)')
                found = True
                break
    if not found:
        print(f'  ROFS1: NOT FOUND ✗')
        errors += 1

# 4. Webb version string
if b'WebbOS' in data:
    print(f'  Webb version: present ✓')
else:
    print(f'  Webb version: NOT FOUND ✗')
    errors += 1

# 5. BrowserEngine stripped
if b'BrowserEngine' not in data:
    print(f'  BrowserEngine: stripped ✓')
else:
    print(f'  BrowserEngine: STILL PRESENT ✗')
    errors += 1

# 6. File size
print(f'  Size: {len(data):,} bytes')

if errors == 0:
    print(f'  VALIDATION: ALL PASS ✓')
else:
    print(f'  VALIDATION: {errors} ERRORS ✗')
    exit(1)
"

echo ""
echo "============================================"
echo " BUILD COMPLETE"
echo "============================================"
echo ""
echo "Output files:"
echo "  FPSX:  $FPSX_FINAL"
echo "  VPL:   $VPL_FINAL"
echo ""
echo "Flash procedure:"
echo "  1. Install Nokia Phoenix (or use 0xFFFF)"
echo "  2. Put phone in flash mode (hold power + connect USB)"
echo "  3. Flash: phoenix flash $FPSX_FINAL"
echo "  4. Or: 0xFFFF -f $FPSX_FINAL -F"
echo ""
echo "Post-flash:"
echo "  - Phone boots Symbian with custom kernel"
echo "  - ROFS1 stripped (no browser/Qt/Java/Flash)"
echo "  - Webb configs in data/webb/"
echo "  - Ready for Linux handoff (rapuyama method)"
echo ""
echo "Watchdog note:"
echo "  PA_SWD timeout: 240s. Linux must service it via"
echo "  secure_wdt bridge or phone resets."
echo "============================================"
