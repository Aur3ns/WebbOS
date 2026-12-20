# I2 — Complete PC-Side Work Summary (sans hardware physique)

**Date:** 2026-12-20
**Status:** TOUT CE QUI PEUT ÊTRE FAIT SUR PC EST FAIT

## Inventaire Complet — Ce qui tourne dans QEMU

### Système
| Composant | Version/Détail |
|-----------|---------------|
| Kernel | Linux 6.12.123 LTS (ARMv7 vexpress-a9) |
| RAM | 242MB (79MB utilisés, 67% libre) |
| Shell | GNU Bash 5.2.37 + BusyBox 155 applets |
| SSH | OpenSSH 9.6p1, Ed25519, pubkey auth |
| Init | Custom rcS v2.4 (hardening + firewall + fail2ban) |
| ZRAM | 64MB lz4 compressed swap |
| Réseau | eth0 DHCP, DNS fonctionnel, SSH port 22 |

### Webb Core Apps (6 outils)
| Outil | Taille | Fonction |
|-------|--------|----------|
| `webb_avkon` | 792K | Nokia S60 Avkon UI (360x640, boot splash, 12 icons, skin, analog clock) |
| `webb_voip` | 3.0MB | SIP/SRTP encrypted VoIP calls |
| `webb_msg` | 4.4MB | X3DH + Double Ratchet encrypted messaging |
| `webb_shell` | 529K | Advanced interactive shell |
| `webb_net` | 661K | Network reconnaissance toolkit |
| `webb_bt` | 595K | Bluetooth scanner/toolkit |

### NetHunter Security Tools (8 outils)
| Outil | Taille | Équivalent Kali |
|-------|--------|----------------|
| `webb_scan` | 624K | nmap (TCP/SYN scan, service detection, timing profiles) |
| `webb_sniff` | 700K | tcpdump (raw capture, BPF filters, pcap output) |
| `webb_nc` | 790K | ncat (TCP/UDP, exec shells, port scan) |
| `webb_arp` | 700K | arp-scan + arpspoof (discovery + MITM) |
| `webb_crack` | 622K | hydra + hashcat (online brute + hash crack MD5/SHA) |
| `webb_mitm` | 934K | bettercap (DNS spoof, HTTP proxy, ARP MITM, SSL strip) |
| `webb_wifi` | 769K | airmon-ng + airodump (scan, monitor, deauth, channel hop) |
| `webb_exploit` | 862K | msfconsole (multi-handler, payload gen, meterpreter-lite) |

### System Tools (6 outils)
| Outil | Taille | Fonction |
|-------|--------|----------|
| `webb_fw` | 769K | iptables manager (profiles, port knocking, save/load) |
| `webb_crypto` | 695K | AES-256-CBC, SHA-256/512, MD5, HMAC, X25519, secure wipe |
| `webb_dns` | 694K | DNS dig-style (A/MX/NS/TXT/SOA, AXFR, subdomain brute) |
| `webb_http` | 855K | HTTP client (GET/POST, dir brute, security headers) |
| `webb_tunnel` | 860K | SOCKS5 proxy, HTTP CONNECT, TCP/UDP port forward |
| `webb_sys` | 696K | System info, process list, security audit |

### Data + Resources
- Wordlists: 283 entries (passwords, subdomains, directories)
- Services DB: 107 port→service mappings
- OUI DB: 119 MAC→vendor mappings
- Cheatsheet: 82-line quick reference
- Payloads: reverse shell templates
- Recon script: automated network survey
- Nokia assets: 5 real Nokia TTF fonts, S60 skin textures, MBM loader

### Sécurité
- ASLR niveau 2 (full)
- kptr_restrict=1 (kernel pointers cachés)
- IP forwarding désactivé
- SYN cookies activés
- ICMP redirects désactivés
- Reverse path filtering
- Core dumps désactivés
- dmesg restricté
- Firewall iptables DROP par défaut
- Fail2ban (5 échecs SSH → ban 600s)
- SSH pubkey only
- ZRAM 64MB swap

### Totaux
- **21 outils Webb** (tous ARM EABI5 static)
- **123 commandes** système total
- **155+ applets** BusyBox
- **Initramfs v2.4** : 31MB compressed
- **10MB RAM** au boot (sur 242MB)

---

## Nokia N95 — Structure Préparée

Le N95 (OMAP2420/ARMv6) a sa structure prête dans `Kernel-Corpus/targets/n95-family/`:
- Hardware map documenté
- Variant config pour ARMv6
- Porting plan depuis le N8

---

## Ce qui RESTE — Nécessite le Hardware Physique

### Critique (bloquants pour usage réel)
1. **PA_SWD Watchdog** — Le modem RapuYama reset le SoC après 20-90s si pas de heartbeat. Doit être neutralisé/petté depuis Linux après le handoff Symbian. Adresse registre TBD sur hardware.
2. **Flash réel** — Tester la chaîne de flash (Phoenix via Wine → CORE FPSX modifié → boot). Le CRC32 est validé, mais le NALO (signature per-section) est inconnu.
3. **WiFi WL1271** — La liaison vitale du téléphone. rapuyama-linux confirme que ça marche (WPA2 + DHCP). Doit être testé avec notre kernel.

### Important (fonctionnalité complète)
4. **Audio** — TPA6130A2 amp + codec audio. Pas de sources dispo, nécessite reverse engineering des registres I2C/I2S ou réutilisation du driver rapuyama-linux.
5. **HDMI** — Mini-HDMI avec HDCP. Propriétaire, registres inconnus. rapuyama-linux n'a pas de support HDMI.
6. **GPS** — Intégré au SoC RapuYama. Propriétaire. Possiblement accessible via le modem ISI ou via /dev/ttyX si le firmware modem l'expose.
7. **Display AMOLED** — rapuyama-linux a un driver framebuffer fonctionnel (640x360). Doit être intégré.
8. **Touch** — rapuyama-linux a un driver tactile fonctionnel (capacitif 180x320). Doit être intégré.

### Nice-to-have (enrichissement)
9. **Camera 12MP** — IVE3 accélérateur propriétaire. Très complexe sans docs.
10. **NFC** — Aucune source, reverse engineering nécessaire.
11. **FM Radio** — TI BTFM, potentiellement accessible via le même driver BT.
12. **Accéléromètre/Magnétomètre** — rapuyama-linux les a fonctionnels via /sys/class/input.

---

## Prochaines Étapes (avec hardware)

```
1. Flash stock firmware inchangé → confirmer chaîne de flash
2. Flash ROFS1 modifié (cosmétique) → confirmer CRC bypass
3. Flash CORE modifié minimal → confirmer boot avec notre kernel
4. Neutraliser PA_SWD watchdog
5. Handoff Symbian → Linux
6. WiFi WL1271 → SSH → validation complète
7. Audio/HDMI/GPS integration
```
