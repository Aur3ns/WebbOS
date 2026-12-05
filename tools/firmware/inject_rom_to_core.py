#!/usr/bin/env python3
"""
Inject a new ROM image into the SOS+CORE partition of the FPSX.

The SOS+CORE partition format:
  0x000-0x0FF: BB5 wrapper (EPOCARM5ROM marker + metadata)
  0x100+:      Symbian ROM image

This tool:
1. Reads the extracted SOS+CORE partition
2. Replaces the ROM content (after BB5 wrapper) with our new ROM
3. Pads to original size with 0xFF (erased NAND pattern)
4. Updates the ROM size field in the BB5 wrapper
5. Writes the new SOS+CORE partition

The FPSX CRC32 must be recalculated separately with fpsx_toolkit.py.
"""

import struct, sys, os, hashlib, zlib

def main():
    if len(sys.argv) < 3:
        print(f"Usage: {sys.argv[0]} <sos_core.bin> <new_rom.img> [output.bin]")
        sys.exit(1)

    sos_core_path = sys.argv[1]
    new_rom_path = sys.argv[2]
    out_path = sys.argv[3] if len(sys.argv) > 3 else sos_core_path.replace(".bin", "_webb.bin")

    with open(sos_core_path, "rb") as f:
        original = f.read()

    with open(new_rom_path, "rb") as f:
        new_rom = f.read()

    orig_size = len(original)
    bb5_wrapper_size = 0x100
    orig_rom_size = orig_size - bb5_wrapper_size

    print(f"Original SOS+CORE: {orig_size:,} bytes")
    print(f"  BB5 wrapper: {bb5_wrapper_size} bytes")
    print(f"  ROM area: {orig_rom_size:,} bytes")
    print(f"New ROM image: {len(new_rom):,} bytes")

    if len(new_rom) > orig_rom_size:
        print(f"ERROR: new ROM ({len(new_rom):,}) exceeds partition ROM area ({orig_rom_size:,})")
        sys.exit(1)

    # Build new SOS+CORE
    # 1. Keep BB5 wrapper
    bb5 = bytearray(original[:bb5_wrapper_size])

    # 2. Update ROM size in BB5 wrapper
    # The size field is at offset 0x1C (little-endian 32-bit)
    # Original value should be the original ROM size
    old_rom_size_field = struct.unpack_from('<I', bb5, 0x1C)[0]
    print(f"  BB5 ROM size field: 0x{old_rom_size_field:08x} ({old_rom_size_field:,})")

    # We keep the TOTAL partition size the same (pad with 0xFF)
    # But update the actual ROM content size
    # Actually, keep the size field as the FULL partition - the NOLO expects it
    # The ROM's internal iRomSize field tells the kernel its real size

    # 3. New ROM + padding
    padding_size = orig_rom_size - len(new_rom)
    padded_rom = new_rom + (b'\xFF' * padding_size)

    print(f"  Padding: {padding_size:,} bytes of 0xFF")

    # 4. Assemble
    result = bytes(bb5) + padded_rom

    assert len(result) == orig_size, f"Size mismatch: {len(result)} != {orig_size}"

    # 5. Write
    with open(out_path, "wb") as f:
        f.write(result)

    # 6. Verification
    result_crc = zlib.crc32(result) & 0xFFFFFFFF
    result_sha = hashlib.sha256(result).hexdigest()[:16]

    print(f"\nOutput: {out_path}")
    print(f"  Size: {len(result):,} bytes (matches original)")
    print(f"  CRC32: {result_crc:08x}")
    print(f"  SHA-256: {result_sha}...")

    # Verify new ROM is readable at offset 0x100
    vec0 = struct.unpack_from('<I', result, bb5_wrapper_size)[0]
    iRomBase = struct.unpack_from('<I', result, bb5_wrapper_size + 0x8C)[0]
    iRomSize = struct.unpack_from('<I', result, bb5_wrapper_size + 0x90)[0]
    print(f"\n  ROM verification:")
    print(f"    Reset vector: 0x{vec0:08x} {'OK' if (vec0 >> 24) == 0xEA else 'UNEXPECTED'}")
    print(f"    iRomBase: 0x{iRomBase:08x} {'OK' if iRomBase == 0x80000000 else 'UNEXPECTED'}")
    print(f"    iRomSize: 0x{iRomSize:08x} ({iRomSize:,})")

    print("\nSOS+CORE injection DONE")
    print("Next: use fpsx_toolkit.py to replace this partition in the FPSX and recalculate CRC32")

if __name__ == "__main__":
    main()
