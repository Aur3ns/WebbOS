# N95 — Preparation du Port WebbOS

**Date:** 2026-12-20
**Status:** Pre-firmware — structure et documentation preparees

## Hardware Nokia N95

- **SoC:** TI OMAP 2420 (ARM1136JF-S @ 332MHz, ARMv6)
- **RAM:** 64 MB (N95) / 128 MB (N95 8GB)
- **Display:** 240x320 QVGA TFT 2.6" (pas de touch)
- **WiFi:** 802.11b/g (probablement TI WL1251)
- **BT:** 2.0 + EDR
- **GPS:** A-GPS integre
- **Input:** D-pad 5 directions + softkeys + clavier numerique + slider
- **Camera:** 5 MP Carl Zeiss
- **OS:** Symbian OS 9.2, S60 3rd Edition FP1

Variantes principales: RM-159 (64MB, Europe), RM-320 8GB (128MB, Europe)

## Strategie de portage

**Partage avec N8 (>90% du userspace):**
- BusyBox, OpenSSH, Bash, Dropbear
- Webb apps: voip, msg, bt, net, shell, avkon
- Outils NetHunter et systeme
- Crypto, firewall, tunnel

**Specifique au N95:**
- Kernel Linux compile en ARMv6 (pas ARMv7)
- DTS/machine type OMAP2420
- Driver WiFi wl1251 (au lieu de wl1271)
- Driver display OMAP2 fbdev (240x320)
- Driver keypad (D-pad, pas touch)
- UI Avkon en layout QVGA 240x320

**Contrainte RAM 64 MB:**
- ZRAM 32 MB obligatoire
- Compiler en -Os (optimize size)
- Budget: kernel 8MB + sshd 2MB + avkon 4MB + 1 app 3MB = ~17 MB
- Reste ~47 MB pour buffers et cache

## Fichiers crees

- `Kernel-Corpus/targets/n95-family/README.md` — vue d'ensemble et status
- `Kernel-Corpus/targets/n95-family/hardware_map.md` — specs + comparaison N8
- `Kernel-Corpus/targets/n95-family/variant/n95_variant.md` — OMAP2420 vs 3630, boot chain, cross-compile
- `Kernel-Corpus/targets/n95-family/rom/webb_n95_plan.md` — plan de portage complet

## Pour avancer

1. **Firmware:** Telecharger RM-159 v35 depuis firmware.center (~89 MB)
2. **FPSX:** Extraire avec `Tools/firmware/fpsx_parser.py` (adapter pour BB5 N95)
3. **ROFS:** Extraire avec `Tools/firmware/rofs_extractor.py`
4. **Kernel:** Compiler 6.12.x en OMAP2420
5. **QEMU:** Tester avec `-M omap242x` si disponible
