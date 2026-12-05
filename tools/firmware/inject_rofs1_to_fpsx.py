#!/usr/bin/env python3
"""
Inject modified rofs1.bin back into CORE FPSX.

rofs1.bin = FPSX[rofs1_offset:] where rofs1_offset is auto-detected via the
fpsx_toolkit extract-partition logic (first ROFx signature in the FPSX).
This script replaces that region, recalculates FPSX CRC32, and updates VPL.
"""

import struct
import sys
import zlib
import re
from pathlib import Path


def compute_crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def find_rofs1_offset(fpsx: bytes) -> int:
    """Find the offset where rofs1.bin region starts (first ROFx signature)."""
    idx = fpsx.find(b'ROFx')
    if idx < 0:
        return -1
    return idx


def find_rofs_magic(data: bytes, start: int = 0) -> int:
    """Find the real ROFS header (magic 'ROFS' with valid hdr_size=48, fmt=0x0200)."""
    idx = start
    while True:
        idx = data.find(b'ROFS', idx)
        if idx < 0:
            return -1
        if idx + 48 <= len(data):
            hdr_size = data[idx + 4]
            fmt = struct.unpack_from('<H', data, idx + 6)[0]
            img_size = struct.unpack_from('<I', data, idx + 36)[0]
            if hdr_size == 48 and fmt == 0x0200 and 0 < img_size < len(data):
                return idx
        idx += 4


def main():
    if len(sys.argv) < 4:
        print("Usage: inject_rofs1_to_fpsx.py <input.fpsx> <rofs1_webb.bin> <output.fpsx> [--update-vpl <vpl>]")
        sys.exit(1)

    fpsx_path = Path(sys.argv[1])
    rofs1_path = Path(sys.argv[2])
    output_path = Path(sys.argv[3])

    vpl_path = None
    if '--update-vpl' in sys.argv:
        vpl_idx = sys.argv.index('--update-vpl')
        vpl_path = Path(sys.argv[vpl_idx + 1])

    fpsx = bytearray(fpsx_path.read_bytes())
    rofs1 = rofs1_path.read_bytes()

    rofs1_offset = find_rofs1_offset(bytes(fpsx))
    if rofs1_offset < 0:
        print("ERROR: ROFx signature not found in FPSX")
        sys.exit(1)
    print(f"ROFS1 region offset: 0x{rofs1_offset:08x} (auto-detected)")

    expected_size = len(fpsx) - rofs1_offset
    if len(rofs1) != expected_size:
        print(f"ERROR: rofs1.bin size {len(rofs1):,} != expected {expected_size:,}")
        print(f"  FPSX size: {len(fpsx):,}, offset: 0x{rofs1_offset:x}")
        sys.exit(1)

    old_crc = compute_crc32(bytes(fpsx))

    fpsx[rofs1_offset:] = rofs1

    # Verify ROFS magic in the spliced result
    rofs_abs = find_rofs_magic(bytes(fpsx), rofs1_offset)
    if rofs_abs >= 0:
        img_size = struct.unpack_from('<I', fpsx, rofs_abs + 36)[0]
        print(f"ROFS1 header verified at FPSX offset 0x{rofs_abs:08x}")
        print(f"  imgSize: {img_size:,}")
    else:
        print("WARNING: no valid ROFS header found after splice")

    new_crc = compute_crc32(bytes(fpsx))

    output_path.write_bytes(bytes(fpsx))
    print(f"\nOutput: {output_path} ({len(fpsx):,} bytes)")
    print(f"  Old CRC32: {old_crc:08x}")
    print(f"  New CRC32: {new_crc:08x}")

    if vpl_path:
        if vpl_path.exists():
            vpl = vpl_path.read_text()
        else:
            e2_vpl = Path('Build-Artifacts/n8-firmware/RM596_webb_e2.vpl')
            if e2_vpl.exists():
                vpl = e2_vpl.read_text()
            else:
                print("WARNING: no VPL template found")
                vpl = ""

        if vpl:
            old_crc_str = f"{old_crc:08x}"
            new_crc_str = f"{new_crc:08x}"
            # Replace only the CORE FPSX CRC (inside the <File> block that contains our filename)
            core_name = fpsx_path.name
            pattern = re.compile(
                r'(<File>\s*<Name>[^<]*' + re.escape(core_name) + r'.*?<Crc>)' +
                re.escape(old_crc_str) +
                r'(</Crc>)',
                re.DOTALL
            )
            new_vpl, count = pattern.subn(r'\g<1>' + new_crc_str + r'\2', vpl)
            if count > 0:
                vpl_path.write_text(new_vpl)
                print(f"  VPL updated: {old_crc_str} → {new_crc_str} ({count} replacement)")
            elif old_crc_str in vpl:
                # Fallback: targeted single replacement
                vpl = vpl.replace(old_crc_str, new_crc_str, 1)
                vpl_path.write_text(vpl)
                print(f"  VPL updated (fallback): {old_crc_str} → {new_crc_str}")
            else:
                print(f"  WARNING: old CRC {old_crc_str} not found in VPL")

    print("\nROFS1 injection complete.")


if __name__ == '__main__':
    main()
