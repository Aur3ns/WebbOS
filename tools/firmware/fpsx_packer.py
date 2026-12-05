#!/usr/bin/env python3
"""Repack a modified Nokia BB5 FPSX file with correct CRC32.

Usage:
  fpsx_packer.py <input.fpsx> <output.fpsx>              — recalculate CRC32
  fpsx_packer.py <input.fpsx> <output.fpsx> --patch <offset> <file>  — inject binary at offset, recalc CRC
  fpsx_packer.py <input.fpsx> <output.fpsx> --replace-rom <rom.bin>  — replace EPOCARM5ROM section

The CRC32 is standard zlib.crc32, same as Nokia VPL convention.
"""

import sys
import zlib
import struct
import shutil
from pathlib import Path


def compute_crc32(data):
    return zlib.crc32(data) & 0xFFFFFFFF


def find_epocarm5rom(data):
    idx = data.find(b'EPOCARM5ROM')
    if idx < 0:
        return None, None
    # ROM size is in TRomHeader at epoc_offset + ~0x180 + 0x18
    # Search for iRomBase 0x80000000
    for off in range(0x140, 0x300, 4):
        if idx + off + 4 > len(data):
            break
        val = struct.unpack_from('<I', data, idx + off)[0]
        if val == 0x80000000:
            rom_size_off = idx + off + 4  # iRomSize is right after iRomBase
            rom_size = struct.unpack_from('<I', data, rom_size_off)[0]
            return idx, rom_size
    return idx, None


def main():
    args = sys.argv[1:]
    if len(args) < 2:
        print(__doc__)
        sys.exit(1)

    input_path = Path(args[0])
    output_path = Path(args[1])

    data = bytearray(input_path.read_bytes())
    original_crc = compute_crc32(bytes(data))
    print(f"Input:  {input_path.name} ({len(data):,} bytes)")
    print(f"Original CRC32: {original_crc:08x}")

    if '--patch' in args:
        idx = args.index('--patch')
        offset = int(args[idx + 1], 0)
        patch_file = Path(args[idx + 2])
        patch_data = patch_file.read_bytes()
        if offset + len(patch_data) > len(data):
            print(f"ERROR: patch exceeds file size (offset {hex(offset)} + {len(patch_data)} > {len(data)})")
            sys.exit(1)
        data[offset:offset + len(patch_data)] = patch_data
        print(f"Patched {len(patch_data):,} bytes at offset {hex(offset)}")

    elif '--replace-rom' in args:
        idx = args.index('--replace-rom')
        rom_file = Path(args[idx + 1])
        rom_data = rom_file.read_bytes()
        epoc_offset, rom_size = find_epocarm5rom(data)
        if epoc_offset is None:
            print("ERROR: EPOCARM5ROM not found in input")
            sys.exit(1)
        if rom_size is None:
            print(f"WARNING: could not determine ROM size, using patch file size")
            rom_size = len(rom_data)
        print(f"EPOCARM5ROM at: {hex(epoc_offset)}")
        print(f"ROM size field: {hex(rom_size)} ({rom_size:,} bytes)")
        print(f"Replacement:    {len(rom_data):,} bytes")
        if len(rom_data) > rom_size:
            print(f"ERROR: replacement ROM ({len(rom_data)}) larger than slot ({rom_size})")
            sys.exit(1)
        # Pad with 0xFF if smaller
        padded = rom_data + b'\xff' * (rom_size - len(rom_data))
        data[epoc_offset:epoc_offset + rom_size] = padded
        print(f"Replaced ROM at {hex(epoc_offset)}, {len(rom_data):,} bytes + {rom_size - len(rom_data):,} padding")

    new_crc = compute_crc32(bytes(data))
    output_path.write_bytes(bytes(data))
    print(f"\nOutput: {output_path.name} ({len(data):,} bytes)")
    print(f"New CRC32: {new_crc:08x}")

    if new_crc != original_crc:
        print(f"CRC changed: {original_crc:08x} -> {new_crc:08x}")
    else:
        print("CRC unchanged (no modifications or identical content)")


if __name__ == '__main__':
    main()
