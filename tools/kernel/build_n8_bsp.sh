#!/usr/bin/env bash
set -uo pipefail

# Projet Webb — Build Nokia N8 RM-596 BSP
# Single combined ASSP+Variant DLL (like Syborg kasyborg.dll)

SRC_ROOT="Kernel-Corpus/src"
SBS_HOME_REL="Symbian-Collection/work/reconstructed_kernel/sftools/dev/build/sbsv2/raptor"
TOOLCHAIN_REL="Tools/toolchains/arm-2012.03"
BSP_REL="Kernel-Corpus/targets/n8-rm596"
BUILD_LOG_DIR="Build-Logs/n8"

if [ ! -f "$BSP_REL/bld.inf" ]; then
    printf 'Run from Projet Webb root.\n' >&2
    exit 2
fi

mkdir -p "$BUILD_LOG_DIR"

Tools/kernel/ensure_ksrt_rtti.sh
Tools/kernel/ensure_libgcc_aeabi_exports.sh

# Setup N8 include tree
N8_INC="$SRC_ROOT/epoc32/include/n8rm596"
mkdir -p "$N8_INC/assp" "$N8_INC/variant"
cp -f "$BSP_REL/assp/inc/assp.mmh"              "$N8_INC/assp/"
cp -f "$BSP_REL/assp/inc/n8rm596_assp_priv.h"   "$N8_INC/assp/"
cp -f "$BSP_REL/assp/omap3630_assp.h"           "$N8_INC/assp/"
cp -f "$BSP_REL/assp/omap3630_gpio.h"           "$N8_INC/assp/"
cp -f "$BSP_REL/assp/omap3630_i2c.h"            "$N8_INC/assp/"
cp -f "$BSP_REL/assp/omap3630_dss.h"            "$N8_INC/assp/"
cp -f "$BSP_REL/variant/inc/n8rm596_variant.h"  "$N8_INC/variant/"
cp -f "$BSP_REL/variant.mmh"                    "$N8_INC/"

# SBS env
PROJECT_PROC_ROOT="/proc/$$/cwd"
export SBS_HOME="$PROJECT_PROC_ROOT/$SBS_HOME_REL"
export EPOCROOT="$PROJECT_PROC_ROOT/$SRC_ROOT/"
export SBS_BUILD_DIR="$PROJECT_PROC_ROOT/$SRC_ROOT/epoc32/build"
export SBS_SHELL="/bin/bash"
export SBS_GNUMAKE38="/usr/bin/make"
export SBS_GNUCPP="/usr/bin/cpp"
export SBS_GNUSED="/bin/sed"
export LC_ALL=C
export LANG=C
export GCC_COLORS=
export PATH="$PROJECT_PROC_ROOT/$TOOLCHAIN_REL/arm-none-symbianelf/bin:$PROJECT_PROC_ROOT/$TOOLCHAIN_REL/bin:$SBS_HOME/bin:$PATH"

BUILD_LOG="$BUILD_LOG_DIR/n8_bsp_build.log"
printf 'N8 BSP build — single DLL (ASSP+Variant)\n' | tee "$BUILD_LOG"

bash "$SBS_HOME/bin/sbs" \
    -b "$PROJECT_PROC_ROOT/$BSP_REL/bld.inf" \
    -c armv5_udeb_gcce4_6_3 \
    -e make_no_talon \
    --toolcheck=off \
    -j 1 \
    -k \
    "$@" 2>&1 | tee -a "$BUILD_LOG"

echo
echo "=== N8 BSP Build Results ==="
DLL="$SRC_ROOT/epoc32/release/armv5/udeb/_n8rm596_kan8rm596.dll"
if [ -f "$DLL" ]; then
    ls -la "$DLL"
    echo "BUILD OK"
else
    echo "MISSING: $DLL"
    echo "BUILD FAILED"
fi
