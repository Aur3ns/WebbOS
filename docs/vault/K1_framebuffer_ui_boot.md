# K1 — Framebuffer UI Boot (PL111 DRM + Nokia S60 UI)

**Date:** 2026-12-20
**Status:** COMPLET — splash + UI idle Nokia S60 fonctionnels dans QEMU

## Problème résolu

Le kernel QEMU (vexpress-a9) ne créait pas `/dev/fb0`. La chaîne PL111 → SiI9022 DVI → panel ne prouvait pas car QEMU n'émule pas le chip SiI9022 sur I2C.

## Solution

1. **Kernel config** : ajout DRM_PL111 + DRM_SII902X + DRM_DISPLAY_CONNECTOR + DRM_FBDEV_EMULATION + DRM_PANEL_SIMPLE à partir du config extrait du kernel fonctionnel (23 options ajoutées, pas 752)
2. **DTB modifié** : suppression des nœuds `dvi-transmitter@39/@60` (SiI9022 non émulé), remplacement par un nœud `panel0` compatible `panel-dpi` (640x480 VGA timing) connecté directement au CLCD coretile
3. **Résultat** : `/dev/fb0` = `pl111drmfb` 640x480 16bpp stride=1280

## Fichiers modifiés/créés

| Fichier | Description |
|---------|-------------|
| `Linux/kernel/n8_qemu_612.config` | Config kernel mis à jour avec DRM PL111 chain |
| `Linux/kernel/vexpress-panel.dts` | DTS modifié avec panel simple au lieu de SiI9022 |
| `Linux/build/zImage` | Kernel 3.4MB avec DRM PL111 + panel-simple |
| `Linux/build/vexpress-v2p-ca9.dtb` | DTB avec panel0 dvi-connector |
| `Build-Artifacts/screenshots/webb_splash_qemu.png` | Capture du splash Nokia |
| `Build-Artifacts/screenshots/webb_avkon_idle_qemu.png` | Capture de l'UI idle S60 |

## Boot séquence visuellement validée

```
1. Kernel boot (3.4MB, PL111 DRM + panel-simple)
2. /dev/fb0 créé : 640x480 16bpp pl111drmfb
3. rcS exécute webb_splash → animation Nokia (mains + "NOKIA" + "WEBBOS" + progress bar)
4. 3.5 secondes
5. webb_avkon démarre → UI idle Nokia S60 :
   - Status bar (réseau, WiFi, "WebbOS", batterie, heure)
   - Navi pane avec skin S60
   - Horloge analogique + digitale
   - Date + "WebbOS" opérateur
```

## Screenshots QEMU

- `webb_splash_qemu.png` : Nokia hands + "NOKIA" bleu + "WEBBOS" cyan + progress bar
- `webb_avkon_idle_qemu.png` : Écran idle S60 complet (horloge 17:18, Sun 20 Dec 2026)

## Commande QEMU fonctionnelle

```bash
qemu-system-arm -M vexpress-a9 -m 256 -smp 1 \
  -kernel Linux/build/zImage \
  -dtb Linux/build/vexpress-v2p-ca9.dtb \
  -initrd Build-Artifacts/n8-firmware/webb_initramfs_v3.2.cpio.gz \
  -append "console=ttyAMA0 rdinit=/sbin/init loglevel=0 quiet" \
  -serial stdio -display vnc=:99 -no-reboot \
  -net nic -net user,hostfwd=tcp::2222-:22
```

## Points pour hardware réel

- Sur N8 réel : AMOLED 360x640 nHD → les coordonnées WAVK_SCREEN_W/H=360/640 matchent
- Le DTB hardware (`n8.dts`) n'a pas de SiI9022 → pas de patch nécessaire
- Le driver display sera le DSI AMOLED, pas PL111
