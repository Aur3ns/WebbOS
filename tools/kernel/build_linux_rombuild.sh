#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC_ROOT="$ROOT/Symbian-Collection/work/reconstructed_kernel/sftools/dev/build/imgtools"
ROMTOOLS="$SRC_ROOT/romtools/rombuild"
IMGLIB="$SRC_ROOT/imglib"
OUT_DIR="$ROOT/Tools/romtools/linux"
BUILD_DIR="$ROOT/Build-Work/romtools/rombuild-linux"
BITS="${WEBB_ROMBUILD_BITS:-32}"

mkdir -p "$OUT_DIR" "$BUILD_DIR"

sources=(
  "$ROMTOOLS/r_dir.cpp"
  "$ROMTOOLS/r_header.cpp"
  "$ROMTOOLS/r_obey.cpp"
  "$ROMTOOLS/r_srec.cpp"
  "$ROMTOOLS/r_rom.cpp"
  "$ROMTOOLS/rombuild.cpp"
  "$ROMTOOLS/r_build.cpp"
  "$ROMTOOLS/r_collapse.cpp"
  "$ROMTOOLS/r_global.cpp"
  "$ROMTOOLS/r_areaset.cpp"
  "$ROMTOOLS/r_coreimage.cpp"
  "$ROMTOOLS/r_coreimagereader.cpp"
  "$IMGLIB/symbolutil/symbolgenerator.cpp"
  "$IMGLIB/symbolutil/symbolprocessunit.cpp"
  "$IMGLIB/symbolutil/bsymutil.cpp"
  "$IMGLIB/symbolutil/loggingexception.cpp"
  "$IMGLIB/symbolutil/logparser.cpp"
  "$IMGLIB/e32uid/e32uid.cpp"
  "$IMGLIB/host/h_file.cpp"
  "$IMGLIB/host/h_mem.cpp"
  "$IMGLIB/host/h_utl.cpp"
  "$IMGLIB/host/utf16string.cpp"
  "$IMGLIB/e32image/e32image.cpp"
  "$IMGLIB/e32image/deflate/decode.cpp"
  "$IMGLIB/e32image/deflate/encode.cpp"
  "$IMGLIB/e32image/deflate/deflate.cpp"
  "$IMGLIB/e32image/deflate/inflate.cpp"
  "$IMGLIB/e32image/deflate/panic.cpp"
  "$IMGLIB/e32image/deflate/compress.cpp"
  "$IMGLIB/compress/byte_pair.cpp"
  "$IMGLIB/compress/pagedcompress.cpp"
  "$IMGLIB/patchdataprocessor/source/patchdataprocessor.cpp"
  "$IMGLIB/parameterfileprocessor/source/parameterfileprocessor.cpp"
  "$IMGLIB/memmap/source/memmap.cpp"
  "$IMGLIB/memmap/source/memmaputils.cpp"
  "$IMGLIB/uniconv/source/uniconv.cpp"
)

common_flags=(
  -std=gnu++98 -O2 -pthread -fpermissive
  -D__LINUX__ -D__TOOLS2__ -D__TOOLS__ -D__SYMBIAN32__
  -D__SUPPORT_CPP_EXCEPTIONS__ -D_STLP_LITTLE_ENDIAN -D__EXE__ -DEKA2
  -DBOOST_HAS_THREADS -DBOOST_HAS_PTHREADS -DBOOST_THREAD_POSIX
  -D__PRODUCT_INCLUDE__=\"Symbian_OS.hrh\"
  -include "$OUT_DIR/rombuild_preinclude.h"
  -I"$ROMTOOLS"
  -I"$IMGLIB/inc"
  -I"$IMGLIB/compress"
  -I"$IMGLIB/symbolutil"
  -I"$IMGLIB/patchdataprocessor/include"
  -I"$IMGLIB/parameterfileprocessor/include"
  -I"$IMGLIB/uniconv/include"
  -I"$IMGLIB/memmap/include"
  -I"$IMGLIB/boostlibrary"
  -I"$ROOT/Kernel-Corpus/src/epoc32/include"
  -I"$ROOT/Kernel-Corpus/src/epoc32/include/variant"
  -I"$ROOT/Kernel-Corpus/src/epoc32/include/platform"
)

if [ "$BITS" = "32" ]; then
  target="$OUT_DIR/rombuild"
  arch_flags=(-m32)
  link_libs=(
    "$IMGLIB/boostlibrary/binary/linux/libboost_thread-1.39.a"
    "$IMGLIB/boostlibrary/binary/linux/libboost_regex-1.39.a"
  )
elif [ "$BITS" = "64" ]; then
  target="$OUT_DIR/rombuild64"
  arch_flags=()
  link_libs=(-lboost_thread -lboost_regex -lboost_system)
else
  echo "WEBB_ROMBUILD_BITS must be 32 or 64" >&2
  exit 2
fi

g++ "${arch_flags[@]}" "${common_flags[@]}" \
  "${sources[@]}" \
  "${link_libs[@]}" \
  -o "$target"

"$target" -? >/dev/null || true
echo "$target"
