#!/usr/bin/env bash
set -euo pipefail

SRC_ROOT="Kernel-Corpus/src"
SBS_HOME_REL="Symbian-Collection/work/reconstructed_kernel/sftools/dev/build/sbsv2/raptor"
TOOLCHAIN_REL="Tools/toolchains/arm-2012.03"
BUILD_LOG_DIR="Build-Logs/syborg"
BUILD_LOG="$BUILD_LOG_DIR/syborg_observe_build.log"

if [ ! -f "$SRC_ROOT/sf/adapt/Qemu/baseport/syborg/bld.inf" ]; then
	printf 'Run from Projet Webb root.\n' >&2
	exit 2
fi

mkdir -p "$BUILD_LOG_DIR"

if ! Tools/kernel/syborg_observe_preflight.sh; then
	printf '\nPreflight failed; build not started.\n' >&2
	exit 1
fi

Tools/kernel/ensure_ksrt_rtti.sh
Tools/kernel/ensure_libgcc_aeabi_exports.sh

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

printf 'Starting Syborg observe build\n' | tee "$BUILD_LOG"
printf 'EPOCROOT=%s\n' "$EPOCROOT" | tee -a "$BUILD_LOG"
printf 'SBS_HOME=%s\n' "$SBS_HOME" | tee -a "$BUILD_LOG"
printf 'TOOLCHAIN=%s\n' "$TOOLCHAIN_REL" | tee -a "$BUILD_LOG"
printf 'SBS_SHELL=%s\n' "$SBS_SHELL" | tee -a "$BUILD_LOG"
printf 'SBS_BUILD_DIR=%s\n' "$SBS_BUILD_DIR" | tee -a "$BUILD_LOG"

bash "$SBS_HOME/bin/sbs" \
	-b "$EPOCROOT/sf/adapt/Qemu/baseport/syborg/bld.inf" \
	-c armv5_udeb_gcce4_6_3 \
	-e make_no_talon \
	--toolcheck=off \
	-j 1 \
	-k \
	"$@" 2>&1 | tee -a "$BUILD_LOG"
