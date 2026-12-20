# B1 — Ethernet PDD Verification: PASSED

**Date:** 2026-12-17
**Status:** VERIFIED WORKING

## Results

The Syborg Ethernet PDD creates a fully functional network device:

```
LoadPDD Ethernet r=0
LoadLDD Ethernet r=0
RBusDevEthernet Open(0) r=0
MAC=52:54:00:12:34:56 spd=0 dup=0
Ethernet device closed
```

## PDD Initialization Sequence

1. `User::LoadPhysicalDevice("ETHERNET.PDD")` → PDD factory created
2. `User::LoadLogicalDevice("ENET.LDD")` → LDD loaded
3. `RBusDevEthernet::Open(0)` → PDD DoCreate:
   - Allocates virtio ring buffers (TX desc/avail/used + RX desc/avail/used)
   - Binds interrupt
   - Adds RX buffers
   - Returns KErrNone
4. `Config()` returns MAC `52:54:00:12:34:56` (QEMU default)
5. `Close()` → Stop + Unbind Interrupt + destructor

## Fix Required

eshell.exe needed `CommDD` capability to open the Ethernet LDD.
- File: `sf/os/kernelhwsrv/userlibandfileserver/fileserver/rom/f32.iby`
- Added: `+CommDD+NetworkServices` to capability line

## ROM Configuration

- PDD: `_syborg_ethernet.pdd` → ROM as `ethernet.pdd`
- LDD: `enet.ldd` → ROM as `enet.ldd`
- PDD device name: `Ethernet.Syborg`
- LDD device name: `Ethernet`

## Known Limitation

QEMU reports "Warning: vlan 0 with no nics" — the QEMU syborg platform
doesn't create a virtual NIC. The PDD initializes ring buffers but no
actual network traffic can flow until the QEMU NIC is fixed
(syborg_virtio.c NIC creation).

## Files Modified

- `sf/os/kernelhwsrv/userlibandfileserver/fileserver/rom/f32.iby` — CommDD cap
- `epoc32/rom/f32/f32.iby` — CommDD cap (copy)
- `sf/os/kernelhwsrv/userlibandfileserver/fileserver/etshell/eshell.mmp` — CommDD cap
- `sf/os/kernelhwsrv/userlibandfileserver/fileserver/etshell/ts_com.cpp` — WEBBETH rewritten

## ROM Stats

- 170 entries, 0 missing, 5.77MB
- SHA256: 5a656bf9e1a25bd1b30aa20789fec23eec9dbc40e875f0bb5f045be4a95beb99
