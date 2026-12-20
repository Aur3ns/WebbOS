# G3 — Kernel 6.12.123 LTS + SSH + Network + Thermal

**Date:** 2026-12-19
**Status:** ALL PASS

## Kernel Upgrade: 6.1.119 → 6.12.123 LTS

| Metric | Before (6.1.119) | After (6.12.123) |
|--------|------------------|-------------------|
| zImage | 5.6MB | **3.3MB** (-40%) |
| Modules | 12 | 35 |
| Thermal | None | Conservative gov, trip points |
| Power | None | WiFi PS, USB autosuspend |
| ZRAM | Compiled in | 64MB lz4 auto |
| Landlock | Yes | Yes |
| Audit | Yes | Yes |

## SSH — Fully Operational

```
$ ssh -p 2222 root@127.0.0.1
Linux webb-n8 6.12.123 #1 SMP armv7l

=== SSH Server ===
   93 root  sshd: /usr/sbin/sshd -e [listener]
  108 root  sshd: root@notty

=== Network ===
eth0: inet 10.0.2.15/24
Default: via 10.0.2.2
DNS: 10.0.2.3

=== Webb Applications ===
  webb_shell    /bin/webb_shell
  webb_net      /bin/webb_net
  webb_bt       /bin/webb_bt
  webb_voip     /bin/webb_voip
  webb_msg      /bin/webb_msg

=== OpenSSH Tools ===
  ssh           /usr/bin/ssh
  sshd          /usr/sbin/sshd
  scp           /usr/bin/scp
  sftp          /usr/bin/sftp
  ssh-keygen    /usr/bin/ssh-keygen
  ssh-agent     /usr/bin/ssh-agent
  ssh-add       /usr/bin/ssh-add
  sftp-server   /usr/sbin/sftp-server

=== Security ===
LSM: capability,landlock
landlock: Up and running
audit: initialized
ASLR: 2 (full)
```

## Fixes Applied

1. **sshd privilege separation**: Added `sshd:x:74:74` user, `/var/empty` owned root:root 755, `/var/run/sshd`
2. **sshd_config**: Removed `UsePAM` (not compiled), fixed `ChallengeResponseAuthentication` → `KbdInteractiveAuthentication`
3. **Shadow file**: `root::20496:...` (epoch 20496, not 0 = not expired)
4. **Authorized keys**: Host ed25519 pubkey injected into `/root/.ssh/authorized_keys`
5. **Entropy seeding**: `/proc/interrupts` + `/proc/meminfo` + `/proc/stat` + `boot_id` → `/dev/urandom` before sshd
6. **DHCP**: `udhcpc` with `default.script` handling `deconfig/bound/renew`, fallback to static 10.0.2.15
7. **ZRAM**: 64MB lz4 compressed swap
8. **Thermal**: CPU governor ondemand/conservative, trip points at 75/85/95°C
9. **Power**: WiFi power save, USB autosuspend 2s, TCP keepalive tuning

## Boot Command

```
qemu-system-arm -M vexpress-a9 -m 256 -cpu cortex-a9 \
    -kernel Linux/build/zImage \
    -dtb Linux/build/vexpress-v2p-ca9.dtb \
    -initrd Build-Artifacts/n8-firmware/webb_initramfs_v2.0_final.cpio.gz \
    -append "console=ttyAMA0 rdinit=/sbin/init loglevel=3" \
    -display none -serial stdio -monitor none -no-reboot \
    -net nic -net user,hostfwd=tcp::2222-:22
```

Then: `ssh -p 2222 root@127.0.0.1`

## Artifacts

- `Linux/build/zImage` — 3.3MB kernel 6.12.123 LTS
- `Linux/build/vexpress-v2p-ca9.dtb` — QEMU DTB
- `Linux/kernel/n8_qemu_612.config` — Full kernel config
- `Linux/configs/thermal.sh` — Thermal management (4.3KB)
- `Linux/configs/power.sh` — Power management (3.6KB)
- `Build-Artifacts/n8-firmware/webb_initramfs_v2.0_final.cpio.gz` — 20MB initramfs
- `Build-Logs/linux/webb_v11_full_test.log` — Boot test logs
