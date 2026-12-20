# E5 — End-to-End Flash Pipeline

**Date:** 2026-12-19
**Status:** COMPLETE

## Pipeline

```
make_webb_firmware.sh
│
├── [2/8] Build N8 ROM
│   └── gen_n8_oby.py → Wine rombuild → n8_webb_rom.img
│
├── [3/8] Inject ROM into SOS+CORE
│   └── inject_rom_to_core.py → sos_core_webb.bin
│
├── [4/8] Replace SOS+CORE in FPSX
│   └── fpsx_toolkit.py replace → RM-596_webb_e2.core.fpsx
│
├── [5/8] Extract + Strip ROFS1
│   ├── fpsx_toolkit.py extract-partition ROFS1
│   ├── webb_rofs1_strip.py → strip list (248 files)
│   └── rofs_repacker.py strip → rofs1_webb.bin
│
├── [6/8] Inject Webb configs
│   └── rofs_repacker.py inject → rofs1_webb_injected.bin
│
├── [7/8] Build final FPSX
│   └── inject_rofs1_to_fpsx.py → RM-596_webb_e3.core.fpsx + VPL
│
└── [8/8] Validate
    ├── CRC32 ✓
    ├── EPOCARM5ROM present ✓
    ├── ROFS1 valid ✓
    ├── Webb version present ✓
    └── BrowserEngine stripped ✓
```

## Usage

```bash
cd /home/aur3ns/Bureau/Projet\ Webb
bash Tools/firmware/make_webb_firmware.sh
```

## Output

| Fichier | Description |
|---------|------------|
| `RM-596_webb_e3.core.fpsx` | CORE FPSX flashable (164 MB) |
| `RM596_webb_e3.vpl` | VPL avec CRC32 mis à jour |

## Flash Procedure

### Option A: Phoenix (Windows/Wine)
1. Installer Nokia Phoenix
2. Mettre le téléphone en mode flash (Vol Down + brancher USB)
3. Sélectionner le fichier FPSX
4. Flasher

### Option B: 0xFFFF (Linux natif)
```bash
0xFFFF -f RM-596_webb_e3.core.fpsx -F
```

### Option C: Rapuyama-linux (sans flash, via SIS)
1. Copier le kernel Image sur `E:\Image`
2. Copier le DTB sur `E:\e6.dtb`
3. Installer `e6bfix.sis` sur le téléphone
4. Lancer e6bfix → Boot Linux

## Bugs corrigés dans cette session

| Bug | Fix |
|-----|-----|
| `inject_rofs1_to_fpsx.py` hardcoded offsets | Auto-détection via ROFx signature |
| `inject_rofs1_to_fpsx.py` VPL `replace()` trop large | Regex ciblée sur le bloc `<File>` CORE |
| VPL E3 référençait `e2.core.fpsx` | Corrigé filename → `e3.core.fpsx` |
| MEMORY.md doublon E2 | Nettoyé |

## Dépendances

- Python 3
- Wine 10.0 (pour rombuild.exe)
- Nokia firmware stock (RM-596 Delight v6.7)
- Kernel-Corpus (sources Symbian + binaires compilés)
