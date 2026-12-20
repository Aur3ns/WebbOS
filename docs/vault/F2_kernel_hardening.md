# F2 — Kernel Hardening EKA2

**Date:** 2026-12-19
**Status:** COMPLETE

## Architecture

```
┌───────────────────────────────────────┐
│          webb_harden_cmds.cpp          │  ESHELL commands
│  WEBBHARDEN / WEBBCAPS / WEBBMON      │  (user interface)
├───────────────────────────────────────┤
│          webb_hardening.cpp            │  Policy engine
│  IPC rate limit, mem quota, cap deny  │  (kernel extension)
├───────────────────────────────────────┤
│          webb_audit.cpp                │  Audit counters
│  Per-process IPC/exec/mem tracking    │  (always compiled in)
├───────────────────────────────────────┤
│          webb_trace.h                  │  Compile-time gates
│  WEBB_KTRACE_BOOT/IPC/EXEC/MEMORY     │  (zero-cost when off)
└───────────────────────────────────────┘
```

## Fichiers

### Existants (Phase 1 — déjà implémentés)
| Fichier | Description |
|---------|------------|
| `kernel/eka/include/kernel/webb_trace.h` | 178 lignes: TWebbAuditState, inline RecordIpc/Exec/Mem, compile gates |
| `kernel/eka/kernel/webb_audit.cpp` | 100 lignes: Init, FindOrCreate, Dump, DumpProcess, Reset |
| `kernel/eka/kernel/sinit.cpp` | WebbAudit::Init() + 15 WEBB_KTRACE_BOOT traces |
| `kernel/eka/kernel/sexec.cpp` | RecordExec + debugmask WEBB_KTRACE_EXEC |
| `kernel/eka/kernel/sipc.cpp` | RecordIpcSend |
| `kernel/eka/memmodel/.../mchunk.cpp` | RecordMemAlloc / RecordMemFree |

### Nouveaux (Phase 2 — hardening avancé)
| Fichier | Description |
|---------|------------|
| `sf/os/webb/hardening/webb_hardening.h` | Policy engine header: rate limits, capability deny, TCB whitelist, enforce actions |
| `sf/os/webb/hardening/webb_hardening.cpp` | Full implementation: CheckIpcRate, ThrottleProcess, CheckMemQuota, CheckCapability, CheckDebugMaskWrite, CheckSessionCount |
| `sf/os/webb/hardening/webb_harden_cmds.cpp` | ESHELL commands: WEBBHARDEN, WEBBCAPS, WEBBMON |
| `sf/os/webb/hardening/webb_hardening.mmp` | Build config (kext) |

## Fonctionnalités

### IPC Rate Limiting
- 1000 msg/s par processus (par défaut)
- 500 msg/s seuil d'alerte
- Actions: log → throttle (priority reduction) → kill
- Window sliding 1 seconde

### Memory Quotas
- 16MB par processus
- 80MB système total (sur 93MB utilisables)
- 70MB seuil d'alerte système
- Enforcement via CheckMemQuota()

### Capability Lockdown
- TCB whitelist: 9 processus autorisés (ekern, efile, estart, c32exe, esocksvr, fbserv, wserv, usbsvr, webb_wdt_disable)
- Capabilities auditées: AllFiles, WriteDeviceData, NetworkServices, NetworkControl, CommDD
- Capabilities refusées en production: TCB (hors whitelist), DRM

### Debug Mask Lockdown
- Mode bring-up: déverrouillé (tout le monde peut écrire)
- Mode production: seuls TCB peuvent modifier les debug masks
- Raw kernel trace toujours interdit en production

### Modes d'opération
| Mode | Comportement |
|------|-------------|
| **AUDIT** (défaut) | Log seulement, ne bloque rien |
| **ENFORCE** | Throttle/kill les processus hors budget |

## Commandes ESHELL

```
WEBBHARDEN              — système status
WEBBHARDEN policies     — toutes les policies processus
WEBBHARDEN audit        — compteurs d'audit
WEBBHARDEN enforce on   — mode enforcement
WEBBHARDEN debug lock   — verrouiller debug masks
WEBBHARDEN ipc <pid> <limit>  — set IPC rate limit
WEBBHARDEN mem <pid> <quotaKB> — set memory quota
WEBBHARDEN kill <pid>   — kill-on-flood pour processus

WEBBCAPS list           — tous les processus + capabilities
WEBBCAPS tcb            — TCB whitelist

WEBBMON                 — RAM/ROM/uptime
WEBBMON top             — top IPC consumers
WEBBMON watch 5         — monitoring continu
```
