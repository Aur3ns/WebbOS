# C2 — Nokia N8 Driver & Binary Inventory

**Date:** 2026-12-19
**Status:** COMPLETE

## Key Finding: Two-Layer Architecture

The N8 firmware has two distinct software layers:

### 1. ROM Layer (XIP — Execute In Place)
- **Location:** core-rom.bin (23.6 MB extracted)
- **Contents:** Symbian kernel, file server, device drivers, HAL, core networking, comms framework, security, Bluetooth stack, USB stack, WLAN stack, graphics subsystem
- **Source coverage:** **HIGH** — 3,409 MMP targets in Kernel-Corpus cover this layer
- **Packages in Kernel-Corpus:**
  - `sf/os/kernelhwsrv` — 1,273 targets (kernel, file server, e32, device drivers)
  - `sf/os/devicesrv` — 452 targets (HW resource mgmt, sensors, power)
  - `sf/os/persistentdata` — 366 targets (databases, SQL, DBMS)
  - `sf/os/security` — 233 targets (crypto, cert mgmt, secure comms)
  - `sf/os/graphics` — 218 targets (GCE, window server, OpenGL ES stubs)
  - `sf/os/networkingsrv` — 177 targets (TCP/IP, HTTP, DNS, DHCP, SSL)
  - `sf/os/commsfw` — 152 targets (ESock, connection mgmt, data comms)
  - `sf/os/cellularsrv` — 131 targets (telephony, ETel, SMS, SIM)
  - `sf/os/usb` — 106 targets (USB host, mass storage, OTG)
  - `sf/os/bt` — 86 targets (Bluetooth HCI, L2CAP, RFCOMM, A2DP)
  - `sf/os/wlan` — 22 targets (WLAN engine, EAPOL)
  - `sf/adapt/TIWLANWL1271` — 3 targets (TI WiLink WiFi chipset driver)
  - `sf/incubator/modemadaptation` — 28 targets (ISA/ISC modem interface)
  - `sf/adapt/NokiaGraphics` — 1 target (graphics composition ref)
  - `sf/adapt/NokiaOpenmaxil` — 12 targets (OpenMAX IL codecs)

### 2. ROFS Layer (Read-Only File System — Application/Middleware)
- **Location:** ROFS1 at offset 0x01eb003d in CORE FPSX (131.9 MB image, 5,847 files)
- **Binaries:** 2,734 executables (2,337 DLL + 387 EXE + 10 other)
- **Source coverage:** **1.2%** — only 32 binaries have direct MMP target matches
- **Why so low:** Kernel-Corpus has NO `sf/mw/` (middleware) or `sf/app/` (applications) packages. ROFS1 is almost entirely Nokia's proprietary S60/Symbian^3 stack.

## ROFS1 Binary Classification (2,734 binaries, 73.1 MB)

| Category | Count | Size (MB) | Description |
|----------|------:|----------:|-------------|
| UNCATEGORIZED | 2,041 | 30.0 | Nokia S60 platform libraries, misc |
| NOKIA_APPS | 108 | 1.4 | Calendar, Clock, Gallery, Calculator, etc. |
| JAVA_ME | 98 | 4.6 | J9 JVM, JCL, eSwt |
| PIM | 60 | 1.2 | Contacts, Calendar engine |
| QT_FRAMEWORK | 53 | 14.7 | QtCore, QtGui, QtWebKit, QtDeclarative |
| S60_AVKON | 47 | 1.9 | Avkon UI framework |
| MULTIMEDIA_CODEC | 31 | 3.3 | 3GP, AAC, ARC codecs |
| DRM | 31 | 0.2 | OMA DRM |
| NETWORKING_CORE | 24 | 0.4 | Connection monitor, proxy |
| MESSAGING | 24 | 0.3 | SMS/MMS/messaging UI |
| OPEN_SOURCE_LIBS | 22 | 1.0 | libc, libdbus, libglib, etc. |
| TELEPHONY | 19 | 0.4 | Phone app, phonebook |
| EMAIL | 18 | 0.7 | Freestyle email, IMAP |
| GPS_LOCATION | 17 | 0.2 | LBS, SUPL, landmarks |
| BLUETOOTH | 17 | 0.2 | BT UI, profiles |
| WEB_BROWSER | 16 | 6.8 | WebKit, BrowserEngine |
| UI_EFFECTS | 16 | 0.7 | Hitchcock, ALF effects |
| USB | 13 | 0.1 | USB UI, watcher |
| ACCOUNTS | 11 | 0.3 | Account management |
| UID_NAMED | 9 | 0.1 | ECOM plugins (hex-named) |
| WIFI | 9 | 0.1 | Hotspot, WLAN settings UI |
| MULTIMEDIA_HELIX | 8 | 1.0 | Helix player engine |
| MAPS | 6 | 0.0 | MDS, navigation |
| INSTALLER | 6 | 0.1 | SWInstaller, SCR |
| AUDIO | 5 | 0.1 | Audio fetcher, handling |
| CAMERA | 4 | 0.2 | Camera app, ECam ROI |
| SECURITY | 3 | 0.1 | CertManUI |
| POWER | 2 | 0.0 | Battery popup |
| DISPLAY | 2 | 0.0 | GCE render stage |
| CRYPTO_OPENSSL | 2 | 0.5 | libcrypto, libssl |
| DATABASE | 2 | 0.2 | SQLite, SQLDB |
| SYMBIAN_CORE | 2 | 0.0 | econs, euserhl |
| SENSOR | 2 | 0.0 | Sensor provider/service |
| Others | 6 | ~3.0 | Flash, video engine, search, social, OVI |

## Hardware-Critical Subsystems in ROFS1

| Subsystem | Binaries | Source | Proprietary | Key binaries |
|-----------|----------|--------|-------------|-------------|
| Audio/Codecs | 36 | 1 | 35 | arcavcodecs.dll (890K), arcimagecodecs.dll (764K) |
| Video/HDMI | 43 | 2 | 41 | flash.dll (1.5M), amvesession.dll (815K) |
| Camera | 4 | 0 | 4 | cameraapp.exe (214K), ecamroi.dll |
| GPS | 17 | 0 | 17 | blid.exe (42K), suplposmsgplugin.dll |
| WiFi | 9 | 0 | 9 | wlansniffer.exe (18K), hotspotserver.exe |
| Bluetooth | 17 | 0 | 17 | btnotif.dll (28K), btuiplugin.dll (23K) |
| Modem/Telephony | 19 | 1 | 18 | phoneuiview.dll (63K), phoneengine.dll |
| USB | 13 | 1 | 12 | usbotgwatcher.dll (27K), usbwatcher.exe |
| GPU/Effects | 16 | 0 | 16 | hitchcock.dll (300K), alfappservercore.dll (114K) |
| Sensors | 3 | 0 | 3 | sensorprovider.dll, lightpdd.pdd |
| Display | 2 | 0 | 2 | gcerenderstage.dll, displaytextcmd.dll |

## Implications for Projet Webb

1. **Kernel/OS layer: FULLY modifiable.** The 3,409 source targets cover the entire kernel, drivers, networking stack, file system, security — everything we need for the hardened OS.

2. **Middleware/App layer: REPLACEABLE.** The 2,702 proprietary ROFS1 binaries are userspace S60/Symbian^3 apps and UI framework. For the "retro GrapheneOS" use case:
   - **Don't need most of these** — we're replacing the UI with custom shells
   - **Qt framework** (53 DLLs, 14.7 MB): available as open source, can be rebuilt
   - **OpenSSL** (libcrypto.dll, libssl.dll): available as open source, can be rebuilt
   - **libc/POSIX** (22 DLLs): open-source ports exist

3. **Hardware HAL is in ROM, not ROFS1.** The critical hardware drivers (WiFi chipset driver TIWLANWL1271, Bluetooth HCI, USB controller, display controller) are in the ROM layer where we HAVE source.

4. **ROFS1 proprietary binaries are USERSPACE** — they can be:
   - Replaced with open-source alternatives
   - Stubbed out if not needed
   - Reverse-engineered at the API level (exported symbols in DEF files)

5. **Path forward for 100% coverage:**
   - ROM layer: modify kernel + drivers directly from source (3,409 targets)
   - ROFS1 layer: strip to minimum needed, replace with custom Qt/POSIX apps
   - Hardware-specific proprietary blobs: only camera sensor init and GPU shader compiler are truly opaque

## Files

- `Build-Artifacts/n8-firmware/driver-inventory.tsv` — Full 2,734-entry inventory
- `Build-Artifacts/n8-firmware/rofs1-manifest.tsv` — Complete ROFS1 file listing with SHA256
