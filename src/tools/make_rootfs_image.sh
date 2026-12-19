#!/bin/bash
# ============================================================================
# make_rootfs_image.sh — Create ext4 rootfs image for Nokia N8 WebbOS
#
# Takes Linux/rootfs/ as input, creates a flashable ext4 image
# Output: Linux/build/rootfs.ext4
# ============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
ROOTFS="$PROJECT_ROOT/Linux/rootfs"
BUILD_DIR="$PROJECT_ROOT/Linux/build"
OUTPUT="$BUILD_DIR/rootfs.ext4"
IMAGE_SIZE_MB="${1:-64}"  # Default 64MB, override with arg
MOUNT_DIR="$BUILD_DIR/mnt_rootfs"

echo "============================================"
echo " WebbOS rootfs image builder"
echo "============================================"
echo ""

if [[ ! -d "$ROOTFS" ]]; then
    echo "ERROR: rootfs directory not found: $ROOTFS"
    exit 1
fi

mkdir -p "$BUILD_DIR"

# Check if running as root (needed for mknod, mount, chown)
if [[ $EUID -ne 0 ]]; then
    echo "NOTE: Not running as root. Using fakeroot if available."
    if command -v fakeroot &>/dev/null; then
        exec fakeroot "$0" "$@"
    fi
    echo ""
    echo "Without root or fakeroot, device nodes and permissions won't be set."
    echo "The image will still be created but may not boot correctly."
    echo "Re-run with: sudo bash $0"
    echo ""
    USE_FAKEROOT=0
else
    USE_FAKEROOT=1
fi

echo "[1] Creating empty ext4 image (${IMAGE_SIZE_MB}MB)..."
dd if=/dev/zero of="$OUTPUT" bs=1M count="$IMAGE_SIZE_MB" status=progress 2>&1

echo "[2] Formatting as ext4..."
mkfs.ext4 -F -L "webbos-root" -O ^metadata_csum,^64bit -m 1 -q "$OUTPUT"

echo "[3] Mounting image..."
mkdir -p "$MOUNT_DIR"
mount -o loop "$OUTPUT" "$MOUNT_DIR"

# Cleanup on exit
cleanup() {
    umount "$MOUNT_DIR" 2>/dev/null || true
    rmdir "$MOUNT_DIR" 2>/dev/null || true
}
trap cleanup EXIT

echo "[4] Copying rootfs..."
cp -a "$ROOTFS"/* "$MOUNT_DIR"/

echo "[5] Setting permissions..."
# Standard Unix permissions
chmod 755 "$MOUNT_DIR"
chmod 755 "$MOUNT_DIR"/{bin,sbin,usr,usr/bin,usr/sbin,lib,etc,var,home,root}
chmod 700 "$MOUNT_DIR"/root
chmod 1777 "$MOUNT_DIR"/tmp
chmod 755 "$MOUNT_DIR"/var/run
chmod 600 "$MOUNT_DIR"/etc/shadow 2>/dev/null || true
chmod 600 "$MOUNT_DIR"/etc/ssh/ssh_host_*key 2>/dev/null || true
chmod 644 "$MOUNT_DIR"/etc/ssh/ssh_host_*key.pub 2>/dev/null || true
chmod 755 "$MOUNT_DIR"/etc/init.d/* 2>/dev/null || true

# Init scripts must be executable
chmod +x "$MOUNT_DIR"/init 2>/dev/null || true
chmod +x "$MOUNT_DIR"/etc/init.d/rcS 2>/dev/null || true
chmod +x "$MOUNT_DIR"/etc/init.d/firewall 2>/dev/null || true
chmod +x "$MOUNT_DIR"/sbin/webb_wdt_service 2>/dev/null || true

echo "[6] Creating device nodes..."
# Essential device nodes
mknod -m 622 "$MOUNT_DIR"/dev/console c 5 1
mknod -m 666 "$MOUNT_DIR"/dev/null c 1 3
mknod -m 666 "$MOUNT_DIR"/dev/zero c 1 5
mknod -m 666 "$MOUNT_DIR"/dev/full c 1 7
mknod -m 444 "$MOUNT_DIR"/dev/random c 1 8
mknod -m 444 "$MOUNT_DIR"/dev/urandom c 1 9
mknod -m 666 "$MOUNT_DIR"/dev/tty c 5 0
mknod -m 660 "$MOUNT_DIR"/dev/tty0 c 4 0
mknod -m 660 "$MOUNT_DIR"/dev/tty1 c 4 1
mknod -m 660 "$MOUNT_DIR"/dev/tty2 c 4 2
mknod -m 666 "$MOUNT_DIR"/dev/ptmx c 5 2

# Serial consoles
mknod -m 660 "$MOUNT_DIR"/dev/ttyO0 c 253 0  # OMAP UART0
mknod -m 660 "$MOUNT_DIR"/dev/ttyO1 c 253 1  # OMAP UART1
mknod -m 660 "$MOUNT_DIR"/dev/ttyO2 c 253 2  # OMAP UART2 (console)
mknod -m 660 "$MOUNT_DIR"/dev/ttyGS0 c 252 0 # USB gadget serial

# MMC/eMMC
mknod -m 660 "$MOUNT_DIR"/dev/mmcblk0 b 179 0    # eMMC
mknod -m 660 "$MOUNT_DIR"/dev/mmcblk0p1 b 179 1
mknod -m 660 "$MOUNT_DIR"/dev/mmcblk0p2 b 179 2
mknod -m 660 "$MOUNT_DIR"/dev/mmcblk0p3 b 179 3
mknod -m 660 "$MOUNT_DIR"/dev/mmcblk1 b 179 8    # microSD
mknod -m 660 "$MOUNT_DIR"/dev/mmcblk1p1 b 179 9

# Loop devices (for mounting images)
for i in $(seq 0 7); do
    mknod -m 660 "$MOUNT_DIR"/dev/loop$i b 7 $i
done

# Watchdog
mknod -m 660 "$MOUNT_DIR"/dev/watchdog c 10 130

# Framebuffer
mknod -m 660 "$MOUNT_DIR"/dev/fb0 c 29 0

# Input
mkdir -p "$MOUNT_DIR"/dev/input
mknod -m 660 "$MOUNT_DIR"/dev/input/event0 c 13 64  # touchscreen
mknod -m 660 "$MOUNT_DIR"/dev/input/event1 c 13 65  # keys
mknod -m 660 "$MOUNT_DIR"/dev/input/event2 c 13 66  # accelerometer

echo "[7] Creating required directories..."
mkdir -p "$MOUNT_DIR"/{proc,sys,dev/pts,dev/shm,run,var/log,var/empty,var/spool/cron}
mkdir -p "$MOUNT_DIR"/usr/share/udhcpc

# DHCP client script for BusyBox udhcpc
cat > "$MOUNT_DIR"/usr/share/udhcpc/default.script << 'DHCP_EOF'
#!/bin/sh
# udhcpc script for WebbOS
case "$1" in
    deconfig)
        ip addr flush dev "$interface"
        ip link set "$interface" up
        ;;
    renew|bound)
        ip addr add "$ip/${mask:-24}" dev "$interface"
        if [ -n "$router" ]; then
            ip route add default via "$router" dev "$interface"
        fi
        if [ -n "$dns" ]; then
            echo -n > /etc/resolv.conf
            for d in $dns; do
                echo "nameserver $d" >> /etc/resolv.conf
            done
        fi
        if [ -n "$domain" ]; then
            echo "search $domain" >> /etc/resolv.conf
        fi
        ;;
esac
DHCP_EOF
chmod +x "$MOUNT_DIR"/usr/share/udhcpc/default.script

echo "[8] Syncing and unmounting..."
sync
umount "$MOUNT_DIR"
trap - EXIT
rmdir "$MOUNT_DIR"

echo ""
echo "============================================"
echo " Rootfs image created"
echo "============================================"
echo "  File:   $OUTPUT"
echo "  Size:   $(du -h "$OUTPUT" | cut -f1) (${IMAGE_SIZE_MB}MB allocated)"
echo "  Label:  webbos-root"
echo "  Format: ext4"
echo ""
echo "To inspect: sudo mount -o loop $OUTPUT /mnt"
echo "To flash to eMMC partition or microSD"
echo "============================================"
