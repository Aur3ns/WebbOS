# B3 — Bidirectional Ethernet Traffic: VERIFIED

**Date:** 2026-12-19
**Status:** PASS

## Resultat

```
=== B3: Raw Ethernet traffic ===
B3 PDD Open r=0
B3 sending ARP request for 10.0.2.2
** (PDD) Start: enabling IRQ
** (PDD) Start: IRQ enabled
** (PDD) EthernetDevice::Send
B3 ARP write status=0
B3 RX 1500 bytes status=0
B3 ARP REPLY from 10.0.2.2 MAC=52:54:00:12:35:02
B3 PASS: bidirectional Ethernet traffic confirmed
WebbEth done
```

## Ce qui a ete fait

### Fix 1: QEMU NIC manquante
- `run_syborg_ethernet_test.sh`: ajoute `-net nic` a cote de `-net user`
- Avant: `Warning: vlan 0 with no nics` → le PDD n'avait pas de NIC cote QEMU
- Apres: QEMU cree une NIC virtio, le PDD communique avec elle

### Fix 2: NKern::Sleep bloque le DFC thread
- `ethernet_device.cpp:Start()`: retire `NKern::Sleep(K1000mSecDelay)` (1 seconde)
- Ce sleep pour auto-negociation n'a pas de sens dans QEMU (pas de PHY physique)
- Le DFC thread est single-threaded: le sleep bloquait toute la queue DFC
- Sans le sleep, `Start()` → `Interrupt::Enable` → `Send()` s'execute immediatement

### Test B3
- Envoie un ARP request broadcast pour 10.0.2.2 (QEMU user-mode gateway)
- SPA=10.0.2.15 (guest IP par defaut QEMU user mode)
- PDD ecrit la frame via virtio ring TX, QEMU traite, repond ARP reply
- PDD lit la reponse via virtio ring RX
- Gateway MAC confirmee: 52:54:00:12:35:02

## Fichiers modifies

- `Tools/kernel/run_syborg_ethernet_test.sh` — `-net nic -net user`
- `sf/adapt/Qemu/baseport/syborg/ethernet/pdd/ethernet_device.cpp` — retire NKern::Sleep + traces
- `sf/os/kernelhwsrv/userlibandfileserver/fileserver/etshell/ts_com.cpp` — test B3 ARP

## ROM

```
SHA256: 340b80c46d06e59e7f7c0ee4e39a93cc95b307fb036a533e747053d67972d6e2
```

## Prochaines etapes (B4+)

1. B4: construire pile IP minimale (ARP + IP + UDP/TCP) au-dessus du PDD
2. Envoyer un vrai paquet UDP vers l'hote (port 9999 par ex)
3. Ou: fixer ESock complet (CenRep + CommDB) pour utiliser la pile TCP/IP standard
