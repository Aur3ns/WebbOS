# I1 — System Tools Suite (6 ARM binaries)

**Date:** 2026-12-20
**Status:** COMPLETE — All 6 binaries compile + qemu-arm PASS

## Tools Built

| Binary | Size | Description |
|--------|------|-------------|
| webb_sys | 695,532 | System info, process monitor, security audit (ASLR/SUID/ports/entropy/shadow) |
| webb_dns | 693,752 | DNS toolkit (dig/nslookup/reverse/AXFR zone transfer/subdomain brute force) |
| webb_tunnel | 860,120 | TCP/UDP tunnel, local/reverse port forward, SOCKS5 proxy, HTTP CONNECT proxy |
| webb_http | 854,640 | HTTP client, security header analysis, directory scanner, banner grabber |
| webb_fw | 769,164 | iptables wrapper with profiles (lockdown/stealth/server/pentest), port knocking |
| webb_crypto | 695,472 | SHA-256, AES-256-CBC, X25519 DH, HMAC-SHA256, PBKDF2, all from scratch in C |

**Total:** ~4.6 MB (6 static ARM ELF binaries)

## Build

```
cd Linux/apps/systools
make CC=arm-linux-gnueabi-gcc
```

All: `arm-linux-gnueabi-gcc -Wall -O2 -static`, EABI5 static linked.

## Validation

- `qemu-arm ./webb_crypto sha256 -s "hello"` → `2cf24dba...` (correct)
- `qemu-arm ./webb_crypto keygen` → valid X25519 keypair
- `qemu-arm ./webb_crypto hmac key message` → `6e9ef29b...` (correct)
- All 6 binaries `help` output verified in qemu-arm

## Technical Notes

### webb_crypto
- SHA-256: full NIST implementation with correct K constants
- AES-256: full S-box, InvS-box, MixColumns, 14-round encryption/decryption
- X25519: Curve25519 scalar multiplication on 51-bit limb field elements
  - 32-bit ARM compat: no __uint128_t, uses split 32-bit schoolbook multiply
- File encryption: "WEBB" header + 16B salt + 16B IV + AES-256-CBC ciphertext
- Key derivation: PBKDF2-SHA256 with 10,000 iterations
- PKCS7 padding

### webb_dns
- Raw UDP/TCP DNS packet construction and parsing
- Handles compression pointers, all major record types
- Zone transfer (AXFR) over TCP
- Built-in 48-word subdomain wordlist for brute force

### webb_tunnel
- fork()-based concurrent connection handling
- SOCKS5: version negotiation, CONNECT command, IPv4/IPv6/domain
- HTTP CONNECT: standard proxy protocol
- UDP relay: bidirectional client↔remote forwarding

### webb_http
- Raw HTTP/1.1 client (no TLS — static build limitation)
- Security header audit: checks 8 security headers, cookie flags
- Directory scanner: built-in 50-path wordlist or custom file
- Banner grabber: multi-port probe

### webb_fw
- iptables wrapper with rule persistence in /etc/webb_fw/rules.conf
- 4 security profiles: lockdown (SSH+DNS only), stealth (no ICMP), server (rate-limited SSH), pentest (full NAT)
- Port knocking: multi-stage knock sequence → open port

### webb_sys
- Reads /proc and /sys for CPU, memory, storage, network, USB, thermal
- Process listing from /proc/[pid]/stat
- Listening ports from /proc/net/tcp and /proc/net/udp
- Security audit: ASLR, dmesg_restrict, kptr_restrict, SUID binaries, world-writable dirs, shadow analysis

## Location

```
Linux/apps/systools/
├── Makefile
├── src/
│   ├── webb_sys.c
│   ├── webb_dns.c
│   ├── webb_tunnel.c
│   ├── webb_http.c
│   ├── webb_fw.c
│   └── webb_crypto.c
├── webb_sys
├── webb_dns
├── webb_tunnel
├── webb_http
├── webb_fw
└── webb_crypto
```
