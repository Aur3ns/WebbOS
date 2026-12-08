#!/usr/bin/env bash
set -euo pipefail

LABEL="${1:-ecomm_raw_ebuf}"
INPUT_TEXT="${2:-ver\r}"
INPUT_DELAY="${INPUT_DELAY:-10}"
RUN_TIMEOUT="${RUN_TIMEOUT:-24s}"

QEMU="Build-Artifacts/syborg/qemu-system-arm-syborg"
DTB="Kernel-Corpus/src/epoc32/rom/syborg/syborg.dtb"
ROM="Build-Work/syborg-rom-preprocess/syborgarmv5d.img"
LOG_DIR="Build-Logs/syborg"
RUN_DIR="Build-Work/syborg-serial-probe-${LABEL}-$$"
PIPE_BASE="$RUN_DIR/euart1"

mkdir -p "$LOG_DIR" "$RUN_DIR"
mkfifo "$PIPE_BASE.in" "$PIPE_BASE.out"

SERIAL0_LOG="$LOG_DIR/qemu_serial0_${LABEL}.log"
SERIAL1_LOG="$LOG_DIR/qemu_serial1_${LABEL}.log"
BOOT_LOG="$LOG_DIR/qemu_boot_${LABEL}.log"

cat "$PIPE_BASE.out" > "$SERIAL1_LOG" &
CAT_PID=$!

(
	sleep "$INPUT_DELAY"
	printf '%b' "$INPUT_TEXT" > "$PIPE_BASE.in"
) &
WRITER_PID=$!

cleanup()
	{
	kill "$CAT_PID" "$WRITER_PID" >/dev/null 2>&1 || true
	}
trap cleanup EXIT

set +e
timeout "$RUN_TIMEOUT" "$QEMU" \
	-M "$DTB" \
	-kernel "$ROM" \
	-serial "file:$SERIAL0_LOG" \
	-serial "pipe:$PIPE_BASE" \
	-monitor null \
	> "$BOOT_LOG" 2>&1
RC=$?
set -e

printf 'qemu_rc=%s\n' "$RC"
printf 'serial0=%s\n' "$SERIAL0_LOG"
printf 'serial1=%s\n' "$SERIAL1_LOG"
printf 'boot=%s\n' "$BOOT_LOG"
exit 0
