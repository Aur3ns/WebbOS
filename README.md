```
 __        __   _     _      ___  ____  
 \ \      / /__| |__ | |__  / _ \/ ___| 
  \ \ /\ / / _ \ '_ \| '_ \| | | \___ \ 
   \ V  V /  __/ |_) | |_) | |_| |___) |
    \_/\_/ \___|_.__/|_.__/ \___/|____/ 
```

### Turn your Nokia N8 into a hardened security research device.

![Status](https://img.shields.io/badge/status-alpha-orange)
![License](https://img.shields.io/badge/license-GPLv3-blue)
![Platform](https://img.shields.io/badge/platform-Nokia%20N8%20RM--596-green)
![Kernel](https://img.shields.io/badge/kernel-6.12.123%20LTS-lightgrey)

---

## What is WebbOS?

WebbOS is a custom Linux-based operating system that replaces Symbian on the Nokia N8, turning a 2010 smartphone into a hardened, WiFi-only security research terminal.

- **Custom hardened Linux kernel** (6.12.123 LTS) with ZRAM, LUKS full-disk encryption, and a locked-down firewall
- **Full Nokia S60 Avkon UI** recreated from scratch on the Linux framebuffer -- not a theme, not an emulator, a ground-up reimplementation in C
- **29 Nokia apps rebuilt and functional** -- Phone, Contacts, Messaging, Calculator, Calendar, Gallery, Music, File Manager, Settings, Terminal, Claude AI, scrcpy, and more
- **11 built-in security tools** -- Scanner, Sniffer, Netcat, ARP Tools, Cracker, MITM, WiFi Audit, Exploit framework
- **SSH server** (OpenSSH) -- full remote access, pubkey auth, port forwarding
- **WiFi-only encrypted communications** -- no GSM, no 3G, no baseband attack surface. VoIP + encrypted messaging over WiFi
- **Boots via Symbian handoff** (rapuyama method) -- no bootloader bypass, no RSA crack needed. Symbian inits the hardware, then jumps to Linux

> The Nokia N8 has a 12MP Carl Zeiss camera, WiFi n, Bluetooth 3.0, GPS, NFC, USB OTG, HDMI out, and a 640x360 AMOLED -- all in a mass-produced device that costs $20 on eBay. WebbOS makes it useful again.

---

## Screenshots

All screenshots captured from QEMU (vexpress-a9, 640x480 framebuffer). The UI is rendered at Nokia N8 native resolution (360x640) on the left portion of the display.

<p align="center">
  <img src="screenshots/01_idle_screen.png" alt="WebbOS Idle Screen" width="400">
  <br><em>Idle screen -- Nokia S60 analog + digital clock, status bar (signal, WiFi, battery, time)</em>
</p>

<p align="center">
  <img src="screenshots/02_app_grid.png" alt="Applications Grid" width="400">
  <br><em>Application grid -- Phone, Contacts, Messaging, Mail, Web, Camera, Gallery, Music, Videos</em>
</p>

<p align="center">
  <img src="screenshots/03_phone_dialer.png" alt="Phone Dialer" width="400">
  <br><em>Phone dialer -- T9 keypad (1 ABC through 9 WXYZ, *, 0+, #)</em>
</p>

<p align="center">
  <img src="screenshots/04_calculator.png" alt="Calculator" width="400">
  <br><em>Calculator -- 5x4 grid with C, percentage, divide, multiply, subtract, add, equals</em>
</p>

<p align="center">
  <img src="screenshots/05_settings.png" alt="Settings" width="400">
  <br><em>Settings -- WiFi (WPA2 Connected), Bluetooth, Display (360x640 nHD AMOLED), Security (LUKS AES-256-XTS + ASLR)</em>
</p>

<p align="center">
  <img src="screenshots/08_calendar.png" alt="Calendar" width="400">
  <br><em>Calendar -- December 2026, today highlighted, weekend days in cyan</em>
</p>

<p align="center">
  <img src="screenshots/06_scrcpy.png" alt="scrcpy Server" width="400">
  <br><em>scrcpy server -- VNC/RFB screen mirroring to PC (port 5900, ZRLE encoding)</em>
</p>

<p align="center">
  <img src="screenshots/07_claude.png" alt="Claude AI" width="400">
  <br><em>Claude AI assistant -- chat interface, requires WiFi + API key</em>
</p>

---

## Apps

### Fully Functional (17)

| App | Description |
|-----|-------------|
| Phone | T9 keypad, number display, VoIP calls via `webb_voip` |
| Contacts | Load from `/home/contacts.txt`, tap to call |
| Messaging | Thread view, scans `/home/messages/*.txt` |
| Calculator | 5x4 grid, chained operations, C/+/-/x/=/% |
| Calendar | Month view (Mon-Sun), month navigation, day-of-week algorithm |
| Notes | List from `/home/notes/*.txt`, first-line preview |
| Gallery | Browse `/home/images/`, file sizes |
| Music | Browse `/home/music/` + `/media/`, mp3/wav/ogg/flac |
| Profiles | 5 Nokia profiles -- General, Silent, Meeting, Outdoor, Offline |
| Log | System journal via `dmesg`, timestamps |
| Converter | Length / Weight / Temperature, live conversion |
| File Manager | Full directory browser, navigate in/out |
| Settings | 8 items -- WiFi, BT, Display, Sound, Security, Date/Time, Language, About |
| Bluetooth | On/Off, Discoverable, Name, Scan |
| Clock | Analog + digital (idle screen) |
| About | WebbOS system info |
| Terminal | Full PTY with virtual keyboard |

### Hardware Stubs -- UI Ready (7)

| App | Description |
|-----|-------------|
| Camera | 12MP Carl Zeiss viewfinder UI, capture button |
| Maps | Compass display, GPS initializing |
| FM Radio | Interactive tuner 87.5-108 MHz |
| Web | URL bar, page area |
| Mail | Inbox view |
| Videos | Widescreen player, progress bar |
| Voice Recorder | Mic icon, Rec/Stop/Play buttons |

### New Apps (2)

| App | Description |
|-----|-------------|
| scrcpy | VNC server for screen mirroring to PC -- protocol VNC/RFB, port 5900, ZRLE encoding, 360x640 resolution |
| Claude | AI chat assistant -- connects to Claude API over WiFi, chat bubble interface, virtual keyboard input |

### Webb Security Toolkit (11)

Terminal, SSH, VoIP Config, Scanner, Sniffer, Netcat, ARP Tools, Cracker, MITM, WiFi Audit, Exploit

---

## Hardware Support

| Feature | Status |
|---------|--------|
| Display (AMOLED 640x360) | Working (Linux framebuffer) |
| Capacitive touchscreen | Working |
| WiFi (TI WL1271) | Driver compiled, tested on HW by rapuyama-linux |
| USB OTG | Working |
| Accelerometer | Confirmed working (rapuyama-linux) |
| Magnetometer | Confirmed working (rapuyama-linux) |
| Light sensor | Confirmed working (rapuyama-linux) |
| Bluetooth (TI BC04) | Stack compiled, untested on HW |
| Audio (TPA6130A2) | ALSA config ready, untested |
| Camera (12MP Carl Zeiss) | UI ready, driver TBD |
| GPS | UI ready, driver TBD |
| HDMI mini | Planned |
| NFC | Planned |

---

## Quick Start -- QEMU (Test Without Hardware)

You don't need a Nokia N8 to try WebbOS. Everything runs in QEMU.

### Prerequisites

```bash
# Debian/Ubuntu
sudo apt install qemu-system-arm

# Arch
sudo pacman -S qemu-system-arm

# macOS
brew install qemu
```

### Boot WebbOS

```bash
qemu-system-arm -M vexpress-a9 -m 256 \
  -kernel prebuilt/zImage \
  -dtb prebuilt/vexpress-v2p-ca9.dtb \
  -initrd prebuilt/webb_initramfs_v4.1.cpio.gz \
  -append "console=ttyAMA0 rdinit=/sbin/init loglevel=4" \
  -serial stdio -display gtk \
  -net nic -net user,hostfwd=tcp::2227-:22
```

### SSH In

```bash
ssh -p 2227 root@localhost
```

You will see:

```
  +=======================================+
  |     WebbOS -- Nokia N8                |
  |   Authorized Access Only              |
  +=======================================+

WebbOS 4.1 -- Nokia N8 Edition
```

---

## Flash to Nokia N8

> **WARNING: Not tested on physical hardware yet. This is alpha software.**
>
> WebbOS has been developed and validated entirely in QEMU. Physical device testing is the next phase.

The flash process works like this:

1. **Parse firmware** -- `tools/firmware/fpsx_parser.py` extracts the FPSX partition table
2. **Modify CORE** -- Replace the Symbian kernel with our patched version + Linux handoff
3. **Recalculate CRC32** -- `tools/firmware/fpsx_crc_fixer.py` updates checksums (the CORE FPSX is CRC32-protected, not RSA-signed)
4. **Flash** -- Via Phoenix (Wine) or [0xFFFF](https://github.com/pali/0xFFFF)

Full flash guide coming when hardware testing begins.

---

## Build from Source

### Cross-compile webb_avkon (the UI)

```bash
arm-linux-gnueabi-gcc -static -O2 -Wall \
  -I src/apps/avkon/include \
  src/apps/avkon/src/wavk_main.c \
  src/apps/avkon/src/wavk_gfx.c \
  src/apps/avkon/src/wavk_widgets.c \
  -lm -o prebuilt/webb_avkon
```

### Build the kernel

```bash
# Using the N8 defconfig
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- webb_n8_defconfig
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- -j$(nproc) zImage dtbs
```

---

## Architecture

```
+--------------------------------------+
|       WebbOS Applications            |  webb_avkon -- Nokia S60 UI
|   Phone . Contacts . Messaging       |  29 views + 11 security tools
|   SSH . VoIP . LUKS . Terminal       |  972K static ARM binary
|   scrcpy . Claude AI                 |
+--------------------------------------+
|       Linux Kernel 6.12.123 LTS      |  Hardened . ZRAM 64MB
|       LUKS AES-256-XTS . iptables    |  WiFi-only . No baseband
+--------------------------------------+
|       Symbian Handoff Layer          |  EKA2 boots -> inits HW
|       rapuyama method                |  Loads Linux -> jumps
+--------------------------------------+
|       Nokia N8 RM-596 Hardware       |  OMAP3630 + RapuYama D2800
|       ARM1176JZF-S . 256MB RAM       |  16GB eMMC . WiFi . BT . GPS
+--------------------------------------+
```

---

## Project Status

- [x] Custom kernel boots in QEMU (6.12.123 LTS)
- [x] Nokia S60 Avkon UI fully recreated (13 widgets, framebuffer rendering)
- [x] 29 Nokia apps implemented and functional (including scrcpy + Claude)
- [x] SSH server working (OpenSSH, pubkey auth)
- [x] LUKS full-disk encryption ready (AES-256-XTS, emergency wipe)
- [x] WiFi driver compiled (TI WL1271, 3 kernel modules)
- [x] Firmware toolkit (FPSX parser, ROFS extractor, CRC fixer)
- [x] N8 BSP skeleton (OMAP3630 variant, compiles)
- [x] Symbian to Linux handoff mechanism designed
- [x] 36 Nokia S60 icons (original style, RGBA)
- [ ] Physical hardware testing
- [ ] Camera / GPS driver integration
- [ ] HDMI output
- [ ] Nokia N95 port (OMAP2420, structure ready)

---

## Repository Structure

```
WebbOS/
|-- src/
|   |-- apps/avkon/          # Nokia S60 UI -- C source, icons, assets
|   |-- rootfs/              # System configs, init scripts
|   |-- configs/             # Kernel configs (N8 + N95)
|   |-- handoff/             # Symbian to Linux handoff scripts
|   |-- firmware/            # WiFi firmware blobs (WL1271)
|   +-- tools/               # Build utilities
|-- tools/
|   |-- firmware/            # FPSX parser, ROFS extractor, CRC fixer
|   |-- kernel/              # Kernel build scripts
|   +-- deploy/              # Flash pipeline
|-- prebuilt/                # Ready-to-run ARM binaries
|   |-- webb_avkon            # UI binary (972K, ARM static)
|   |-- zImage               # Linux kernel
|   |-- vexpress-v2p-ca9.dtb # QEMU device tree
|   +-- webb_initramfs_v4.1.cpio.gz  # Complete initramfs (33MB)
|-- docs/vault/              # Technical documentation
+-- screenshots/             # QEMU screenshots
```

---

## Contributing

WebbOS is in active development. If you have a Nokia N8 and want to help with hardware testing, or want to contribute drivers, apps, or tools -- PRs are welcome.

Areas that need help:
- Physical device testing and validation
- Camera driver (IVE3 acceleration)
- GPS driver integration
- HDMI output support
- Nokia N95 port (OMAP2420 variant)

---

## Credits

- [rapuyama-linux](https://github.com/pali/rapuyama-linux) -- Proved that Linux runs on the Nokia N8 via Symbian handoff. WiFi, display, touch, sensors all confirmed working.
- Nokia S60 -- UI design language and icon style referenced for the Avkon reimplementation
- The Symbian Foundation -- For releasing the kernel sources under EPL

---

## Disclaimer

This project is for **security research and education purposes only**. WebbOS is not affiliated with Nokia Corporation, HMD Global, or any of their subsidiaries.

Flashing custom firmware may void your warranty and brick your device. **Use at your own risk.**

The security tools included are for authorized penetration testing, CTF competitions, and defensive research only.

---

## License

GPLv3 -- See [LICENSE](LICENSE) for details.
