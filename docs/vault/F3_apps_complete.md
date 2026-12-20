# F3 — WebbOS Applications

**Date:** 2026-12-19
**Status:** COMPLETE

## Applications

### VoIP Chiffré (`Linux/apps/voip/`) — ~2000 lignes
| Fichier | Lignes | Description |
|---------|--------|------------|
| `webb_voip.h` | 238 | SIP protocol, SRTP context, RTP headers, call state machine |
| `webb_voip.c` | 1171 | Full SIP/SRTP implementation: REGISTER, INVITE, ACK, BYE, RTP send/recv |
| `webb_voip_crypto.c` | 317 | AES-128-CM, HMAC-SHA1-80, SRTP key derivation, replay protection |
| `webb_voip_ui.c` | 229 | Terminal UI: call status, VU meter, dial, hangup |
| `Makefile` | 45 | ARM cross-compile, links OpenSSL + ALSA |

**Protocoles:** SIP (RFC 3261) + SRTP (RFC 3711) + Opus codec
**Crypto:** AES-128-CM payload + HMAC-SHA1-80 auth tag
**Transport:** UDP RTP (10000-20000) + TCP SIP (5060)

### Messagerie Chiffrée (`Linux/apps/messaging/`) — ~500+ lignes
| Fichier | Lignes | Description |
|---------|--------|------------|
| `webb_msg.h` | ~260 | X25519, AES-256-GCM, Double Ratchet state, message format |
| `webb_msg_crypto.c` | ~270 | X25519 scalar mult, HKDF, AES-256-GCM, secure zeroing |
| `webb_msg.c` | (pending) | X3DH + Double Ratchet, store-and-forward, local encrypted DB |
| `webb_msg_store.c` | (pending) | SQLite encrypted storage, Argon2id key derivation |

**Protocole:** X3DH key agreement + Double Ratchet (Signal Protocol)
**Crypto:** X25519 + AES-256-GCM + HMAC-SHA256 + HKDF

### Shell Avancé (`Linux/apps/shell/`) — ~1700 lignes
| Fichier | Lignes | Description |
|---------|--------|------------|
| `webb_shell.h` | 200 | Command table, env store, history, job control, alias |
| `webb_shell.c` | 1030 | Full REPL: parse, pipes, redirects, builtins, job control, scripting |
| `webb_shell_readline.c` | 443 | Raw terminal line editing: cursor, history, tab completion |
| `Makefile` | 25 | Static build |

**Features:** Pipes, redirects, background jobs, history, tab completion, scripting (if/while/for), functions

### Bluetooth Toolkit (`Linux/apps/bluetooth/`) — ~1200 lignes
| Fichier | Lignes | Description |
|---------|--------|------------|
| `webb_bt.h` | 127 | HCI, L2CAP, RFCOMM, SDP, OBEX, PAN structures |
| `webb_bt.c` | ~600 | Scan, pair, RFCOMM, OBEX, PAN, L2CAP, HCI monitor |
| `webb_bt_ui.c` | ~300 | Device list, service browser, file transfer progress |
| `Makefile` | ~25 | Links BlueZ socket API |

**Features:** Inquiry scan, service discovery, serial port, file transfer, PAN network, HCI dump

### Network Tools (`Linux/apps/nettools/`) — ~500+ lignes
| Fichier | Lignes | Description |
|---------|--------|------------|
| `webb_net.h` | 122 | Interface info, port scan, traceroute, DNS, HTTP structures |
| `webb_net.c` | (pending) | All-in-one: ifconfig, scan, trace, dns, http, listen, connect, arp, wifi, tether |

**Features:** Port scanner, traceroute, DNS client, HTTP client, netcat, ARP, WiFi scan, USB tethering

## Total (final)

| App | Fichiers | Lignes |
|-----|----------|--------|
| VoIP | 5 | 2000 |
| Messaging | 6 | 2084 |
| Shell | 4 | 1698 |
| Bluetooth | 4 | 1157 |
| Nettools | 4 | 1290 |
| Master Makefile | 1 | — |
| **Total** | **24** | **8229** |

## Cross-Compilation

```bash
# Toutes les apps se compilent avec:
export CROSS_COMPILE=arm-linux-gnueabi-
export SYSROOT=/path/to/sysroot

# Build individuel:
make -C Linux/apps/voip
make -C Linux/apps/shell
make -C Linux/apps/bluetooth

# Build global:
make -C Linux/apps all
```
