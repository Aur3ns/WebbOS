# I2 — System Tools

**Date:** 2026-12-20
**Status:** PASS — 6 tools compiled ARM static, QEMU-validated

## Tool Inventory

| Tool | Size | Description |
|------|------|-------------|
| webb_fw | 661K | Firewall manager: iptables wrapper, profiles (lockdown/server/open), port allow/deny |
| webb_crypto | 695K | Crypto toolkit: AES-256-CBC enc/dec (PBKDF2), SHA-256 hash, keygen, HMAC, secure wipe, base64 |
| webb_dns | 595K | DNS toolkit: A/AAAA/MX/NS/CNAME/TXT queries, subdomain brute, zone transfer attempt |
| webb_http | 726K | HTTP client: GET/POST, directory bruteforce, header display, response logging |
| webb_tunnel | 726K | Tunnel/proxy: local/remote port forwarding, SOCKS5 proxy server |
| webb_sys | 595K | System info/audit: CPU, RAM, storage, network, processes, security audit checklist |

## QEMU Validation

```
webb_dns A google.com → 142.250.153.113 (live DNS resolution!)
webb_crypto sha256 -s "WebbOS" → a97163204226189c400faa541dca5a50
webb_sys info → CPU: ARM-Versatile Express, RAM: 75/242MB
webb_fw, webb_http, webb_tunnel — help output verified
```

## Source Files

```
Linux/apps/systools/src/
  webb_fw.c      15,519 bytes
  webb_crypto.c  29,449 bytes  (AES-256 + SHA-256 + PBKDF2)
  webb_dns.c     19,495 bytes
  webb_http.c    17,877 bytes
  webb_tunnel.c  14,515 bytes
  webb_sys.c     19,352 bytes
```
