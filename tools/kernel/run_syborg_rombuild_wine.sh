#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
LOG_DIR="$ROOT/Build-Logs/syborg"
WORK_DIR="$ROOT/Build-Work/syborg-rom-preprocess"
WINE_HOME="$ROOT/Build-Work/winehome"
WINE_PREFIX="$ROOT/Build-Work/wineprefix-rombuild"
DRIVE_C="$WINE_PREFIX/drive_c"

# Preprocessing uses --clean: reject missing tools before touching the last ROM.
missing_tools=()
for tool in wine wineboot python3 cpp; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    missing_tools+=("$tool")
  fi
done
if (( ${#missing_tools[@]} )); then
  printf 'ERROR: missing ROM build tools: %s\n' "${missing_tools[*]}" >&2
  printf 'Existing ROM and build logs were left untouched.\n' >&2
  exit 127
fi
if [ ! -s "$ROOT/Kernel-Corpus/src/epoc32/tools/rombuild.exe" ]; then
  printf 'ERROR: project rombuild.exe is missing or empty; existing ROM preserved.\n' >&2
  exit 1
fi

mkdir -p "$LOG_DIR" "$WINE_HOME" "$WINE_PREFIX"

cd "$ROOT"

Tools/kernel/run_syborg_rom_preprocess.sh

HOME="$WINE_HOME" WINEPREFIX="$WINE_PREFIX" WINEDEBUG=-all wineboot -u >/dev/null 2>&1 || true

mkdir -p "$DRIVE_C"
ln -sfn "$ROOT/Kernel-Corpus/src/epoc32" "$DRIVE_C/epoc32"
ln -sfn "$ROOT/Kernel-Corpus/src/sf" "$DRIVE_C/sf"
ln -sfn "$WORK_DIR" "$DRIVE_C/work"

rm -f "$WORK_DIR/syborgarmv5d.img" "$WORK_DIR/rombuild.log"

WINEPATH='C:\epoc32\tools;C:\epoc32\gcc_mingw\bin;C:\epoc32\release\tools2\rel' \
HOME="$WINE_HOME" \
WINEPREFIX="$WINE_PREFIX" \
WINEDEBUG=-all \
wine cmd /c 'cd /d C:\work && C:\epoc32\tools\rombuild.exe -no-header -type-safe-link rom.oby' \
  > "$LOG_DIR/rombuild_wine.log" 2>&1

if grep -Eiq '^(ERROR:|Unrecognised option)' "$LOG_DIR/rombuild_wine.log"; then
  cat "$LOG_DIR/rombuild_wine.log" >&2
  exit 1
fi

if [ ! -s "$WORK_DIR/syborgarmv5d.img" ]; then
  echo "ERROR: rombuild completed but syborgarmv5d.img was not produced" >&2
  exit 1
fi

ls -l "$WORK_DIR/syborgarmv5d.img"
sha256sum "$WORK_DIR/syborgarmv5d.img"
