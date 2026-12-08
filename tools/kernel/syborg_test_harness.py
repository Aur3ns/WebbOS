#!/usr/bin/env python3
"""
Syborg QEMU test harness — structured test runner for WebbOS Symbian.

Replaces ad-hoc bash scripts with repeatable, parseable test suites.
Launches QEMU, injects serial commands, parses output for PASS/FAIL/SKIP,
generates JSON + human-readable reports.

Usage:
    syborg_test_harness.py run [suite]      # run a suite (default: all)
    syborg_test_harness.py list             # list available suites
    syborg_test_harness.py report <logdir>  # regenerate report from logs
"""

import argparse
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from datetime import datetime
from pathlib import Path

# ── Paths (relative to project root) ────────────────────────────────

PROJECT = Path(__file__).resolve().parent.parent.parent
QEMU    = PROJECT / "Build-Artifacts" / "syborg" / "qemu-system-arm-syborg"
DTB     = PROJECT / "Kernel-Corpus" / "src" / "epoc32" / "rom" / "syborg" / "syborg.dtb"
ROM     = PROJECT / "Build-Work" / "syborg-rom-preprocess" / "syborgarmv5d.img"
LOG_ROOT = PROJECT / "Build-Logs" / "syborg" / "harness"

# ── Colors ───────────────────────────────────────────────────────────

NO_COLOR = os.environ.get("NO_COLOR", "") != "" or not sys.stdout.isatty()

def _c(code, text):
    return text if NO_COLOR else f"\033[{code}m{text}\033[0m"

def green(t):  return _c("32", t)
def red(t):    return _c("31", t)
def yellow(t): return _c("33", t)
def bold(t):   return _c("1", t)
def dim(t):    return _c("2", t)

# ── Result types ─────────────────────────────────────────────────────

PASS = "PASS"
FAIL = "FAIL"
SKIP = "SKIP"
ERROR = "ERROR"

STATUS_FMT = {
    PASS:  lambda t: green(t),
    FAIL:  lambda t: red(t),
    SKIP:  lambda t: yellow(t),
    ERROR: lambda t: red(t),
}

# ── Test suite definitions ───────────────────────────────────────────

# Each suite: list of steps.
# Each step: (delay_before_s, command_to_send, wait_after_s, list_of_checks)
# Each check: (label, pattern_regex, expected_status)
#   expected_status: PASS if pattern found means pass, FAIL if found means fail

SUITES = {
    "boot": {
        "description": "Boot Syborg, verify ESHELL prompt appears",
        "timeout": 30,
        "steps": [
            (20, "", 0),  # keep pipe open long enough for boot
        ],
        "checks": [
            ("ESHELL banner", r"ESHELL\s+\d+\.\d+", PASS),
            ("ESTART done", r"WEBB-ESTART StartSystem done", PASS),
            ("Kernel panic", r"(?i)KERN-EXEC|panic|FAULT", FAIL),
        ],
    },
    "network": {
        "description": "Full network stack validation (B1-B5)",
        "timeout": 90,
        "steps": [
            (12, "WEBBKICK", 4),
            (0,  "WEBBNET",  3),
            (0,  "WEBBETH",  50),
        ],
        "checks": [
            # B1
            ("B1 PDD load",           r"LoadPDD Ethernet r=0",                PASS),
            ("B1 LDD load",           r"LoadLDD Ethernet r=0",                PASS),
            ("B1 device open",        r"RBusDevEthernet Open\(0\) r=0",       PASS),
            # B2
            ("B2 socket open",        r"B2 PASS",                             PASS),
            # B3
            ("B3 ARP resolved",       r"B3 PASS",                             PASS),
            ("B3 ARP DNS",            r"B3 ARP DNS r=0",                      PASS),
            # B4
            ("B4a ICMP ping",         r"B4a PASS",                            PASS),
            ("B4b DNS ping",          r"B4b (PASS|SKIP)",                     PASS),
            ("B4c UDP send",          r"B4c PASS",                            PASS),
            ("B4d TCP routing",       r"B4d PASS",                            PASS),
            # B5
            ("B5 SSH concept",        r"B5 PASS",                             PASS),
            ("B5 conclusion",         r"B5 CONCLUSION",                       PASS),
            # Failures
            ("Kernel panic",          r"(?i)KERN-EXEC|panic|FAULT",           FAIL),
            ("LEAVE error",           r"LEAVE err=",                          FAIL),
            # Done marker
            ("WebbEth complete",      r"WebbEth done",                        PASS),
        ],
    },
}

# ── QEMU runner ──────────────────────────────────────────────────────

class QemuRunner:
    """Launch QEMU with serial pipes, inject commands, capture output."""

    def __init__(self, log_dir: Path, timeout: int):
        self.log_dir = log_dir
        self.timeout = timeout
        self.serial0_log = log_dir / "serial0.log"
        self.serial1_log = log_dir / "serial1.log"
        self.boot_log = log_dir / "boot.log"
        self.pipe_dir = None
        self.qemu_proc = None
        self.cat_proc = None

    def _check_prereqs(self):
        missing = []
        if not QEMU.exists():
            missing.append(f"QEMU binary: {QEMU}")
        if not DTB.exists():
            missing.append(f"DTB: {DTB}")
        if not ROM.exists():
            missing.append(f"ROM: {ROM}")
        if missing:
            raise FileNotFoundError("Missing:\n  " + "\n  ".join(missing))

    def run(self, steps):
        """Run QEMU, inject commands from steps, return (serial0_text, qemu_rc)."""
        self._check_prereqs()
        self.log_dir.mkdir(parents=True, exist_ok=True)

        self.pipe_dir = Path(tempfile.mkdtemp(prefix="syborg_pipe_"))
        pipe_base = self.pipe_dir / "euart1"
        os.mkfifo(str(pipe_base) + ".in")
        os.mkfifo(str(pipe_base) + ".out")

        try:
            # Drain serial1 pipe output to file
            self.cat_proc = subprocess.Popen(
                ["cat", str(pipe_base) + ".out"],
                stdout=open(self.serial1_log, "w"),
                stderr=subprocess.DEVNULL,
            )

            # Writer: inject commands with timing
            writer_script = self._build_writer_script(steps)
            self.writer_proc = subprocess.Popen(
                ["bash", "-c", writer_script],
                stdout=open(str(pipe_base) + ".in", "w"),
                stderr=subprocess.DEVNULL,
            )

            # Launch QEMU
            with open(self.boot_log, "w") as boot_f:
                self.qemu_proc = subprocess.Popen(
                    [
                        str(QEMU),
                        "-M", str(DTB),
                        "-kernel", str(ROM),
                        "-serial", f"file:{self.serial0_log}",
                        "-serial", f"pipe:{pipe_base}",
                        "-monitor", "null",
                        "-net", "nic",
                        "-net", "user",
                    ],
                    stdout=boot_f,
                    stderr=subprocess.STDOUT,
                )

            try:
                rc = self.qemu_proc.wait(timeout=self.timeout)
            except subprocess.TimeoutExpired:
                self.qemu_proc.kill()
                self.qemu_proc.wait()
                rc = 124  # match timeout(1) convention

            # Read serial0
            time.sleep(0.5)  # let pipe flush
            serial0_text = ""
            if self.serial0_log.exists():
                serial0_text = self.serial0_log.read_bytes().decode("latin-1", errors="replace")

            return serial0_text, rc

        finally:
            for proc in [getattr(self, "cat_proc", None),
                         getattr(self, "writer_proc", None)]:
                if proc and proc.poll() is None:
                    proc.kill()
                    proc.wait()
            if self.pipe_dir and self.pipe_dir.exists():
                shutil.rmtree(self.pipe_dir, ignore_errors=True)

    def _build_writer_script(self, steps):
        lines = []
        for delay_before, cmd, wait_after in steps:
            if delay_before > 0:
                lines.append(f"sleep {delay_before}")
            if cmd:
                lines.append(f"printf '{cmd}\\r'")
            if wait_after > 0:
                lines.append(f"sleep {wait_after}")
        if not lines:
            lines.append("sleep 20")
        return "\n".join(lines)


# ── Check evaluator ──────────────────────────────────────────────────

def _strip_ansi(text):
    """Remove VT100 escape sequences from serial output."""
    return re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", text)

def evaluate_checks(serial_text, checks):
    """
    Evaluate each check against serial output.
    Returns list of (label, status, detail).
    """
    clean = _strip_ansi(serial_text)
    results = []

    for label, pattern, expected in checks:
        m = re.search(pattern, clean)
        if expected == PASS:
            if m:
                results.append((label, PASS, m.group(0).strip()[:80]))
            else:
                results.append((label, FAIL, f"pattern not found: {pattern}"))
        elif expected == FAIL:
            if m:
                results.append((label, FAIL, m.group(0).strip()[:80]))
            # If not found, that's good — don't add a result (absence of failure isn't a test)

    return results


# ── Suite runner ─────────────────────────────────────────────────────

def run_suite(name, suite_def, log_dir, retries=3):
    """Run a test suite with optional retries on QEMU crash. Returns report dict."""
    print(bold(f"\n{'='*60}"))
    print(bold(f"  Suite: {name}"))
    print(bold(f"  {suite_def['description']}"))
    print(bold(f"{'='*60}"))

    for attempt in range(1, retries + 1):
        attempt_dir = log_dir / f"{name}_attempt{attempt}"
        runner = QemuRunner(attempt_dir, suite_def["timeout"])

        print(f"\n  Attempt {attempt}/{retries}...")
        t0 = time.monotonic()

        try:
            serial_text, qemu_rc = runner.run(suite_def.get("steps", []))
        except FileNotFoundError as e:
            print(red(f"  ERROR: {e}"))
            return _make_report(name, suite_def, [], 0, ERROR,
                                f"prereq missing: {e}", attempt_dir)
        except Exception as e:
            print(red(f"  ERROR: {e}"))
            if attempt < retries:
                print(yellow("  Retrying..."))
                continue
            return _make_report(name, suite_def, [], 0, ERROR,
                                str(e), attempt_dir)

        elapsed = time.monotonic() - t0

        # QEMU crash (not timeout) → retry
        if qemu_rc not in (0, 124) and attempt < retries:
            print(yellow(f"  QEMU exited with rc={qemu_rc}, retrying..."))
            continue

        results = evaluate_checks(serial_text, suite_def.get("checks", []))
        _print_results(results, elapsed, qemu_rc)

        overall = _overall_status(results)
        return _make_report(name, suite_def, results, elapsed, overall,
                            f"qemu_rc={qemu_rc}", attempt_dir)

    return _make_report(name, suite_def, [], 0, ERROR,
                        "all retries exhausted", log_dir / f"{name}_exhausted")


def _overall_status(results):
    if any(s == FAIL for _, s, _ in results):
        return FAIL
    if not any(s == PASS for _, s, _ in results):
        return ERROR
    return PASS


def _print_results(results, elapsed, qemu_rc):
    for label, status, detail in results:
        fmt = STATUS_FMT.get(status, str)
        icon = {"PASS": "+", "FAIL": "X", "SKIP": "-", "ERROR": "!"}[status]
        print(f"  [{fmt(icon)}] {label:30s} {dim(detail[:50])}")
    print(f"\n  {dim(f'Elapsed: {elapsed:.1f}s  QEMU rc: {qemu_rc}')}")


def _make_report(name, suite_def, results, elapsed, overall, note, log_dir):
    return {
        "suite": name,
        "description": suite_def["description"],
        "timestamp": datetime.now().isoformat(),
        "elapsed_s": round(elapsed, 2),
        "overall": overall,
        "note": note,
        "log_dir": str(log_dir),
        "checks": [
            {"label": label, "status": status, "detail": detail}
            for label, status, detail in results
        ],
    }


# ── Report generation ────────────────────────────────────────────────

def print_summary(reports):
    print(bold(f"\n{'='*60}"))
    print(bold("  SUMMARY"))
    print(bold(f"{'='*60}"))

    all_pass = True
    for r in reports:
        overall = r["overall"]
        fmt = STATUS_FMT.get(overall, str)
        passed = sum(1 for c in r["checks"] if c["status"] == PASS)
        failed = sum(1 for c in r["checks"] if c["status"] == FAIL)
        total = len(r["checks"])
        print(f"  {fmt(overall):>12s}  {r['suite']:20s}  "
              f"{passed}/{total} checks  {r['elapsed_s']:.1f}s")
        if overall != PASS:
            all_pass = False
            for c in r["checks"]:
                if c["status"] == FAIL:
                    print(f"               {red('X')} {c['label']}: {c['detail'][:60]}")

    print()
    return all_pass


def save_report(reports, log_dir):
    report_path = log_dir / "report.json"
    report_path.write_text(json.dumps(reports, indent=2))
    print(dim(f"  Report: {report_path}"))
    return report_path


def load_report(log_dir):
    report_path = Path(log_dir) / "report.json"
    if not report_path.exists():
        print(red(f"No report.json in {log_dir}"))
        sys.exit(1)
    return json.loads(report_path.read_text())


# ── CLI ──────────────────────────────────────────────────────────────

def cmd_run(args):
    suite_names = [args.suite] if args.suite != "all" else list(SUITES.keys())

    # Validate
    for name in suite_names:
        if name not in SUITES:
            print(red(f"Unknown suite: {name}"))
            print(f"Available: {', '.join(SUITES.keys())}")
            sys.exit(1)

    ts = datetime.now().strftime("%Y%m%d_%H%M%S")
    log_dir = LOG_ROOT / ts
    log_dir.mkdir(parents=True, exist_ok=True)
    print(dim(f"  Logs: {log_dir}"))

    reports = []
    for name in suite_names:
        report = run_suite(name, SUITES[name], log_dir)
        reports.append(report)

    save_report(reports, log_dir)
    all_pass = print_summary(reports)
    sys.exit(0 if all_pass else 1)


def cmd_list(args):
    print(bold("Available test suites:"))
    print()
    for name, suite in SUITES.items():
        checks = len(suite.get("checks", []))
        steps = len(suite.get("steps", []))
        print(f"  {bold(name):25s} {suite['description']}")
        tout = suite["timeout"]
        print(f"  {'':25s} {dim(f'{steps} steps, {checks} checks, timeout {tout}s')}")
        print()
    print(f"  {bold('all'):25s} Run all suites sequentially")


def cmd_report(args):
    reports = load_report(args.logdir)
    print_summary(reports)


def main():
    parser = argparse.ArgumentParser(
        description="Syborg QEMU test harness for WebbOS",
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    sub = parser.add_subparsers(dest="command")

    p_run = sub.add_parser("run", help="Run a test suite")
    p_run.add_argument("suite", nargs="?", default="all",
                       help="Suite name or 'all' (default: all)")
    p_run.set_defaults(func=cmd_run)

    p_list = sub.add_parser("list", help="List available suites")
    p_list.set_defaults(func=cmd_list)

    p_report = sub.add_parser("report", help="Regenerate report from logs")
    p_report.add_argument("logdir", help="Path to log directory with report.json")
    p_report.set_defaults(func=cmd_report)

    args = parser.parse_args()
    if not hasattr(args, "func"):
        parser.print_help()
        sys.exit(1)
    args.func(args)


if __name__ == "__main__":
    main()
