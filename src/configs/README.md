# WebbOS Configuration Files

Hardware and system configs for Nokia N8 (P1) and Nokia N95 (P2).

## Files

| File | Purpose |
|------|---------|
| `alsa/asound.conf` | ALSA audio — TLV320AIC34 codec, dmix, VoIP duplex, HDMI, BT A2DP |
| `display/nokia_n8_drm.conf` | N8 display — 360x640 nHD AMOLED + mini-HDMI (720p/1080p) |
| `display/nokia_n95_fb.conf` | N95 display — 240x320 QVGA TFT + composite TV-out |
| `gps/gpsd.conf` | A-GPS daemon — NMEA, SUPL A-GPS, power management |
| `network/iptables.rules` | IPv4 firewall — DROP default, SSH/DNS/VoIP/DHCP allowed |
| `network/ip6tables.rules` | IPv6 firewall — mirrors IPv4, NDP mandatory rules |
| `network/wpa_supplicant.conf` | WPA2/WPA3 WiFi — templates for PSK, enterprise, hidden |
| `crypto/luks_setup.sh` | dm-crypt/LUKS — AES-256-XTS, Argon2id, data partition |
| `init/webb_init.conf` | Master init config — hostname, ZRAM, SSH, firewall, display |

## Install

```sh
make install DESTDIR=/path/to/initramfs/root
```
