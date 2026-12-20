# J3 — Symbian→Linux Handoff Code (n8boot)

**Date:** 2026-12-20
**Status:** CODE COMPLET — 9 fichiers, prêt pour build SDK + Linux driver compilé

## Fichiers créés

| Fichier | Lignes | Taille | Description |
|---------|--------|--------|-------------|
| `Linux/handoff/n8boot.cpp` | ~400 | 16KB | App user-side: charge zImage+DTB+initramfs, appelle LDD |
| `Linux/handoff/n8boot_ldd.cpp` | ~250 | 10KB | LDD kernel-side: copie physique, flush caches, jump |
| `Linux/handoff/n8boot_asm.S` | 139 | 5.4KB | Trampoline ARMv6K: cache clean, MMU off, boot protocol |
| `Linux/handoff/watchdog_pet.cpp` | ~150 | 5.4KB | Utility Active Object: pet les 3 watchdogs periodiquement |
| `Linux/handoff/n8boot.mmp` | 90 | 3.6KB | MMP build pour les 3 targets (exe + ldd + watchdog) |
| `Linux/handoff/bld.inf` | 15 | 319B | Symbian build information file |
| `Linux/handoff/rapuyama_wdt.c` | 280 | 9.8KB | Linux kernel driver: pet les 3 watchdogs (kthread 4s), sysfs PA_SWD |
| `Linux/handoff/reboot_symbian.c` | 85 | 2.6KB | Linux utility: retour vers Symbian (startup mode + reboot) |
| `Linux/handoff/reboot_symbian_arm` | — | 623KB | ARM EABI5 static binary, prêt pour initramfs |
| `Linux/handoff/README.md` | 95 | — | Documentation boot chain, memory layout, deploy |

## Architecture

```
n8boot.exe (user mode, AllFiles+TCB)
    │
    ├── Ouvre E:\linux\zImage, E:\linux\n8.dtb, E:\linux\initramfs.cpio.gz
    ├── Charge tout en RAM (HBuf)
    ├── Charge n8boot_ldd.ldd via User::LoadLogicalDevice
    ├── Ouvre le canal LDD
    └── Envoie EN8BootLinux (DoControl, ne retourne JAMAIS)
        │
        ▼
n8boot_ldd.ldd (supervisor mode, ALL capabilities)
    │
    ├── Reçoit kernel data + DTB + initramfs
    ├── Calcule adresses virtuelles: PA + 0xB0000000 (mapping linéaire)
    ├── memcpy vers RAM physique:
    │   ├── 0x11608000: zImage
    │   ├── 0x12400000: DTB
    │   └── 0x12500000: initramfs
    ├── Copie trampoline vers 0x11604000
    ├── Pet les watchdogs (SoC + PMIC)
    └── Saute vers trampoline
        │
        ▼
n8boot_asm.S (trampoline, position-independent)
    │
    ├── cpsid aif (disable IRQ+FIQ)
    ├── MCR c7,c14,0 (clean+invalidate D-cache)
    ├── MCR c7,c10,4 (DSB)
    ├── MCR c7,c5,0 (invalidate I-cache)
    ├── MCR c8,c7,0 (invalidate TLB)
    ├── MRC/BIC/MCR c1,c0,0 (disable MMU+caches)
    ├── MCR c7,c5,4 (ISB)
    ├── r0=0, r1=0xFFFFFFFF, r2=DTB_phys
    └── mov pc, r4 → LINUX BOOT
```

## Points critiques

1. **Mapping linéaire RapuYama**: VA = PA + 0xB0000000 (confirmé sur E6, même SoC que N8)
2. **ARM boot protocol**: r0=0, r1=0xFFFFFFFF (use DTB), r2=DTB physical addr
3. **ARMv6K spécifique**: MCR c7,c14,0 pour clean+invalidate entire D-cache (pas disponible ARMv7)
4. **PA_SWD**: Le trampoline pet les watchdogs SoC+PMIC avant le jump, mais PA_SWD (modem 240s) nécessite hardware
5. **Capabilities**: n8boot.exe nécessite AllFiles+TCB, n8boot_ldd.ldd nécessite ALL — implique CFW ou signature développeur

## Verification hardware nécessaire

- Offset mapping physique→virtuel (0xB0000000)
- Adresses registres watchdog réelles
- Mécanisme PA_SWD (ISI message format)
- Est-ce que NALO bloque le CORE modifié?
- Est-ce que le mapping linéaire Symbian survit pendant l'exécution du trampoline?

## Linux-side Watchdog Driver (rapuyama_wdt.c)

Driver kernel Linux qui tourne en background (kthread) et pet les 3 watchdogs:

| Watchdog | Adresse | Timeout | Méthode |
|----------|---------|---------|---------|
| SoC WDT | 0x200336C4 | 13s | Unlock 0xAAAA/0x5555, check WWPS bit 4 |
| PMIC WDT | CBUS dev1 reg 0x17 | 48s | Écriture 0x01 |
| PA_SWD | ISASW (TBD) | 240s | Placeholder — sysfs pour set l'adresse à runtime |

- Intervalle pet: 4s (marge 9s pour SoC 13s)
- Sysfs: `/sys/devices/platform/rapuyama-wdt/pet_count` et `paswd_addr`
- DT binding: `compatible = "nokia,rapuyama-wdt"`

## Reboot vers Symbian (reboot_symbian.c)

Utilitaire Linux pour retourner à Symbian:
1. Écrit 0x0E dans le registre startup-mode (scratch register power domain)
2. Appelle reboot() pour reset propre
3. Alternative: laisser un watchdog expirer → boot Symbian par défaut
