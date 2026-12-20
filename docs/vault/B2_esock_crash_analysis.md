# B2 — ESock Crash Analysis (en cours)

**Date:** 2026-12-17
**Status:** EN COURS — deux crashes identifies, root causes en investigation

## B1 RESOLU — PDD Ethernet fonctionne

```
RBusDevEthernet Open(0) r=0
MAC=52:54:00:12:34:56 spd=0 dup=0
```

Fix: ajout capability CommDD+NetworkServices a eshell.exe dans f32.iby

## Crash 1: ESock_DIP CBase 46 (socket UDP implicit)

**Symptome:** `Thread c32exe.exe::ESock_DIP Panic E32USER-CBase 46`
**Quand:** Apres `socket.Open(ss, KAfInet, KSockDatagram, KProtocolInetUdp)` sans RConnection
**Derniere trace OK:** `WEBB-OPEN implicit flow posted`

**Cause probable:** `GetPlaneFC(ETierMgrPlane)` retourne un TNodeId null/invalide dans ESock_DIP.
Le code poste un TCFImplicitFlowRequest vers le TierManager plane factory container,
mais ESock_DIP (PlayerRole=0x0001, data only) ne connait pas les factory containers de ESock_IP.

**Code:** `ss_roles.cpp:653-655` — OpenPostMessageClose avec recipient potentiellement null.

**Piste:** Les fichiers MIP.*.ESK manquent completement. ESock_IP (EskMask=MIP.*.ESK)
n'a AUCUN ESK charge → factory containers vides → broker inter-worker ne propage rien.

## Crash 2: ESock_IP KERN-EXEC 3 (RConnection::Start)

**Symptome:** `Exc 1 FAR=ffffffec R2=10285f46 R3=ffffffec` → data abort a -20 (KErrCorrupt)
**Quand:** Pendant conn.Start(prefs) avec TCommDbConnPref IAP=16
**Cause probable:** Meme probleme MIP.*.ESK — ESock_IP n'a pas de factories enregistrees.
La creation du TierManager echoue, l'erreur (-20) est utilisee comme pointeur.

## Fichiers modifies cette session

- `sf/os/kernelhwsrv/userlibandfileserver/fileserver/etshell/ts_com.cpp` — WEBBETH reecrit (PDD direct + implicit socket)
- `sf/os/kernelhwsrv/userlibandfileserver/fileserver/etshell/eshell.mmp` — +CommDD+NetworkServices
- `sf/os/kernelhwsrv/userlibandfileserver/fileserver/rom/f32.iby` — +CommDD+NetworkServices
- `epoc32/rom/f32/f32.iby` — +CommDD+NetworkServices (copie)
- `epoc32/rom/syborg/webb_network_min.iby` — +agentpr.dll, +netcfgext.rsc

## Prochaine etape

1. Creer les fichiers MIP.*.ESK pour ESock_IP (TierManager/MCPR/CPR/SCPR factories)
2. OU bypasser ESock 3-plane: ouvrir socket en mode raw sans implicit connection
3. Fixer le QEMU NIC (syborg_virtio.c) pour avoir du trafic reseau reel
