# WebbOS Configuration Files — Install Makefile
# Usage: make install DESTDIR=/path/to/rootfs
#
# Installs all hardware/system configs into a target rootfs.

DESTDIR ?= /tmp/webb_rootfs

.PHONY: all install install-alsa install-display install-gps install-network install-crypto install-init clean

all:
	@echo "WebbOS Config Installer"
	@echo "Usage: make install DESTDIR=/path/to/rootfs"
	@echo ""
	@echo "Targets: install-alsa install-display install-gps install-network install-crypto install-init"

install: install-alsa install-display install-gps install-network install-crypto install-init
	@echo "[configs] All configs installed to $(DESTDIR)"

install-alsa:
	@echo "[configs] Installing ALSA config..."
	@mkdir -p $(DESTDIR)/etc
	@cp alsa/asound.conf $(DESTDIR)/etc/asound.conf
	@chmod 644 $(DESTDIR)/etc/asound.conf

install-display:
	@echo "[configs] Installing display configs..."
	@mkdir -p $(DESTDIR)/etc/webb/display
	@cp display/nokia_n8_drm.conf $(DESTDIR)/etc/webb/display/
	@cp display/nokia_n95_fb.conf $(DESTDIR)/etc/webb/display/
	@chmod 644 $(DESTDIR)/etc/webb/display/*.conf

install-gps:
	@echo "[configs] Installing GPS config..."
	@mkdir -p $(DESTDIR)/etc
	@mkdir -p $(DESTDIR)/var/cache/gps
	@mkdir -p $(DESTDIR)/var/log/gps
	@cp gps/gpsd.conf $(DESTDIR)/etc/gpsd.conf
	@chmod 644 $(DESTDIR)/etc/gpsd.conf

install-network:
	@echo "[configs] Installing network configs..."
	@mkdir -p $(DESTDIR)/etc
	@cp network/iptables.rules $(DESTDIR)/etc/iptables.rules
	@cp network/ip6tables.rules $(DESTDIR)/etc/ip6tables.rules
	@cp network/wpa_supplicant.conf $(DESTDIR)/etc/wpa_supplicant.conf
	@chmod 600 $(DESTDIR)/etc/iptables.rules
	@chmod 600 $(DESTDIR)/etc/ip6tables.rules
	@chmod 600 $(DESTDIR)/etc/wpa_supplicant.conf

install-crypto:
	@echo "[configs] Installing crypto scripts..."
	@mkdir -p $(DESTDIR)/usr/sbin
	@mkdir -p $(DESTDIR)/etc/luks
	@cp crypto/luks_setup.sh $(DESTDIR)/usr/sbin/luks_setup.sh
	@chmod 755 $(DESTDIR)/usr/sbin/luks_setup.sh

install-init:
	@echo "[configs] Installing init config..."
	@mkdir -p $(DESTDIR)/etc/webb
	@cp init/webb_init.conf $(DESTDIR)/etc/webb/webb_init.conf
	@chmod 644 $(DESTDIR)/etc/webb/webb_init.conf

clean:
	@echo "Nothing to clean (config files only)"
