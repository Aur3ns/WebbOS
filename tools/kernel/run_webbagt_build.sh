#!/usr/bin/env bash
set -euo pipefail

SRC_ROOT="Kernel-Corpus/src"
SBS_HOME_REL="Symbian-Collection/work/reconstructed_kernel/sftools/dev/build/sbsv2/raptor"
TOOLCHAIN_REL="Tools/toolchains/arm-2012.03"
BUILD_LOG_DIR="Build-Logs/syborg"
BUILD_LOG="$BUILD_LOG_DIR/webbagt_build.log"

mkdir -p "$BUILD_LOG_DIR"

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

bash "$SBS_HOME/bin/sbs" \
	-b "$EPOCROOT/sf/adapt/webb/webbagt/group/bld.inf" \
	-c armv5_udeb_gcce4_6_3 \
	-e make_no_talon \
	--toolcheck=off \
	-j 1 \
	-k \
	"$@" 2>&1 | tee "$BUILD_LOG"
