#!/usr/bin/env bash
set -u

ROOT_MARKER="Kernel-Corpus/src/sf/adapt/Qemu/baseport/syborg/bld.inf"
SRC_ROOT="Kernel-Corpus/src"
SBS_HOME_REL="Symbian-Collection/work/reconstructed_kernel/sftools/dev/build/sbsv2/raptor"
TOOLCHAIN_REL="Tools/toolchains/arm-2012.03"
QEMU_PORT="$SRC_ROOT/sf/adapt/Qemu/baseport/syborg"
KERNEL_ROOT="$SRC_ROOT/sf/os/kernelhwsrv/kernel/eka"

failures=0
warnings=0

pass() {
	printf '[OK] %s\n' "$1"
}

warn() {
	warnings=$((warnings + 1))
	printf '[WARN] %s\n' "$1"
}

fail() {
	failures=$((failures + 1))
	printf '[FAIL] %s\n' "$1"
}

check_file() {
	if [ -f "$1" ]; then
		pass "$2"
	else
		fail "$2 ($1 missing)"
	fi
}

check_dir() {
	if [ -d "$1" ]; then
		pass "$2"
	else
		fail "$2 ($1 missing)"
	fi
}

printf 'Projet Webb Syborg observe preflight\n'
printf 'cwd=%s\n\n' "$PWD"

if [ -f "$ROOT_MARKER" ]; then
	pass "running from Projet Webb root"
else
	fail "run this script from Projet Webb root"
fi

case "$PWD" in
	*" "*)
		warn "current absolute path contains spaces; old Symbian tools must be called with relative paths"
		;;
	*)
		pass "current absolute path has no spaces"
		;;
esac

check_dir "$SRC_ROOT" "active source tree present"
check_dir "$SBS_HOME_REL" "SBSv2/Raptor source present"
check_file "$SBS_HOME_REL/bin/sbs" "Raptor sbs launcher present"
check_file "$SBS_HOME_REL/bin/gethost.sh" "Raptor host detector present"
check_file "$QEMU_PORT/bld.inf" "Syborg bld.inf present"
check_file "$QEMU_PORT/variant.mmh" "Syborg variant present"
check_file "$KERNEL_ROOT/include/kernel/webb_trace.h" "Webb trace header present"
check_file "$KERNEL_ROOT/kernel/ekern.mmp" "ekern.mmp present"
check_file "$SRC_ROOT/epoc32/sbs_config/s60_sbs_config.xml" "SBS user config present"

if grep -q 'WEBB_KERNEL_OBSERVE' "$KERNEL_ROOT/kernel/ekern.mmp"; then
	pass "ekern.mmp has WEBB_KERNEL_OBSERVE switch"
else
	fail "ekern.mmp has no WEBB_KERNEL_OBSERVE switch"
fi

if grep -q '#define MM_MULTIPLE' "$QEMU_PORT/variant.mmh"; then
	pass "Syborg currently uses MM_MULTIPLE"
else
	warn "Syborg memory model is not MM_MULTIPLE; re-check mchunk coverage"
fi

if [ -f "$SRC_ROOT/epoc32/sbs_config/s60_sbs_config.xml" ] && grep -q 'gcce4_6_3' "$SRC_ROOT/epoc32/sbs_config/s60_sbs_config.xml"; then
	pass "SBS user config has local GCCE 4.6.3 variant"
else
	fail "SBS user config has no local GCCE 4.6.3 variant"
fi

host_dir=""
if [ -f "$SBS_HOME_REL/bin/gethost.sh" ]; then
	host_dir="$(SBS_HOME="$SBS_HOME_REL" bash "$SBS_HOME_REL/bin/gethost.sh" -d 2>/dev/null || true)"
fi

if [ -d "$SRC_ROOT/epoc32" ]; then
	pass "epoc32 tree present"
else
	fail "epoc32 tree absent; exports/tools/ROM build cannot run yet"
fi

if [ -n "$host_dir" ] && [ -x "$SBS_HOME_REL/$host_dir/python27/bin/python" ]; then
	pass "local Raptor Python 2 wrapper present"
elif command -v python2 >/dev/null 2>&1; then
	pass "python2 available in PATH"
elif command -v python >/dev/null 2>&1; then
	pass "python available in PATH"
else
	fail "python2/python absent; historical Raptor expects Python 2.x"
fi

if [ -n "$host_dir" ]; then
	printf '[INFO] Raptor detected host dir: %s\n' "$host_dir"
	if [ -d "$SBS_HOME_REL/$host_dir" ]; then
		pass "Raptor host utilities present"
	else
		fail "Raptor host utilities absent for detected host"
	fi
else
	fail "Raptor host detection produced no result"
fi

if command -v bash >/dev/null 2>&1; then
	pass "host bash available for SBS_SHELL override"
else
	fail "host bash absent"
fi

if [ -x "$TOOLCHAIN_REL/bin/arm-none-symbianelf-g++" ]; then
	pass "local GCCE compiler present"
elif command -v arm-none-symbianelf-g++ >/dev/null 2>&1; then
	pass "GCCE compiler available in PATH"
else
	fail "GCCE compiler absent; expected local $TOOLCHAIN_REL or PATH"
fi

if [ -d "$TOOLCHAIN_REL" ]; then
	pass "local GCCE toolchain directory present"
elif find Symbian-Collection/work/reconstructed_kernel/sftools/dev -maxdepth 5 -type f -name 'arm-none-symbianelf-*.exe' | grep -q .; then
	warn "GCCE Windows installers are archived locally, but not installed as Linux compiler binaries"
else
	warn "no local GCCE toolchain found in expected paths"
fi

printf '\nSummary: failures=%d warnings=%d\n' "$failures" "$warnings"
if [ "$failures" -ne 0 ]; then
	exit 1
fi

exit 0
