#!/usr/bin/env bash
set -euo pipefail

SRC_ROOT="Kernel-Corpus/src"
TOOLCHAIN_REL="Tools/toolchains/arm-2012.03"
SOURCE="$SRC_ROOT/sf/os/kernelhwsrv/kernel/eka/compsupp/rvct/krtti.cpp"
OBJECT_DIR="$SRC_ROOT/epoc32/build/webb"
OBJECT="$OBJECT_DIR/krtti.o"

if [ ! -f "$SOURCE" ]; then
	printf 'Missing RTTI source: %s\n' "$SOURCE" >&2
	exit 2
fi

mkdir -p "$OBJECT_DIR"

GXX="$TOOLCHAIN_REL/bin/arm-none-symbianelf-g++"
AR="$TOOLCHAIN_REL/bin/arm-none-symbianelf-ar"
NM="$TOOLCHAIN_REL/bin/arm-none-symbianelf-nm"

"$GXX" \
	-c "$SOURCE" \
	-o "$OBJECT" \
	-march=armv5t \
	-marm \
	-mthumb-interwork \
	-msoft-float \
	-O2 \
	-fno-builtin \
	-fno-exceptions \
	-fno-use-cxa-atexit \
	-fno-threadsafe-statics \
	-fno-unwind-tables \
	-fno-asynchronous-unwind-tables

if "$NM" -u "$OBJECT" | grep -E '(__gxx_personality|_Unwind|malloc|free|abort)' >/dev/null; then
	printf 'RTTI object pulls unsafe runtime symbols:\n' >&2
	"$NM" -u "$OBJECT" >&2
	exit 1
fi

for variant in udeb urel; do
	lib="$SRC_ROOT/epoc32/release/armv5/$variant/ksrt3_1.lib"
	if [ -f "$lib" ]; then
		"$AR" d "$lib" krtti.o >/dev/null 2>&1 || true
		"$AR" r "$lib" "$OBJECT" >/dev/null
		printf 'Updated %s with krtti.o\n' "$lib"
	fi
done
