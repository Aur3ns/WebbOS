# E3 — ROFS1 Strip + Inject Validation

**Date:** 2026-12-19
**Status:** PASS

## Objectif

Stripper le bloatware S60 du ROFS1, injecter les configs Webb, produire un CORE FPSX E3 flashable.

## Pipeline

```
Stock ROFS1 (2888 files, 131.9 MB)
    │
    ▼ webb_rofs1_strip.py → strip list (248 files, 27.9 MB)
    │
    ▼ rofs_repacker.py strip
    │
Stripped ROFS1 (2640 files, 48.1 MB) — VERIFY PASS
    │
    ▼ rofs_repacker.py inject (4 Webb configs)
    │
Webb ROFS1 (2644 files, 48.1 MB) — VERIFY PASS
    │
    ▼ inject_rofs1_to_fpsx.py
    │
E3 CORE FPSX (164,275,602 bytes) — CRC32 updated
```

## Bloatware strippé (248 fichiers, 27.9 MB)

| Catégorie | Fichiers | Taille | Top fichier |
|-----------|----------|--------|-------------|
| Browser | 24 | 12.3 MB | BrowserEngine.dll (5.5 MB) |
| Qt | 56 | 9.6 MB | QtGui.dll (2.7 MB) |
| Java ME | 89 | 3.8 MB | jclcdc11_23.dll (754 KB) |
| Flash | 20 | 2.0 MB | flash.dll (1.5 MB) |
| Camera apps | 15 | - | cxeengine.dll |
| Media players | 84 | - | musicplayer.exe |
| Calendar/Clock/etc | misc | - | S60 UI bloat |

## Stack conservé

| Catégorie | Fichiers | Taille | Critique pour |
|-----------|----------|--------|---------------|
| WiFi (WL1271) | 21 | 151 KB | Connexion réseau unique |
| Bluetooth | 25 | 180 KB | OBEX, PAN, SPP |
| Crypto | 11 | 875 KB | TLS, certificats, OpenSSL |
| Comms (ESock/HTTP) | 22 | 330 KB | Framework réseau |
| Reste S60 | 2250 | 39.8 MB | Système de base |

## Fichiers Webb injectés

| Fichier | Chemin ROFS1 | Taille | Rôle |
|---------|-------------|--------|------|
| webb_version.txt | data/webb/version.txt | 308 B | Identifiant firmware |
| webb_wifi.ini | data/webb/wifi.ini | 352 B | Config WiFi WPA2 |
| webb_autostart.ini | data/webb/autostart.ini | 751 B | Séquence boot + handoff Linux |
| webb_security.ini | data/webb/security.ini | 1009 B | Politique sécurité IPC/firewall/crypto |

## Artifacts produits

| Fichier | Taille | CRC32 |
|---------|--------|-------|
| RM-596_webb_e3.core.fpsx | 164,275,602 | 48187529 |
| RM596_webb_e3.vpl | 7,617 | 7aabb141 |
| rofs1_webb_injected.bin | 164,162,938 | 68f7b449 |
| rofs1_webb.bin (stripped) | 164,162,938 | 047ab2b9 |

## Vérifications

| Test | Résultat |
|------|----------|
| ROFS1 strip VERIFY | PASS (2640 files, 0 errors) |
| ROFS1 inject VERIFY | PASS (2644 files, 0 errors) |
| FPSX CRC32 recalculé | 48187529 ✓ |
| VPL CRC mis à jour | 81cb0eeb → 48187529 ✓ |
| EPOCARM5ROM (kernel E2) intact | 0x0070bed2 ✓ |
| ROFS1 header valid | imgSize=48,133,712 ✓ |
| Webb version string présent | 0x04c96d19 ✓ |
| BrowserEngine absent | Stripped ✓ |
| Taille FPSX inchangée | 164,275,602 = E2 ✓ |

## Architecture ROFS1 dans le FPSX

```
CORE FPSX (164,275,602 bytes)
├── Header FPSX (0x00000 - 0x1b817)
├── Region extracted as rofs1.bin (0x1b818 - EOF)
│   ├── Pre-ROFS data (NALO blocks, firmware blobs)
│   ├── ROFS1 image at +0x01e94825 (= FPSX offset 0x01eb003d)
│   │   ├── Header (48 bytes): ROFS v2.0
│   │   ├── DirTree: 43,378 bytes
│   │   ├── FileEntries: 175,914 bytes  
│   │   ├── FileData: 47,914,372 bytes
│   │   └── Total: 48,133,712 bytes (was 131,928,240 stock)
│   └── Post-ROFS padding (0xFF fill)
└── SOS+CORE ROM (at 0x0070bed2, 5,107,712 bytes — from E2)
```

## Outils créés

- `Tools/firmware/webb_rofs1_strip.py` — génère strip list depuis l'inventaire ROFS1
- `Tools/firmware/inject_rofs1_to_fpsx.py` — injecte rofs1.bin modifié dans le FPSX
- `Tools/firmware/rofs_repacker.py` strip/inject — déjà existant, cmd_inject implémenté

## Contenu Webb configs

### webb_autostart.ini
- Phase1: WiFi WL1271, Display AMOLED, Touch, Sensors
- Phase2: CommsFramework (ESock/C32), WiFi DHCP
- Phase3: Linux handoff (rapuyama), kernel+initramfs sur eMMC
- Watchdog PA_SWD: mode=disable (à implémenter E4)

### webb_security.ini
- IPC: rate limit 1000/s, alert 500/s, TCB restreint
- Firewall: DROP inbound sauf SSH(22), VoIP(5060-5061)
- Crypto: RSA-2048 min, AES-256, curve25519-sha256

### webb_wifi.ini
- WPA2 minimum, reject open networks
- DHCP, auto-connect, power save
- Fallback USB tethering

## Prochaines étapes

- **E4:** PA_SWD watchdog analysis (modem reset blocker)
- **E5:** End-to-end flash script (make_webb_firmware.sh)
