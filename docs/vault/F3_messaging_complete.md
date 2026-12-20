# F3.2 — WebbOS Encrypted Messaging — COMPLETE

**Date:** 2026-12-19
**Status:** ALL FILES CREATED

## Architecture

```
Signal Protocol implementation:
  X3DH (Extended Triple Diffie-Hellman) → initial key agreement
  Double Ratchet → per-message forward secrecy
  AES-256-GCM → message encryption (authenticated)
  X25519 → Curve25519 key exchange
  HKDF-SHA256 → key derivation
  SQLite → encrypted local storage
```

## Files Created

| File | Lines | Description |
|------|-------|-------------|
| `Linux/apps/messaging/webb_msg.h` | ~260 | Header: all types, structs, API declarations |
| `Linux/apps/messaging/webb_msg_crypto.c` | ~265 | X25519 keygen/DH, AES-256-GCM, HKDF, secure wipe |
| `Linux/apps/messaging/webb_msg.c` | ~500 | X3DH initiate/respond, Double Ratchet, transport, main loop |
| `Linux/apps/messaging/webb_msg_store.c` | ~350 | SQLite: contacts, messages (encrypted), ratchet state persistence |
| `Linux/apps/messaging/webb_msg_ui.c` | ~280 | Terminal UI: contacts, conversation, input, status bar |
| `Linux/apps/messaging/Makefile` | ~35 | Cross-compile with arm-linux-gnueabi-, links OpenSSL + SQLite |

## Crypto Design

### X3DH Key Agreement
```
Alice initiating to Bob:
  DH1 = X25519(IK_A, SPK_B)     — identity ↔ signed prekey
  DH2 = X25519(EK_A, IK_B)     — ephemeral ↔ identity
  DH3 = X25519(EK_A, SPK_B)     — ephemeral ↔ signed prekey
  DH4 = X25519(EK_A, OPK_B)     — ephemeral ↔ one-time prekey [optional]

  IKM = 0xFF(32) || DH1 || DH2 || DH3 [|| DH4]
  SK  = HKDF(salt=0, IKM, info="WebbX3DH")
```

### Double Ratchet
```
Root chain:  (new_root, chain_key) = HKDF(root_key, DH_output, "WebbRK")
Send chain:  CK(n+1) = HMAC-SHA256(CK(n), 0x02)
Message key: MK(n)   = HMAC-SHA256(CK(n), 0x01)
Encryption:  AES-256-GCM(MK, IV=random, AAD=header, plaintext)
```

### Wire Format
```
+--------+------+------------------+----+--------+
| header | IV   | ciphertext       | tag| (wire) |
| 42B    | 12B  | variable         | 16B|        |
+--------+------+------------------+----+--------+

Header: version(1) + type(1) + sender_dh_pub(32) + pn(4) + msg_num(4)
```

### Storage Encryption
```
Messages encrypted at rest: AES-256-GCM with key derived from passphrase
  DB key = HKDF(salt="WebbMsgStore", passphrase, info="WebbDBKey")
Ratchet state blobs also encrypted before SQLite storage
```

## Features

- **Forward secrecy**: every DH ratchet step produces new keys
- **Out-of-order delivery**: skipped message keys cached (up to 256)
- **Disappearing messages**: TTL field, auto-purge expired
- **Encrypted storage**: all message text + ratchet state encrypted at rest
- **TLS transport**: relay mode (TCP/TLS) or P2P direct
- **Terminal UI**: escape-code based, works on framebuffer + serial
- **Contact management**: add by hex pubkey, key fingerprint display
- **Message types**: text, file, ACK, key exchange

## Commands

```
/contacts          — list contacts
/add <name> <key>  — add contact (hex X25519 pubkey)
/chat <name>       — open conversation
/key               — show our identity key
/back              — return to contact list
/file <path>       — send encrypted file
/ttl <seconds>     — set disappearing timer
/quit              — exit
```

## Dependencies

- OpenSSL (libssl, libcrypto) — X25519, AES-256-GCM, HMAC
- SQLite3 (libsqlite3) — message storage
- Cross-compile: `arm-linux-gnueabi-gcc` with `-march=armv6 -mfloat-abi=soft`
