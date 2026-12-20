# I1 — NetHunter Security Tools for WebbOS

**Date:** 2026-12-20
**Status:** ALL PASS — 8 NetHunter + 6 SysTools, all ARM EABI5 static, QEMU validated

## NetHunter Tools (8 tools, Kali/NetHunter-equivalent)

| Tool | Size | Description | Key Features |
|------|------|-------------|--------------|
| `webb_scan` | 624K | Network scanner (nmap-lite) | TCP connect/SYN scan, port ranges, timing profiles T0-T5, service detection |
| `webb_sniff` | 700K | Packet sniffer (tcpdump-lite) | Raw socket capture, BPF-style filters, pcap output, hex dump |
| `webb_nc` | 790K | Netcat (ncat-lite) | TCP/UDP client/server, exec shells, port scan, hex dump |
| `webb_arp` | 700K | ARP scanner/spoofer | Host discovery, ARP spoof for MITM, monitor mode |
| `webb_crack` | 622K | Password auditor | MD5/SHA1/SHA256/SHA512 hash crack, dictionary + brute-force, SSH brute |
| `webb_mitm` | 934K | MITM toolkit | DNS spoofing, HTTP proxy w/ logging, ARP-based MITM, SSL strip concept |
| `webb_wifi` | 769K | WiFi scanner/monitor | nl80211/ioctl scan, monitor mode, deauth, channel hop, probe logging |
| `webb_exploit` | 862K | Exploit framework (msf-lite) | Multi-handler, payload gen (bash/python/perl/nc/php/ruby), meterpreter-lite, sessions |

## System Tools (6 tools)

| Tool | Size | Description | Key Features |
|------|------|-------------|--------------|
| `webb_fw` | 769K | Firewall manager | iptables profiles (lockdown/standard/open), port knocking, conntrack, save/load |
| `webb_crypto` | 695K | Crypto toolkit | AES-256-CBC, SHA-256/512, MD5, HMAC, X25519 DH, base64, secure wipe — all from-scratch C |
| `webb_dns` | 694K | DNS toolkit (dig-style) | A/AAAA/MX/NS/TXT/SOA/PTR/SRV, reverse lookup, AXFR zone transfer, subdomain brute |
| `webb_http` | 855K | HTTP client/scanner | GET/POST/HEAD/PUT/DELETE, follow redirects, dir brute, security header analysis |
| `webb_tunnel` | 860K | Tunnel/proxy | SOCKS5 proxy, HTTP CONNECT, TCP/UDP port forward, local/remote/dynamic |
| `webb_sys` | 696K | System info/audit | Hardware info, process list, security audit (ASLR/SUID/ports/shadow), disk usage |

## Data Files

| File | Size | Purpose |
|------|------|---------|
| `/usr/share/webb/wordlists/common.txt` | 126 passwords | Dictionary attack wordlist |
| `/usr/share/webb/wordlists/subdomains.txt` | 71 subdomains | DNS subdomain brute-force |
| `/usr/share/webb/wordlists/dirs.txt` | 86 directories | HTTP directory brute-force |
| `/usr/share/webb/services.txt` | 107 services | Port → service name mapping |
| `/usr/share/webb/oui.txt` | 119 vendors | MAC → vendor OUI database |
| `/usr/share/webb/CHEATSHEET.txt` | 82 lines | Quick-reference for all tools |
| `/usr/share/webb/payloads/reverse_sh.sh` | Payload | Bash reverse shell template |
| `/usr/share/webb/scripts/recon.sh` | Script | Automated recon pipeline |

## Shell Environment

`.bashrc` provides:
- 18 tool aliases (scan, sniff, nc, arp, crack, mitm, wifi, exploit, fw, crypto, dns, http, tunnel, sys, voip, msg, bt, net)
- System aliases (ll, la, ports, myip, listening)
- Security aliases (wipe, lockdown, fwstatus)
- Functions: `recon()` (auto-scan), `cheat()` (show cheatsheet), `status()` (system status)
- Custom prompt: `webb-n8:/path#` in red/blue

## Compilation

All tools: `arm-linux-gnueabi-gcc -Wall -O2 -static -lm`
- Pure C, no external dependencies
- All crypto implemented from scratch (no OpenSSL)
- Static linking = no shared library requirements

## QEMU Validation Results

```
Kernel:   6.12.123 ARM
RAM:      10MB / 243MB used (96% free)
Binaries: 122 total (21 Webb tools)
SSH:      OpenSSH pubkey auth OK
Scan:     127.0.0.1:22 open (0.0s)
DNS:      google.com → 172.217.22.110 (50ms)
ASLR:     Level 2 (full randomization)
ZRAM:     64MB swap active
```

## Security Hardening Applied

- Kernel: ASLR=2, kptr_restrict=1, dmesg_restrict, no IP forwarding, SYN cookies, no ICMP redirects, no core dumps
- Firewall: iptables DROP default (SSH/SIP/SRTP/DNS/DHCP/ICMP whitelisted)
- Fail2ban: 5 failed SSH attempts → 600s ban
- SSH: pubkey auth, root login permitted, Ed25519 host keys
- ZRAM: 64MB compressed swap
- Power: USB autosuspend, runtime PM, TCP keepalive tuning

## Files Modified/Created

### New source files:
- `Linux/apps/nethunter/src/webb_scan.c` (14K)
- `Linux/apps/nethunter/src/webb_sniff.c` (15K)
- `Linux/apps/nethunter/src/webb_nc.c` (13K)
- `Linux/apps/nethunter/src/webb_arp.c` (16K)
- `Linux/apps/nethunter/src/webb_crack.c` (24K)
- `Linux/apps/nethunter/src/webb_mitm.c` (16K)
- `Linux/apps/nethunter/src/webb_wifi.c` (30K)
- `Linux/apps/nethunter/src/webb_exploit.c` (18K)
- `Linux/apps/systools/src/webb_fw.c` (16K)
- `Linux/apps/systools/src/webb_crypto.c` (29K)
- `Linux/apps/systools/src/webb_dns.c` (20K)
- `Linux/apps/systools/src/webb_http.c` (18K)
- `Linux/apps/systools/src/webb_sys.c` (19K)
- `Linux/apps/systools/src/webb_tunnel.c` (15K)

### New scripts:
- `Tools/firmware/build_webb_initramfs.sh` — Initramfs builder
- Initramfs rcS v2.4 — Full boot with hardening, firewall, fail2ban
- `/root/.bashrc` — WebbOS shell environment
- `/etc/profile` — Login shell config
- `/etc/ssh/banner` — SSH login banner

### Firmware output:
- `Build-Artifacts/n8-firmware/webb_initramfs_v2.4_full.cpio.gz` — 31MB, 115 files, 21 Webb tools
