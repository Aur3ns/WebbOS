#!/usr/bin/env bash
set -euo pipefail

# Syborg QEMU with Ethernet (virtio-net + user-mode networking)
# B1/B2: verify Ethernet PDD creates interface + test IP connectivity
#
# Sends WEBBKICK (start C32 comms framework) then WEBBNET (list protocols)
# then WEBBOPEN (open UDP socket to trigger NIF load) via serial pipe.

RUN_TIMEOUT="${RUN_TIMEOUT:-90s}"
INPUT_DELAY="${INPUT_DELAY:-12}"

QEMU="Build-Artifacts/syborg/qemu-system-arm-syborg"
DTB="Kernel-Corpus/src/epoc32/rom/syborg/syborg.dtb"
ROM="Build-Work/syborg-rom-preprocess/syborgarmv5d.img"
LOG_DIR="Build-Logs/syborg"
SERIAL0_LOG="$LOG_DIR/qemu_serial0_ethernet.log"
SERIAL1_LOG="$LOG_DIR/qemu_serial1_ethernet.log"
BOOT_LOG="$LOG_DIR/qemu_boot_ethernet.log"

mkdir -p "$LOG_DIR"

PIPE_DIR="$(mktemp -d)"
PIPE_BASE="$PIPE_DIR/euart1"
mkfifo "$PIPE_BASE.in" "$PIPE_BASE.out"

cat "$PIPE_BASE.out" > "$SERIAL1_LOG" &
CAT_PID=$!

# Send commands after boot completes
(
    sleep "$INPUT_DELAY"
    printf 'WEBBKICK\r'
    sleep 4
    printf 'WEBBNET\r'
    sleep 3
    printf 'WEBBETH\r'
    sleep 50
) > "$PIPE_BASE.in" &
WRITER_PID=$!

cleanup() {
    kill "$CAT_PID" "$WRITER_PID" 2>/dev/null || true
    rm -rf "$PIPE_DIR"
}
trap cleanup EXIT

set +e
timeout "$RUN_TIMEOUT" "$QEMU" \
    -M "$DTB" \
    -kernel "$ROM" \
    -serial "file:$SERIAL0_LOG" \
    -serial "pipe:$PIPE_BASE" \
    -monitor null \
    -net nic -net user \
    > "$BOOT_LOG" 2>&1
RC=$?
set -e

printf 'qemu_rc=%s\n' "$RC"
printf 'serial0=%s\n' "$SERIAL0_LOG"
printf 'serial1=%s\n' "$SERIAL1_LOG"
printf 'boot=%s\n' "$BOOT_LOG"

echo ""
echo "=== Boot log ==="
cat "$BOOT_LOG" 2>/dev/null || echo "(empty)"

echo ""
echo "=== Serial0 — network markers ==="
grep -i "sock\|esock\|c32\|nif\|tcp\|ip\|net\|comm\|eth\|lan\|agent\|bearer\|iap\|connect\|cccccc\|cenrep\|WEBB\|proto\|virtio\|enet\|PDD\|LDD\|errno\|err\|fail" \
  "$SERIAL0_LOG" 2>/dev/null | head -60

echo ""
echo "=== Serial0 — last 40 lines ==="
tail -40 "$SERIAL0_LOG" 2>/dev/null || echo "(empty)"

exit 0
