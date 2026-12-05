#!/usr/bin/env python3
"""Parse Nokia BB5 FPSX firmware files — extract TOC NAND partition map and verify CRC32."""

import struct
import sys
import zlib
import json
import hashlib
from pathlib import Path

FPSX_MAGIC = b'\xb2\x00\x00\x02'
TOC_SENTINEL = b'\xff' * 12

def parse_header(data):
    """Parse Elf2flash header at offset 0."""
    info = {}
    info['magic'] = data[:4].hex()
    # Elf2flash version string is around offset 0x20
    # Find "Elf2flash" in first 256 bytes
    idx = data[:256].find(b'Elf2flash')
    if idx >= 0:
        end = data.index(b'\x0a', idx) if b'\x0a' in data[idx:idx+32] else idx+20
        info['elf2flash_version'] = data[idx:end].decode('ascii', errors='replace').strip()
    # Find "CMT PI"
    idx = data[:256].find(b'CMT PI')
    if idx >= 0:
        end = data.index(0, idx) if 0 in data[idx:idx+16].replace(b'\x00', b'', 0) else idx+10
        info['cmt_pi'] = data[idx:idx+10].decode('ascii', errors='replace').strip().rstrip('\x00')
    # Find "BB5"
    idx = data[:256].find(b'BB5')
    if idx >= 0:
        info['platform'] = 'BB5'
    # Find "XSR"
    idx = data[:256].find(b'XSR')
    if idx >= 0:
        end = data.index(0, idx+4) if 0 in data[idx+4:idx+16] else idx+10
        info['xsr_version'] = data[idx:end].decode('ascii', errors='replace').strip().rstrip('\x00')
    return info


def find_toc_nand(data):
    """Find TOC NAND by searching for 'RAP3NAND' marker."""
    # RAP3NAND is the first partition, search in first 16KB
    idx = data[:0x4000].find(b'RAP3NAND')
    if idx < 0:
        return None
    # Walk back to find the start of the TOC entry
    # Each entry has 7 bytes prefix before the name
    return idx - 7


def parse_toc_entry(data, offset):
    """Parse one TOC NAND entry at given offset.

    Entry format (observed, 32 bytes):
      [0:4]   - flags/padding (little-endian)
      [4:7]   - flags2
      [7:19]  - name (12 bytes, null-padded ASCII)
      [19:23] - start block (little-endian uint32) — multiply by block size
      [23:27] - size in blocks (little-endian uint32)
      [27:32] - flags3/padding

    Total: 32 bytes per entry.
    """
    if offset + 32 > len(data):
        return None

    entry_raw = data[offset:offset+32]

    # Check for end sentinel (all 0xFF)
    if entry_raw[7:19] == TOC_SENTINEL:
        return None

    name_raw = entry_raw[7:19]
    # Find null terminator
    null_idx = name_raw.find(b'\x00')
    if null_idx >= 0:
        name = name_raw[:null_idx].decode('ascii', errors='replace')
    else:
        name = name_raw.decode('ascii', errors='replace')

    if not name or not name[0].isalpha():
        return None

    flags_prefix = entry_raw[:7]
    start_block = struct.unpack_from('<I', entry_raw, 19)[0]
    size_blocks = struct.unpack_from('<I', entry_raw, 23)[0]
    flags_suffix = entry_raw[27:32]

    return {
        'name': name,
        'start_block': start_block,
        'size_blocks': size_blocks,
        'flags_prefix': flags_prefix.hex(),
        'flags_suffix': flags_suffix.hex(),
        'raw_hex': entry_raw.hex(),
        'toc_offset': hex(offset),
    }


def parse_toc(data, toc_start):
    """Parse all TOC NAND entries starting at toc_start."""
    entries = []
    offset = toc_start
    max_entries = 50  # safety limit

    for _ in range(max_entries):
        entry = parse_toc_entry(data, offset)
        if entry is None:
            break
        entries.append(entry)
        offset += 32

    return entries


def find_partition_data(data, entries):
    """Try to locate actual data offsets for known partitions by searching for signatures."""
    results = {}

    # SOS+CORE: contains EPOCARM5ROM header
    epoc_magic = b'EPOCARM5ROM'
    idx = data.find(epoc_magic)
    if idx >= 0:
        results['SOS+CORE_data_offset'] = hex(idx)
        results['SOS+CORE_epoc_header'] = data[idx:idx+64].hex()

    # ROFS1: ROFS magic is "ROFx" (0x78464F52)
    rofs_magic = b'ROFx'
    idx = data.find(rofs_magic)
    if idx >= 0:
        results['first_ROFx_offset'] = hex(idx)

    # Count all ROFx occurrences
    rofs_offsets = []
    search_from = 0
    while True:
        idx = data.find(rofs_magic, search_from)
        if idx < 0:
            break
        rofs_offsets.append(hex(idx))
        search_from = idx + 4
    results['all_ROFx_offsets'] = rofs_offsets

    return results


def compute_crc32(filepath):
    """Compute CRC32 of entire file, matching Nokia VPL convention."""
    crc = 0
    with open(filepath, 'rb') as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            crc = zlib.crc32(chunk, crc)
    return crc & 0xFFFFFFFF


def compute_sha256(filepath):
    """Compute SHA-256 of entire file."""
    h = hashlib.sha256()
    with open(filepath, 'rb') as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def search_nalo(data, limit=0x100000):
    """Search for NALO markers in first `limit` bytes."""
    nalo_offsets = []
    search_from = 0
    scan = data[:min(limit, len(data))]
    while True:
        idx = scan.find(b'NALO', search_from)
        if idx < 0:
            break
        nalo_offsets.append(hex(idx))
        search_from = idx + 4
    return nalo_offsets


def main():
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <fpsx_file> [--crc-only] [--json]")
        sys.exit(1)

    filepath = Path(sys.argv[1])
    crc_only = '--crc-only' in sys.argv
    json_out = '--json' in sys.argv

    if not filepath.exists():
        print(f"File not found: {filepath}")
        sys.exit(1)

    file_size = filepath.stat().st_size

    if crc_only:
        crc = compute_crc32(filepath)
        print(f"CRC32: {crc:08x}")
        return

    print(f"=== FPSX Parser — {filepath.name} ===")
    print(f"File size: {file_size:,} bytes ({file_size / (1024*1024):.1f} MB)")
    print()

    # Read entire file
    with open(filepath, 'rb') as f:
        data = f.read()

    # Parse header
    header = parse_header(data)
    print("--- Header ---")
    for k, v in header.items():
        print(f"  {k}: {v}")
    print()

    # CRC32
    print("--- CRC32 ---")
    crc = zlib.crc32(data) & 0xFFFFFFFF
    print(f"  Computed: {crc:08x}")
    print(f"  Expected: 54996cc0 (from VPL)")
    print(f"  Match: {'YES' if crc == 0x54996cc0 else 'NO'}")
    print()

    # SHA-256
    sha = hashlib.sha256(data).hexdigest()
    print(f"--- SHA-256 ---")
    print(f"  {sha}")
    print()

    # Find and parse TOC NAND
    toc_start = find_toc_nand(data)
    if toc_start is None:
        print("ERROR: Could not find TOC NAND (RAP3NAND marker not found)")
        sys.exit(1)

    print(f"--- TOC NAND (starts at {hex(toc_start)}) ---")
    entries = parse_toc(data, toc_start)

    # Print table
    print(f"  {'#':<3} {'Name':<16} {'Start Block':<14} {'Size Blocks':<14} {'TOC Offset'}")
    print(f"  {'─'*3} {'─'*16} {'─'*14} {'─'*14} {'─'*12}")
    for i, e in enumerate(entries):
        print(f"  {i:<3} {e['name']:<16} 0x{e['start_block']:08x}   0x{e['size_blocks']:08x}   {e['toc_offset']}")
    print(f"\n  Total partitions: {len(entries)}")
    print()

    # Search for data signatures
    print("--- Data Signatures ---")
    sigs = find_partition_data(data, entries)
    for k, v in sigs.items():
        if isinstance(v, list):
            print(f"  {k}: [{', '.join(v[:5])}{'...' if len(v) > 5 else ''}] ({len(v)} total)")
        else:
            print(f"  {k}: {v}")
    print()

    # NALO search
    print("--- NALO Markers (first 1MB) ---")
    nalo = search_nalo(data)
    if nalo:
        print(f"  Found {len(nalo)} NALO markers: {', '.join(nalo[:10])}{'...' if len(nalo) > 10 else ''}")
    else:
        print("  No NALO markers in first 1MB")

    # Extended NALO search
    nalo_full = search_nalo(data, len(data))
    if nalo_full:
        print(f"  Full file: {len(nalo_full)} NALO markers total")
        if len(nalo_full) >= 2:
            # Calculate spacing
            offsets_int = [int(x, 16) for x in nalo_full[:20]]
            spacings = [offsets_int[i+1] - offsets_int[i] for i in range(len(offsets_int)-1)]
            if spacings:
                print(f"  Spacing between first markers: {spacings[:5]} bytes")
    print()

    # JSON output
    if json_out:
        result = {
            'file': str(filepath),
            'file_size': file_size,
            'header': header,
            'crc32_computed': f"{crc:08x}",
            'crc32_expected': '54996cc0',
            'crc32_match': crc == 0x54996cc0,
            'sha256': sha,
            'toc_start': hex(toc_start),
            'partitions': entries,
            'data_signatures': {k: v for k, v in sigs.items() if k != 'SOS+CORE_epoc_header'},
            'nalo_count': len(nalo_full) if nalo_full else 0,
        }
        json_path = filepath.with_suffix('.parsed.json')
        with open(json_path, 'w') as f:
            json.dump(result, f, indent=2)
        print(f"JSON written to: {json_path}")


if __name__ == '__main__':
    main()
