#!/usr/bin/env bash
set -euo pipefail

TOOLCHAIN_REL="Tools/toolchains/arm-2012.03"
LIBGCC="$TOOLCHAIN_REL/lib/gcc/arm-none-symbianelf/4.6.3/libgcc.a"
PATCHER="Tools/kernel/patch_elf_symbol_visibility.py"
WORK_DIR="Kernel-Corpus/src/epoc32/build/webb/libgcc-aeabi"

if [ ! -f "$LIBGCC" ]; then
	printf 'Missing libgcc archive: %s\n' "$LIBGCC" >&2
	exit 2
fi

if [ ! -f "$PATCHER" ]; then
	printf 'Missing ELF patcher: %s\n' "$PATCHER" >&2
	exit 2
fi

AR="$TOOLCHAIN_REL/bin/arm-none-symbianelf-ar"
RANLIB="$TOOLCHAIN_REL/bin/arm-none-symbianelf-ranlib"
READELF="$TOOLCHAIN_REL/bin/arm-none-symbianelf-readelf"
BACKUP="$LIBGCC.webb-original"

if [ ! -f "$BACKUP" ]; then
	cp "$LIBGCC" "$BACKUP"
	printf 'Backed up original libgcc to %s\n' "$BACKUP"
fi

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

patch_member() {
	local member="$1"
	shift
	(
		cd "$WORK_DIR"
		"$OLDPWD/$AR" x "$OLDPWD/$LIBGCC" "$member"
		"$OLDPWD/$PATCHER" "$member" "$@"
		"$OLDPWD/$AR" r "$OLDPWD/$LIBGCC" "$member" >/dev/null
	)
}

patch_member _divsi3.o __aeabi_idivmod
patch_member _udivsi3.o __aeabi_uidivmod
patch_member _aeabi_ldivmod.o __aeabi_ldivmod
patch_member _aeabi_uldivmod.o __aeabi_uldivmod
patch_member _lshrdi3.o __aeabi_llsr
patch_member _ashrdi3.o __aeabi_lasr
patch_member _ashldi3.o __aeabi_llsl
patch_member _muldi3.o __aeabi_lmul
patch_member _aeabi_lcmp.o __aeabi_lcmp
patch_member _aeabi_ulcmp.o __aeabi_ulcmp
patch_member eabi-memcpy.o __aeabi_memcpy __aeabi_memcpy4 __aeabi_memcpy8 __aeabi_memmove __aeabi_memmove4 __aeabi_memmove8
patch_member unaligned-funcs.o __aeabi_uread4 __aeabi_uread8 __aeabi_uwrite4 __aeabi_uwrite8

"$RANLIB" "$LIBGCC"

"$AR" p "$LIBGCC" _divsi3.o > "$WORK_DIR/_divsi3.verify.o"
if ! "$READELF" -s "$WORK_DIR/_divsi3.verify.o" | grep -q 'GLOBAL DEFAULT.*__aeabi_idivmod'; then
	printf 'libgcc visibility verification failed for __aeabi_idivmod\n' >&2
	exit 1
fi

printf 'libgcc EABI export visibility ready\n'
