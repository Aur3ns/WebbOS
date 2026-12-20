# 3 Quick Wins + 5 Advanced Candidates — COMPLETE

**Date:** 2026-12-19
**Status:** ALL DONE (advanced mode)

## Quick Win 1: Phase 1.4 — FPSX Toolkit (Python)

**File:** `Tools/firmware/fpsx_toolkit.py` (1028 lines)
**Type:** Full CLI toolkit

Subcommands:
- `info` — header, TOC NAND partition map, data signatures, NALO markers
- `verify` — CRC32 verification against VPL file or expected values
- `extract` — extract all discoverable partitions to directory
- `extract-partition` — single named partition extraction
- `replace` — in-place partition replacement with CRC32 recompute
- `nalo` — NALO signature block analysis
- `vpl` — VPL file operations

Target devices: Nokia N8 (RM-596) and Nokia N95 (RM-159) BB5 Elf2flash images.

## Quick Win 2: Phase 4.1 — N8 BSP Skeleton

**Directory:** `Kernel-Corpus/targets/n8-rm596/`
**Files created:**

```
n8-rm596/
├── variant.mmh                        # CPU (ARM1176JZF-S), clocks, RAM, OMAP3630 register defines
├── assp/
│   ├── omap3630_assp.h                # Full OMAP3630 register map (L4, CM, PRM, INTC, DMA, timers, etc)
│   ├── omap3630_gpio.h                # 6-bank GPIO map + N8 pin assignments (WiFi, BT, NFC, HDMI, etc)
│   ├── omap3630_i2c.h                 # 4-bus I2C map + all N8 device addresses (PMIC, codec, sensor, etc)
│   └── omap3630_dss.h                 # Display subsystem (DSS/DISPC/DSI/VENC) + AMOLED + HDMI registers
├── rom/
│   ├── header.iby                     # ROM config (memory model, addresses, debug)
│   └── kernel.iby                     # Full kernel ROM recipe (kernel, ASSP, all drivers)
└── proprietary/
    ├── INVENTORY.md                   # Complete subsystem inventory with status/strategy per component
    ├── modem/README.md                # Modem = SKIPPED (WiFi-only decision)
    ├── gpu/sgx530_stub.h              # PowerVR SGX530 registers + strategy
    ├── camera/camera_stub.h           # 12MP ISP + sensor registers
    ├── audio/tlv320aic34_regs.h       # Full TI codec register map (from public datasheet)
    ├── hdmi/tda19989_stub.h           # NXP HDMI transmitter registers + modes
    ├── nfc/pn544_stub.h               # NXP NFC controller registers
    └── gps/gps_nmea_stub.h            # GPS/NMEA interface
```

Key registers documented:
- OMAP3630 L4 interconnect, CM, PRM, INTC, SDMA, 12 GP timers, WDT, 4 UARTs, 4 I2C, 2 SPI, 2 MMC
- Display: DSS, DISPC (3 pipelines), DSI (MIPI for AMOLED), VENC (TV out)
- GPIO: 192 pins with N8-specific assignments (WiFi, BT, HDMI HPD, NFC, touch, sensors)
- I2C topology: all 4 buses with every device address (PMIC, codec, camera, NFC, HDMI, accel, mag, prox)

## Quick Win 3: Phase 3.1 — Kernel Audit Framework

**Files:**
- `kernel/eka/include/kernel/webb_trace.h` — Header with structures, inline methods, compile-time gates
- `kernel/eka/kernel/webb_audit.cpp` — Implementation (Init, FindOrCreate, Dump, DumpProcess, Reset)
- `kernel/eka/kernel/sipc.cpp` — IPC send hook (RecordIpcSend per message)
- `kernel/eka/kernel/sexec.cpp` — Process resume hook (RecordExec per process start)
- `kernel/eka/memmodel/epoc/multiple/mchunk.cpp` — Memory tracking hook (RecordMemAlloc/Free per chunk adjust)

Features:
- 32-slot per-process tracking (PID, IPC send/recv counts, exec count, memory alloc/free/high-water)
- Per-process IPC budget with over-budget alerting via Kern::Printf
- Atomic operations on hot paths (lock-free counters)
- Global totals (IPC, exec, memory)
- Dump/Reset commands
- WEBBAUDIT shell command for user access

## Advanced Candidate 1: ESHELL Network Commands

**File:** `etshell/ts_com.cpp`
**Commands added:**

| Command | Description | Implementation |
|---------|-------------|----------------|
| PING <ip> | ICMP echo request | ARP resolve + Ping via CWebbRawNet |
| DNS <host> | DNS A record resolve | UDP query to 10.0.2.3 |
| TCP <ip> <port> [data] | TCP connect + send/recv | 3-way handshake, data, close |
| UDP <ip> <port> <data> | UDP send | Direct datagram send |
| ARP [ip] | ARP resolve or cache dump | Cache lookup/resolve |
| IFCONFIG [ip gw mask] | Interface config | Show/set network parameters |
| NETSTAT | TCP state + routing | Full network status display |
| WEBBAUDIT [reset] | Kernel audit dump/reset | Debug port output |

All commands use CWebbRawNet (raw PDD, ESock bypass). Helper functions: ParseIPv4, OpenNetStackL.

## Advanced Candidate 2: DNS Resolver

**Files:** `webb_rawnet.h/.cpp`
**Functions:**
- `DnsResolve(hostname, addr, timeout)` — Full A record resolution
- `BuildDnsQuery(buf, hostname, txId)` — DNS query packet builder
- `ParseDnsResponse(data, len, txId, addr)` — Response parser

UDP query to configured DNS server (default 10.0.2.3), standard DNS wire format.

## Advanced Candidate 3: FPSX Toolkit (same as Quick Win 1 — upgraded to advanced)

See Quick Win 1 above.

## Advanced Candidate 4: Kernel Audit Framework (same as Quick Win 3 — upgraded)

See Quick Win 3 above. Added:
- Process exec tracking in sexec.cpp (ProcessResume hook)
- Memory tracking in mchunk.cpp (Adjust hook)
- WEBBAUDIT shell command
- NETSTAT command

## Advanced Candidate 5: QEMU Test Harness

**File:** `Tools/kernel/syborg_test_harness.py` (447 lines)
**Type:** Python test framework

Features:
- Structured test suite definition
- QEMU process management (launch, serial injection, cleanup)
- Serial output parsing with PASS/FAIL/SKIP regex matching
- JSON + human-readable report generation
- Multiple test suites (boot, network, crypto, all)
- Configurable timeouts per test
- Signal handling for clean shutdown

## Build Verification

```
Eshell build: 0 errors, 11 warnings (all pre-existing GCC 4.6 quirks)
ROM: 5947392 bytes
SHA256: a5bdea6defecbeb08b8e557ff839a66c704a203394c845c20b2ac52e66b8ce9a
QEMU test: B1-B5 all PASS
```
