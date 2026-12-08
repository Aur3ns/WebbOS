#!/usr/bin/env bash
set -uo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC_ROOT="$ROOT/Kernel-Corpus/src"
WORK_DIR="$ROOT/Build-Work/n8-rom"
LOG_DIR="$ROOT/Build-Logs/n8"
WINE_HOME="$ROOT/Build-Work/winehome"
WINE_PREFIX="$ROOT/Build-Work/wineprefix-rombuild"
DRIVE_C="$WINE_PREFIX/drive_c"

command -v wine >/dev/null 2>&1 || { echo "Missing: wine" >&2; exit 127; }

mkdir -p "$WORK_DIR" "$LOG_DIR" "$WINE_HOME" "$WINE_PREFIX"

echo "=== Generating N8 OBY from Syborg template ==="
python3 "$ROOT/Tools/kernel/gen_n8_oby.py"

echo "=== Setting up Wine ==="
HOME="$WINE_HOME" WINEPREFIX="$WINE_PREFIX" WINEDEBUG=-all wineboot -u >/dev/null 2>&1 || true

mkdir -p "$DRIVE_C"
ln -sfn "$SRC_ROOT/epoc32" "$DRIVE_C/epoc32"
ln -sfn "$WORK_DIR" "$DRIVE_C/work"

echo "=== Running rombuild ==="
WINEPATH='C:\epoc32\tools;C:\epoc32\gcc_mingw\bin' \
HOME="$WINE_HOME" \
WINEPREFIX="$WINE_PREFIX" \
WINEDEBUG=-all \
wine cmd /c "cd /d C:\work && C:\epoc32\tools\rombuild.exe -no-header -type-safe-link rom.oby" \
    > "$LOG_DIR/n8_rombuild_wine.log" 2>&1

echo
echo "=== Build Log (last 30 lines) ==="
tail -30 "$LOG_DIR/n8_rombuild_wine.log"

ROM_IMG="$WORK_DIR/n8_webb_rom.img"
if [ ! -f "$ROM_IMG" ]; then
    ROM_IMG=$(find "$WORK_DIR" -name "*.img" -newer "$WORK_DIR/rom.oby" 2>/dev/null | head -1)
fi

echo
echo "=== Result ==="
if [ -n "$ROM_IMG" ] && [ -f "$ROM_IMG" ]; then
    ls -la "$ROM_IMG"
    echo "ROM BUILD OK"
    mkdir -p "$ROOT/Build-Artifacts/n8-firmware"
    cp "$ROM_IMG" "$ROOT/Build-Artifacts/n8-firmware/n8_webb_rom.img"
    echo "Copied to Build-Artifacts/n8-firmware/n8_webb_rom.img"
else
    echo "ROM BUILD FAILED"
fi
