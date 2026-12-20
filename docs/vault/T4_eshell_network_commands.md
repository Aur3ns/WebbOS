# T4 — ESHELL Network Shell Commands (Advanced)

**Date:** 2026-12-19
**Status:** IMPLEMENTED

## Commands Added

| Command | Syntax | Description |
|---------|--------|-------------|
| PING | `PING <ip>` | ICMP echo via CWebbRawNet, ARP resolve + ping |
| DNS | `DNS <hostname>` | UDP DNS A-record query to 10.0.2.3 |
| TCP | `TCP <ip> <port> [data]` | TCP 3-way handshake, optional send/recv |
| UDP | `UDP <ip> <port> <data>` | UDP datagram send |
| ARP | `ARP [ip]` | ARP resolve target, or resolve gateway |
| IFCONFIG | `IFCONFIG [ip gw mask]` | Show/set network config |
| WEBBAUDIT | `WEBBAUDIT [reset]` | Kernel audit dump/reset |

## Implementation

All commands use `CWebbRawNet` (raw PDD stack, bypasses ESock/CommDB).

Helper functions:
- `ParseIPv4()` — parse dotted-quad string to TUint32
- `OpenNetStackL()` — create CWebbRawNet with QEMU defaults (10.0.2.15/10.0.2.2/10.0.2.3)

Each command: TRAP block, NewL, ArpResolve gateway, operation, CleanupStack pop.

## DNS Resolver

Full RFC 1035 implementation in `webb_rawnet.cpp`:
- `BuildDnsQuery()` — construct DNS header + QNAME + QTYPE=A
- `ParseDnsResponse()` — parse response, skip question, extract first A record
- `DnsResolve()` — send UDP to port 53, receive, parse

Hostname label encoding: "www.example.com" → "\3www\7example\3com\0"

Supports DNS pointer compression (0xC0 prefix) in response parsing.

## Files Modified

| File | Change |
|------|--------|
| `etshell/ts_std.h` | Added 7 static function declarations |
| `etshell/ts_com.cpp` | Added 7 command registrations + implementations |
| `etshell/webb_rawnet.h` | Added DnsResolve, SetDnsServer, iDnsServer, iDnsId |
| `etshell/webb_rawnet.cpp` | Added DNS resolver (~120 lines) |

## QEMU Test Expectations

| Command | Expected in QEMU |
|---------|------------------|
| PING 10.0.2.2 | PASS (gateway responds) |
| PING 10.0.2.3 | TIMEOUT (DNS doesn't respond to ICMP) |
| DNS google.com | PASS (QEMU DNS forwards) |
| TCP 10.0.2.2 80 | RST (no HTTP server) |
| UDP 10.0.2.2 1234 test | PASS (send succeeds) |
| ARP 10.0.2.2 | PASS (gateway MAC) |
| IFCONFIG | Shows defaults |
| WEBBAUDIT | Shows audit state |
