#!/bin/bash
# QEMU system boot test for WebbOS ARM
# Usage: bash qemu_boot_test.sh [kernel_dir]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
KERNEL_DIR="${1:-$PROJECT_DIR/Build-Artifacts/linux-arm/kernel}"
INITRAMFS="$PROJECT_DIR/Build-Artifacts/linux-arm/initramfs.cpio.gz"

ZIMAGE="$KERNEL_DIR/zImage"
DTB="$KERNEL_DIR/versatile-pb.dtb"

if [ ! -f "$ZIMAGE" ]; then
    echo "ERROR: Kernel not found at $ZIMAGE"
    echo "Build it first: cd Linux/kernel && bash build_linux_kernel.sh"
    exit 1
fi

if [ ! -f "$INITRAMFS" ]; then
    echo "ERROR: Initramfs not found at $INITRAMFS"
    exit 1
fi

echo "=== WebbOS QEMU Boot Test ==="
echo "  Kernel:    $ZIMAGE"
echo "  Initramfs: $INITRAMFS"
echo "  Machine:   versatilepb (ARM926EJ-S)"
echo "  RAM:       256M"
echo ""
echo "Press Ctrl-A X to exit QEMU"
echo ""

qemu-system-arm \
    -M versatilepb \
    -m 256 \
    -kernel "$ZIMAGE" \
    -initrd "$INITRAMFS" \
    -append "console=ttyAMA0 root=/dev/ram0 rdinit=/init" \
    -dtb "$DTB" \
    -nographic \
    -no-reboot \
    -net nic -net user
