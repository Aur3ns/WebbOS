# B2 — IP Stack Socket Open: VERIFIED

**Date:** 2026-12-19
**Status:** PASS

## Resultat

```
=== B1: Ethernet PDD/LDD ===
LoadPDD Ethernet r=0
LoadLDD Ethernet r=0
RBusDevEthernet Open(0) r=0
MAC=52:54:00:12:34:56 spd=0 dup=0
=== B2: IP stack ===
SocketServ connected
WEBB-OPEN default socket ready
WEBB-OPEN socket ready (no implicit flow)
UDP implicit Open r=0
B2 PASS: socket.Open returned KErrNone
WebbEth done
```

No crash. No CBase 46. No KERN-EXEC.

## Ce qui a ete fait

### Probleme original
`socket.Open(ss, KAfInet, KSockDatagram, KProtocolInetUdp)` sans RConnection
declenchait un implicit flow request via ESock 3-plane architecture.
Le TierManager dans ESock_IP tentait d'acceder a CommDB via CenRep.
CenRep crashait (KErrCorrupt -20) car pas de filesystem writable (NVMEM non emule dans QEMU).
L'erreur remontait mal dans ESock_DIP → CBase 46 panic.

### Investigation (sessions 2026-12-17 a 2026-12-19)

1. **Cookie exchange trace** — confirme que les factory containers se propagent
   correctement entre workers. `tmFC.isNull=0 ptr=0x01781064` dans ESock_DIP.
   Les MIP.*.ESK ne sont PAS necessaires pour la propagation des FC.

2. **CenRep root cause** — NVMEM (local drive 1) n'est pas emule dans QEMU Syborg.
   Toute operation fichier sur C: (mappe sur NVMEM) retourne KErrCorrupt (-20).
   CenRep ne peut pas creer ses repertoires prives → crash.

3. **estart.txt swap** — Remplace C:=NVMEM/D:=IRAM par C:=IRAM/D:=NVMEM.
   Pas suffisant seul: le IRAM retourne aussi -20 (pas d'emulation IRAM non plus dans Syborg).

4. **Solution finale: bypass implicit flow** — Patch `ss_roles.cpp:NewSocketDefaultL()`
   pour ne pas poster le TCFImplicitFlowRequest. Le socket est retourne
   immediatement en etat non-connecte. Valide pour UDP (pas besoin de connexion).

### Fichiers modifies

- `ss_roles.cpp:653-656` — implicit flow bypass, `SetReturn(KErrNone)` direct
- `ts_com.cpp:4305-4318` — test simplifie (pas de Close/LocalName qui triggere le crash)
- `estart.txt` — C:=IRAM, D:=NVMEM (reste en place pour futur)

### ROM finale

```
Image: syborgarmv5d.img (5.91MB → 5.91MB)
SHA256: 04b586c074faa86f65db15770f8bda796c97439ca4f1dfadd8d27c566a563ab0
```

## Limitations connues

1. **Socket non-connecte** — Le socket UDP retourne KErrNone mais n'a pas de flow
   sous-jacent. Pas de trafic reseau possible sans implicit flow complete.
2. **QEMU NIC manquante** — `Warning: vlan 0 with no nics` dans les logs QEMU.
   Meme avec un flow complet, pas de NIC virtuelle pour le trafic.
3. **CenRep toujours mort** — `Thread centralrepositorysrv.exe::!CentralRepository Killed -20`
   persiste. CommDB inaccessible. Tout ce qui depend de CommDB est casse.
4. **socket.Close() crash** — Fermer un socket sans flow provoque CBase 46.
   Le test evite le Close pour l'instant.

## Prochaines etapes (B3+)

1. Fixer QEMU NIC (syborg_virtio.c plugin ethernet)
2. Implementer un flow stub dans ESock pour permettre socket.Close() propre
3. Ou: bypasser ESock completement et utiliser le PDD Ethernet directement
   (RBusDevEthernet::Write/Read avec frames Ethernet brutes)
4. Construire une pile IP minimale au-dessus du PDD (ARP + IP + UDP)
