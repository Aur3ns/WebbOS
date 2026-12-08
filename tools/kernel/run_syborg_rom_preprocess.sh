#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
LOG_DIR="$ROOT/Build-Logs/syborg"
mkdir -p "$LOG_DIR"

cd "$ROOT"

Tools/kernel/preprocess_syborg_rom_linux.py \
  --clean \
  --type tshell \
  --define SYMBIAN_EXCLUDE_WINSRV \
  --define SYMBIAN_EXCLUDE_DISPLAY_DRIVER \
  --drop-patchdata \
  > "$LOG_DIR/rom_preprocess_linux.log" 2>&1

cat "$LOG_DIR/rom_preprocess_linux.log"
