# K2 — Nokia S60 Real Icons Integration

**Date:** 2026-12-20
**Status:** COMPLET — 20 vraies icônes Nokia S60 intégrées dans webb_avkon

## Problème résolu

Les icônes de la grille d'apps étaient procédurales (cercles colorés avec première lettre). L'utilisateur a demandé les VRAIES icônes Nokia S60.

## Solution

1. **Source:** 280 SVG Nokia S60 `qgn_menu_*.svg` dans `Kernel-Corpus/src/epoc32/s60/icons/`
2. **Conversion:** cairosvg (Python) SVG → PNG 64x64 avec rendu gradient correct
3. **Format framebuffer:** PNG → RGBA brut (16384 octets = 64×64×4 par icône)
4. **Loader:** `wavk_rgba_load()` ajouté à wavk_gfx.c — charge un fichier RGBA brut en WavkBitmap
5. **Fallback:** Si le fichier RGBA manque, le code retombe sur l'icône procédurale

## Mapping icônes (20 apps)

| App | SVG Nokia source | Rendu |
|-----|-----------------|-------|
| Terminal | A_H/qgn_menu_group_tools.svg | Boîte à outils bleue |
| SSH | A_H/qgn_menu_group_connect.svg | Globe connexion |
| VoIP | qgn_menu_voip.svg | Téléphone VoIP |
| Messages | qgn_menu_mce.svg | Enveloppe + plume |
| Network | qgn_menu_browser.svg | Globe bleu/vert (gradients) |
| Bluetooth | qgn_menu_bt.svg | Ovale bleu + logo BT |
| Files | qgn_menu_fmgr.svg | Dossier fichiers |
| Settings | qgn_menu_set.svg | Clé à molette bleue |
| Scanner | qgn_menu_bcr.svg | Scanner code-barres |
| Sniffer | qgn_indi_wlan_sniffer_plugin_off.svg | WLAN sniffer |
| Netcat | qgn_prop_wlan_easy.svg | WLAN |
| ARP | qgn_prop_wlan_bearer.svg | WLAN bearer |
| Cracker | qgn_note_keyguard_unlocked_anim_4.svg | Cadenas ouvert |
| MITM | qgn_indi_wifi_protected_add.svg | WiFi protégé |
| WiFi | qgn_prop_wlan_easy.svg | WLAN |
| Exploit | qgn_graf_blid_searching_small_03.svg | Recherche |
| Contacts | qgn_menu_phob.svg | Carnet d'adresses |
| Camera | qgn_menu_cams.svg | Appareil photo |
| Clock | qgn_menu_calc.svg | Calculatrice |
| About | qgn_menu_about.svg | Info Nokia |

## Fichiers modifiés/créés

| Fichier | Description |
|---------|-------------|
| `Linux/apps/avkon/include/webb_avkon.h` | Ajout `wavk_rgba_load()` |
| `Linux/apps/avkon/src/wavk_gfx.c` | Implémentation `wavk_rgba_load()` |
| `Linux/apps/avkon/src/wavk_main.c` | Chargement icônes RGBA depuis `/usr/share/avkon/icons/` |
| `Linux/apps/avkon/assets/icons/*.png` | 20 PNG Nokia S60 (64x64) |
| `Linux/apps/avkon/assets/icons/*.rgba` | 20 RGBA bruts (16384B chacun) |
| `Linux/build/webb_avkon` | 902K recompilé |
| `Build-Artifacts/n8-firmware/webb_initramfs_v3.3.cpio.gz` | 33MB, 289 fichiers, avec icônes |

## Commande QEMU

```bash
qemu-system-arm -M vexpress-a9 -m 256 -smp 1 \
  -kernel Linux/build/zImage \
  -dtb Linux/build/vexpress-v2p-ca9.dtb \
  -initrd Build-Artifacts/n8-firmware/webb_initramfs_v3.3.cpio.gz \
  -append "console=ttyAMA0 rdinit=/sbin/init loglevel=0 quiet" \
  -serial stdio -display gtk -no-reboot \
  -monitor tcp:localhost:4451,server,nowait \
  -net nic -net user,hostfwd=tcp::2226-:22
```

## Validation

- 20 icônes RGBA dans `/usr/share/avkon/icons/` (confirmé SSH)
- webb_avkon charge les icônes au boot (PID 153, runtime 1:22+)
- Fallback procédural si fichier manquant
- cairosvg rend les gradients SVG Nokia correctement (globe bleu, BT bleu, settings clé)
