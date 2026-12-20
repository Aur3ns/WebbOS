# T5 — QEMU Test Harness: DONE

**Date:** 2026-12-19
**File:** `Tools/kernel/syborg_test_harness.py`
**Status:** COMPLETE

## What it does

Python test harness replacing ad-hoc bash scripts for Syborg QEMU test runs.

## CLI

```
syborg_test_harness.py run [suite]      # run boot, network, or all
syborg_test_harness.py list             # list available suites
syborg_test_harness.py report <logdir>  # regenerate report from logs
```

## Suites

| Suite | Steps | Checks | Timeout | Description |
|-------|-------|--------|---------|-------------|
| boot | 1 | 3 | 30s | ESHELL banner + ESTART done + no panic |
| network | 3 | 15 | 90s | Full B1-B5 (WEBBKICK→WEBBNET→WEBBETH) |
| all | — | — | — | Runs all suites sequentially |

## Features

- **QEMU launch**: correct args from `run_syborg_ethernet_test.sh`
- **Serial0 → file**, Serial1 via named pipe for command injection
- **Command injection**: configurable per-step delays (12s boot, 4s WEBBKICK, 3s WEBBNET, 50s WEBBETH)
- **Pattern matching**: regex against serial output for PASS/FAIL markers
- **Failure detection**: KERN-EXEC, panic, FAULT, LEAVE err= patterns
- **Retry on crash**: up to 2 retries (3 attempts total) on non-zero QEMU exit
- **Structured reports**: JSON in `Build-Logs/syborg/harness/<timestamp>/report.json`
- **Color output**: green PASS, red FAIL, yellow SKIP (respects NO_COLOR)
- **Exit code**: 0 all pass, 1 any failure

## Paths

```
QEMU:     Build-Artifacts/syborg/qemu-system-arm-syborg
DTB:      Kernel-Corpus/src/epoc32/rom/syborg/syborg.dtb
ROM:      Build-Work/syborg-rom-preprocess/syborgarmv5d.img
Logs:     Build-Logs/syborg/harness/<YYYYMMDD_HHMMSS>/
```

## Architecture

```
CLI (argparse)
  |
  v
cmd_run → run_suite (per suite)
  |
  v
QemuRunner.run(steps)
  - mkfifo euart1.in / euart1.out
  - bash writer (sleep + printf to pipe)
  - QEMU subprocess with timeout
  - read serial0.log
  |
  v
evaluate_checks(serial_text, checks)
  - strip ANSI
  - regex match each check
  |
  v
report dict → JSON + print_summary
```
