# C4 — ABI Exports Matching

**Date:** 2026-12-19
**Status:** COMPLETE

## Two-Layer Architecture Confirmed

The firmware has two distinct layers with very different source coverage:

### ROM Layer (kernel/drivers) — FULL SOURCE COVERAGE

4,453 MMP build targets + 2,010 DEF export files across 22 subsystems.
This is the layer we modify for WebbOS. Everything critical is here.

| Subsystem | MMP Targets | DEF Files | Coverage |
|-----------|-------------|-----------|----------|
| sf/os/kernelhwsrv | 1,308 | 502 | Kernel, HAL, file server, memory model |
| sf/os/devicesrv | 1,089 | 286 | Sensors, power management, HW resource mgr |
| sf/os/persistentdata | 375 | 37 | SQLite, DBMS |
| sf/os/security | 350 | 163 | AES, RSA, X.509, PKCS, cert stores |
| sf/os/graphics | 284 | 130 | Display, WindowServer, GDI, OpenGL ES |
| sf/os/networkingsrv | 238 | 135 | TCP/IP, ESock, DNS, HTTP |
| sf/os/commsfw | 168 | 84 | Comms framework (ESock, C32) |
| sf/os/cellularsrv | 153 | 108 | ETel, TSY, ISI, SMS, GPRS |
| sf/os/usb | 124 | 32 | USB peripheral, host, OTG, NCM |
| sf/os/bt | 90 | 46 | Full BT stack (HCI, L2CAP, RFCOMM, SDP, PAN, A2DP) |
| sf/adapt/stubs | 75 | 58 | Stub implementations |
| sf/incubator/modemadaptation | 38 | 48 | ISA/ISC modem adaptation |
| sf/adapt/Qemu | 33 | 22 | Syborg BSP (QEMU validation) |
| sf/adapt/beagleboard | 31 | 10 | OMAP3530 BSP (N8 reference) |
| sf/os/boardsupport | 24 | 3 | Generic BSP (PDD/LDD templates) |
| sf/os/wlan | 22 | 10 | WLAN framework |
| sf/os/openmaxil | 11 | 10 | OpenMAX IL multimedia |
| sf/adapt/NokiaOpenmaxil | 12 | 2 | Nokia OpenMAX adaptation |
| sf/adapt/TIWLANWL1271 | 3 | 2 | TI WiLink WL1271 WiFi driver |
| sf/adapt/NokiaGraphics | 3 | 0 | Surface manager driver |

### ROFS1 Layer (middleware/apps) — 98.8% PROPRIETARY

2,734 firmware binaries in ROFS1. Only 33 (1.2%) have source matches.

- **GOLDEN** (DEF + MMP = ABI-compatible rebuild): 15 binaries
- **DEF_ONLY**: 1 binary
- **MMP_ONLY**: 16 binaries
- **NO_SOURCE**: 2,701 binaries (98.8%)

Reason: Kernel-Corpus contains sf/os/ and sf/adapt/ (open-sourced layers) but NOT sf/mw/ (middleware) or sf/app/ (applications).

### Golden DLLs (can rebuild ABI-compatible from source)

| Binary | Size | Exports | Subsystem |
|--------|------|---------|-----------|
| libglesv2.dll | 2,853 | 249 | OpenGL ES 2.0 |
| sqlite3.dll | 238,107 | 154 | SQLite database |
| econs.dll | 5,920 | 33 | Console I/O |
| ewsrv.exe | 151,172 | 31 | Window server |
| usbhostms.pxy | 4,950 | 19 | USB host mass storage |
| utraceuser.dll | 1,816 | 19 | UTrace framework |
| ncminternalsrv.dll | 756 | 12 | USB NCM networking |
| punycodeconverter.dll | 7,062 | 2 | IDN/Punycode |

### Critical Gaps (large NO_SOURCE in ROFS1)

These are proprietary but we **keep them as binaries** (user decision: keep S60 userspace):

| Binary | Size | Notes |
|--------|------|-------|
| browserengine.dll | 5.6 MB | Nokia WebKit fork — to modernize |
| qtwebkit.dll | 5.4 MB | Qt WebKit — open source, recompilable |
| qtgui.dll | 2.7 MB | Qt GUI — open source, recompilable |
| qtcore.dll | 912 KB | Qt Core — open source, recompilable |
| avkon.dll | 632 KB | S60 Avkon UI — proprietary, keep binary |
| libcrypto.dll | 439 KB | OpenSSL — open source, recompilable |
| j9vmall23.dll | 428 KB | IBM J9 JVM — proprietary, keep for Java games |

### Impact for Projet Webb

1. **ROM modifications** (kernel hardening, drivers): We have FULL source + DEF exports. Can rebuild any ROM component ABI-compatible.
2. **ROFS1 modifications** (strip DRM+SMS, add Discord): Work at the binary level — remove unwanted DLLs, keep the rest as-is.
3. **Qt/OpenSSL/SQLite**: Although in ROFS1 as "proprietary" blobs, these ARE open source — can be recompiled from upstream sources when modernization is needed (browser TLS upgrade, etc.).
4. **WiFi stack**: Complete chain from TI WL1271 PDD (sf/adapt) through WLAN NIF (sf/os/wlan) to ESock — all source available.
5. **Bluetooth**: Full stack source from HCI up to profiles (90 targets, 46 DEF files).

## Files

- `Build-Artifacts/n8-firmware/abi-exports-match.tsv` — 2,734 entries with match status
- `Build-Artifacts/n8-firmware/driver-inventory.tsv` — C2 inventory (reference)
- `Build-Artifacts/n8-firmware/rofs1-manifest.tsv` — C1 manifest (reference)
