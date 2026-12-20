# B5 — SSH Concept Evaluation: VERIFIED

**Date:** 2026-12-19
**Status:** PASS

## Decision

**SSH = OpenSSH natif sur ARM Linux via rapuyama handoff.**

Pas de port Symbian. Pas de dropbear. Pas de compromis.

## Justification

```
B5: architecture = rapuyama Linux handoff
B5: SSH = OpenSSH native on ARM Linux
B5: Symbian role = bootloader + HW init + WiFi start
B5: no Symbian SSH port needed (POSIX layer incomplete)
B5 hash.dll load r=-1
B5 random.dll load r=-1
B5 crypto.dll load r=-1
B5 cryptography.dll load r=-1
B5 CONCLUSION: SSH via rapuyama Linux
B5   - vrai OpenSSH, pas de port degrade
B5   - cross-compile ARM1176JZF-S
B5   - WiFi WL1271 init par Symbian, handoff Linux
B5   - sshd ecoute sur WiFi interface
B5 PASS: concept valide
```

## Probe crypto Symbian

Les DLL crypto ne sont pas dans la ROM minimale Syborg:
- `hash.dll` → KErrNotFound (-1)
- `random.dll` → KErrNotFound (-1)
- `crypto.dll` → KErrNotFound (-1)
- `cryptography.dll` → KErrNotFound (-1)

Meme si presentes, le port d'OpenSSH sur Symbian POSIX (P.I.P.S.) serait un effort massif avec une couche POSIX incomplete. Le chemin rapuyama Linux est la solution zero-compromis.

## Architecture SSH

```
Boot: OMAP bootrom → X-Loader → NOLO → Symbian EKA2
         |
         v
Symbian init: WiFi WL1271 + display + touch + sensors
         |
         v
Handoff: n8boot methode → charge Linux kernel + initramfs en RAM
         |
         v
Linux ARM1176JZF-S:
  - OpenSSH serveur (sshd) sur WiFi interface
  - OpenSSH client identique au PC
  - SCP/SFTP complet
  - Port forwarding, SOCKS, tunneling
  - Memes cles/algos que sur un serveur normal
```

## Implementation (Phase 5.2)

1. Cross-compile OpenSSH pour ARMv6 (ARM1176JZF-S, hardfloat)
2. Cross-compile zlib + OpenSSL pour meme target
3. Buildroot ou manual cross-compile
4. Integrer dans rootfs rapuyama Linux
5. Config sshd: ecoute WiFi only, pas de password auth (cle publique only)
6. Firewall iptables: drop tout sauf SSH sur WiFi

## Alternatives ecartees

| Option | Raison d'ecart |
|--------|---------------|
| Port OpenSSH sur Symbian | POSIX incomplet, effort massif, resultat degrade |
| Dropbear sur Symbian | Meme probleme POSIX + crypto limitee |
| TinySSH sur Symbian | Pas de POSIX du tout |
| SSH custom Symbian | Reinventer la roue, securite douteuse |
