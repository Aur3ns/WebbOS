# T3 — Kernel Audit Framework (Advanced)

**Date:** 2026-12-19
**Status:** IMPLEMENTED

## Architecture

```
┌────────────────────────────────────────┐
│          WebbAudit (kernel)            │
│  ┌─────────────────────────────────┐   │
│  │ TWebbAuditState                 │   │
│  │  32 slots TWebbProcessAudit     │   │
│  │  global totals (atomic)         │   │
│  │  boot tick, enabled flag        │   │
│  └─────────────────────────────────┘   │
│                                        │
│  RecordIpcSend(pid)  ← sipc.cpp hook   │
│  RecordIpcRecv(pid)  ← (ready)         │
│  RecordExec(pid)     ← (ready)         │
│  RecordMemAlloc()    ← (ready)         │
│  RecordMemFree()     ← (ready)         │
│  Dump()              ← WEBBAUDIT cmd   │
│  Reset()             ← WEBBAUDIT reset │
└────────────────────────────────────────┘
```

## Per-Process Counters

| Counter | Type | Update |
|---------|------|--------|
| iIpcSendCount | atomic add | Every DSession::Send() |
| iIpcRecvCount | atomic add | Every DSession message deliver |
| iExecCount | atomic add | Every ExecHandler call |
| iMemAllocBytes | atomic add | Every chunk alloc |
| iMemAllocHigh | high-water | Tracked per alloc |
| iMemFreeBytes | atomic add | Every chunk free |

## Budget Alerting

Default IPC budget: 10000 per process. When exceeded:
- `EWebbAuditOverBudget` flag set
- `EWebbAuditAlerted` flag set (one-shot alert)
- `Kern::Printf("WEBB-AUDIT: pid=%d IPC OVER BUDGET count=%d limit=%d")`

## Files

| File | Role |
|------|------|
| `kernel/eka/include/kernel/webb_trace.h` | Header: structs, class, inline hot-path methods |
| `kernel/eka/kernel/webb_audit.cpp` | Implementation: Init, FindOrCreate, Dump, Reset |
| `kernel/eka/kernel/sipc.cpp` | Hook: RecordIpcSend in DSession::Send |
| `kernel/eka/kernel/sinit.cpp` | Init: WebbAudit::Init() at boot |

## Shell Command

```
WEBBAUDIT         → dump all process audit counters
WEBBAUDIT reset   → reset all counters
```

Output goes to debug serial (Kern::Printf).
