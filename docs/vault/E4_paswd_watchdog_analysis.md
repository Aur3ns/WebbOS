# E4 — PA_SWD Watchdog Analysis

**Date:** 2026-12-19
**Status:** ANALYSIS COMPLETE (implementation requires hardware)

## Les Trois Watchdogs du Nokia N8

Le N8 (RapuYama SoC) a trois mécanismes de reset indépendants:

| # | Watchdog | Registre / Mécanisme | Timeout | Couche |
|---|----------|---------------------|---------|--------|
| 1 | **SoC counter** | MMIO `0x200336C4`, reload `0x3FFFFFFF` | ~13s | Hardware (SoC) |
| 2 | **PMIC** | CBUS `0x20030700`, dev1 reg `0x17`, reload `0x30` | 48s | Hardware (PMU Pearl/Gazoo) |
| 3 | **PA_SWD** | Secure command `0x1f` via ISASW | 240s | Firmware (modem ISA) |

**Si un seul n'est pas servi → le téléphone reset.**

## Analyse détaillée

### Watchdog 1: SoC Counter (~13s)
- Registre MMIO à `0x200336C4` dans le domaine clock/power
- Valeur de reload: `0x3FFFFFFF`
- **Solution:** `rapuyama_wdt.c` dans le kernel Linux — kick périodique via timer
- **Dans notre cas:** Le kernel Symbian custom le service déjà pendant l'init. Après handoff Linux, le driver Linux prend le relais.

### Watchdog 2: PMIC (48s)
- Accès via CBUS (bus propriétaire Nokia): base `0x20030700`
- Device 1, registre hardware `0x17`, registre firmware index `0x13`
- Valeur de reload: `0x30`
- **Solution:** `rapuyama_wdt.c` — même driver que le SoC counter
- **Attention:** Un mauvais accès CBUS au PMIC éteint le téléphone en ~2 secondes

### Watchdog 3: PA_SWD (240s) — LE BLOQUEUR PRINCIPAL
- **Mécanisme:** Le firmware ISASW (ISA Software Runtime) du modem RapuYama appelle une fonction "pet" périodiquement
- **La fonction pet** attend une réponse du côté APE (Symbian). Si pas de réponse après 240s → hard reset
- **Sur E6:** La fonction pet est à l'adresse virtuelle `0xc6262b38` dans l'espace ISASW
- **Solution rapuyama-linux:** Redirect Thumb de la fonction pet vers un handler Linux qui répond automatiquement

## Protocole ISI MCE (alternative)

Le Modem Control Entity offre une commande `MCE_WATCHDOG_CONTROL_REQ`:

```
ISI Header (8 bytes):
  [0] Media:    0x26 (PN_MEDIA_MODEM_HOST_IF)
  [1] RecvDev:  0x60 (PN_DEV_MODEM)
  [2] SendDev:  0x00 (PN_DEV_HOST)
  [3] Resource: 0xC2 (PN_MODEM_MCE)
  [4-5] Length: 0x0006
  [6] RecvObj:  0x00
  [7] SendObj:  0x00

MCE_WATCHDOG_CONTROL_REQ body (4 bytes):
  [8]  TransID:   0x01
  [9]  MessageID: 0x0C (MCE_WATCHDOG_CONTROL_REQ)
  [10] Action:    0x00 (MCE_DISABLE) ou 0x01 (MCE_ENABLE)
  [11] Filler:    0x00
```

Réponse: `MCE_WATCHDOG_CONTROL_RESP` (0x0D), Status: `MCE_OK` (0x00)

**MAIS:** Cette commande ISI désactive le watchdog MCE, PAS le PA_SWD. Le PA_SWD opère à un niveau plus profond — c'est un mécanisme de sécurité hardware/firmware du modem qui ne peut être désactivé que par:
1. Redirect du handler dans le firmware ISASW (méthode rapuyama)
2. Service du heartbeat depuis le côté APE

## Mécanisme PA_SWD (rapuyama reverse-engineering)

```
Modem RapuYama
├── MCU firmware (ARM7/ARM9)
│   └── ISASW runtime (ISA Software)
│       └── PA_SWD pet function (Thumb code)
│           ├── Appelée périodiquement (~210s, timeout-30s)
│           ├── Envoie secure command 0x1f vers APE
│           ├── Attend réponse: {1, timeout|timeout<<16}
│           └── Si pas de réponse → CMT_RESET → hard reboot
└── DSP firmware
    └── Baseband traitement signal
```

La solution rapuyama-linux:
```c
// swd_runtime.c (simplifié)
static uint32_t pet(void *request, uint32_t *response) {
    response[0] = 1;              // Success
    response[1] = 240 | 240<<16;  // Timeout = 240s both fields
    return 1;
}

// Redirect la fonction originale vers notre handler
isi_thumb_redirect(0xc6262b38, (uintptr_t)pet);
```

## Adresses N8 (à déterminer)

### ISASW Memory Map
- **Virtual:** `0xc6200000` → `0xc6600000` (4 MB)
- **Physical:** `0x10480000`
- Préservé dans les page tables Symbian après handoff Linux

### Candidats pet function dans le CORE FPSX N8
Recherche par prologue Thumb `PUSH + MOV r5,r0 + MOV r6,r1`:

| Offset dans CORE | Pattern | Notes |
|-------------------|---------|-------|
| `0x0181386e` | `70b5 8eb0 0546 0e46...` | ★★ CANDIDATE (MOV r0,#1 + 0xF0 nearby) |
| `0x01813a46` | `70b5 8eb0 0546 0e46...` | ★★ CANDIDATE |
| `0x01813c10` | `70b5 8eb0 0546 0e46...` | ★★ CANDIDATE |
| `0x01813efc` | `70b5 96b0 0546 0e46...` | ★★ CANDIDATE |

**L'adresse exacte ne peut être confirmée que sur hardware** (boot test avec rapuyama-linux + logging).

## Stratégie de neutralisation pour Webb

### Phase Symbian (avant handoff Linux)
1. **WDT2 OMAP:** Déjà désactivé par le PRCM init du BSP (`SetClockState(EClkWdt2_F, EClkOff)`)
2. **MCE watchdog:** Envoyer `MCE_WATCHDOG_CONTROL_REQ(DISABLE)` via ISI (`webb_wdt_disable.exe`)

### Phase Linux (après handoff)
1. **SoC counter:** `rapuyama_wdt.c` — kick timer à 0x200336C4
2. **PMIC:** `rapuyama_wdt.c` — kick CBUS à 0x20030700
3. **PA_SWD:** `secure_wdt.c` + `secure_wdt_call.S` — redirect ISASW pet function
   - **Nécessite:** L'adresse pet du firmware N8 (à trouver sur hardware)
   - **Alternative:** Envoyer `e6.swd=0` et accepter le reset 240s (mode test)

### Fallback sans hardware
- Compiler le kernel Linux avec le bridge PA_SWD désactivé (`e6.swd=0`)
- Le téléphone reset après ~240s — suffisant pour des tests rapides
- Itérer: boot → tester → reset → modifier → reboot

## Outils créés

| Fichier | Rôle |
|---------|------|
| `Tools/firmware/find_paswd_pet.py` | Recherche la fonction pet PA_SWD dans le firmware |
| `sf/os/webb/watchdog/webb_wdt_kill.h` | Header: constantes WDT OMAP + ISI MCE |
| `sf/os/webb/watchdog/webb_wdt_kill.cpp` | Kernel extension: désactive WDT2 + envoie MCE disable |
| `sf/os/webb/watchdog/webb_wdt_disable.cpp` | User-space EXE: neutraliseur watchdog avant handoff |
| `sf/os/webb/watchdog/webb_wdt_disable.mmp` | Build config pour l'EXE |

## Sources de référence

| Fichier | Contenu |
|---------|---------|
| `mceisi.h` | Définitions ISI MCE watchdog (0x0C/0x0D) |
| `phonetisi.h` | Format header ISI (8 bytes) |
| `pn_const.h` | Constantes Phonet (PN_DEV_MODEM=0x60, PN_MODEM_MCE=0xC2) |
| `isiif.h` | API user-space ISI (RISIIf::Send) |
| `omap3630_assp.h` | Registres WDT2 OMAP (0x48314000) |
| `prcm.cpp` | Clock gating WDT2 (déjà fait dans init) |
| `swd_runtime.c` (rapuyama) | Implémentation du pet redirect |
| `n8-usb.dts` (rapuyama) | DTB N8 de test (sans PA_SWD) |
| `other-phones.md` (rapuyama) | Guide de test N8 spécifique |

## Prochaines étapes (nécessitent hardware)

1. Boot N8 avec rapuyama-linux (kernel E6 + `n8-usb.dtb`)
2. Obtenir dmesg et identifier les adresses ISASW spécifiques N8
3. Trouver la fonction pet PA_SWD par binary search dans le firmware chargé
4. Créer `n8-swd.dts` avec `n8.swd=1` et les adresses correctes
5. Valider le bridge PA_SWD sur N8 (objectif: >648s sans reset)

## Prochaine étape projet (sans hardware)

- **E5:** End-to-end flash script (`make_webb_firmware.sh`)
