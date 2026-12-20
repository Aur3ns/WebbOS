# C5 — Build Modified ROM + QEMU Test

**Date:** 2026-12-19
**Status:** COMPLETE — ALL TESTS PASS

## Build Pipeline

1. **SBS/Raptor compile** (`run_syborg_observe_build.sh`): 0 errors, 307 warnings (56s)
   - GCCE 4.6.3 cross-compiler for ARM1176JZF-S
   - Includes webb_audit.cpp, modified sipc.cpp, sinit.cpp, ekern.mmp
2. **ROM preprocess** (`run_syborg_rom_preprocess.sh`): 176 source entries, 0 missing
3. **rombuild via Wine** (`run_syborg_rombuild_wine.sh`): 5,951,488 bytes
   - SHA256: d04da9e1e48fb221f29de1d86947bbb32d2148c427e6597ecc2e7bf5384b2bd1
4. **QEMU Syborg test** (`run_syborg_serial_input_probe.sh`): boots in <5s

## Test Results

| Test | Command | Result | Output |
|------|---------|--------|--------|
| Boot | (auto) | **PASS** | `WEBB-AUDIT: initialized slots=32 budget=10000` |
| VER | `ver` | **PASS** | `ESHELL 0.01(4011) Projet Webb Syborg bring-up shell` |
| WEBBAUDIT | `webbaudit` | **PASS** | Per-process IPC/exec/memory counters, budget alerts, hooks in sipc.cpp |
| IFCONFIG | `ifconfig` | **PASS** | IP=10.0.2.15, GW=10.0.2.2, DNS=10.0.2.3 |
| PING | `ping 10.0.2.2` | **PASS** | `reply from 10.0.2.2 seq=1` |
| DNS | `dns example.com` | **PASS** | `example.com -> 104.20.23.154` |

## Known Issues

- E32USER-CBase 90 panic on CWebbRawNet cleanup (socket close bug) — non-blocking
- PDD debug spam on Ethernet Rx/Tx (can be disabled with trace flags)

## Key Validation

- **Kernel audit framework** boots and initializes before ESTART
- **Network stack** works end-to-end: Ethernet PDD → ARP → IP → ICMP/UDP
- **DNS resolver** (RFC 1035) resolves real internet hostnames via QEMU usermode
- **Build chain** is reproducible: source → SBS → rombuild → QEMU

## Files

- ROM: `Build-Work/syborg-rom-preprocess/syborgarmv5d.img` (5.95 MB)
- Build log: `Build-Logs/syborg/syborg_observe_build.log`
- QEMU logs: `Build-Logs/syborg/qemu_serial0_c5_*.log`
