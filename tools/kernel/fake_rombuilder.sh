#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT_DIR="$ROOT/Build-Logs/syborg/rom_probe_capture"
mkdir -p "$OUT_DIR"

printf '%s\n' "$@" > "$OUT_DIR/rombuilder.args"
if [ -f rom.oby ]; then
  cp rom.oby "$OUT_DIR/rom.oby"
fi

echo "fake_rombuilder: captured arguments and rom.oby"
