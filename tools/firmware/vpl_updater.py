#!/usr/bin/env python3
"""Update CRC32 values in a Nokia VPL (Variant Packing List) file.

Usage:
  vpl_updater.py <file.vpl> --update <fpsx_file>     — recalculate CRC32 of fpsx_file and update VPL
  vpl_updater.py <file.vpl> --set <name> <crc32>     — manually set CRC32 for a named component
  vpl_updater.py <file.vpl> --verify                  — verify all CRC32s against actual files
  vpl_updater.py <file.vpl> --show                    — show all components and their CRC32s
"""

import sys
import re
import zlib
from pathlib import Path


def compute_crc32(filepath):
    crc = 0
    with open(filepath, 'rb') as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            crc = zlib.crc32(chunk, crc)
    return crc & 0xFFFFFFFF


def parse_vpl(vpl_text):
    """Extract file entries from VPL XML."""
    entries = []
    file_blocks = re.findall(r'<File>(.*?)</File>', vpl_text, re.DOTALL)
    for block in file_blocks:
        entry = {}
        for tag in ['Name', 'FileType', 'FileSubType', 'Crc', 'Signed']:
            m = re.search(rf'<{tag}>(.*?)</{tag}>', block)
            if m:
                entry[tag] = m.group(1).strip()
        if 'Name' in entry:
            entries.append(entry)
    return entries


def update_crc_in_vpl(vpl_text, name_pattern, new_crc_hex):
    """Update the CRC value for a matching file entry in VPL XML."""
    # Find the File block containing the name pattern
    def replacer(match):
        block = match.group(0)
        if name_pattern.lower() in block.lower():
            old_crc = re.search(r'<Crc>(.*?)</Crc>', block)
            if old_crc:
                old_val = old_crc.group(1).strip()
                block = block.replace(f'<Crc>{old_val}</Crc>', f'<Crc>{new_crc_hex}</Crc>')
                print(f"  Updated CRC: {old_val} -> {new_crc_hex}")
        return block

    return re.sub(r'<File>.*?</File>', replacer, vpl_text, flags=re.DOTALL)


def main():
    args = sys.argv[1:]
    if len(args) < 2:
        print(__doc__)
        sys.exit(1)

    vpl_path = Path(args[0])
    vpl_text = vpl_path.read_text(encoding='utf-8')
    vpl_dir = vpl_path.parent

    if args[1] == '--show':
        entries = parse_vpl(vpl_text)
        print(f"VPL: {vpl_path.name}")
        print(f"{'Name':<60} {'CRC':>10} {'Signed':>8} {'Type':>8}")
        print("-" * 90)
        for e in entries:
            print(f"{e.get('Name', '?'):<60} {e.get('Crc', '?'):>10} {e.get('Signed', '?'):>8} {e.get('FileType', '?'):>8}")

    elif args[1] == '--verify':
        entries = parse_vpl(vpl_text)
        print(f"Verifying CRC32s against files in {vpl_dir}/")
        all_ok = True
        for e in entries:
            name = e.get('Name', '')
            expected_crc = e.get('Crc', '').lower()
            # Try to find the file
            candidates = list(vpl_dir.glob(f"*{Path(name).stem}*"))
            if not candidates:
                # Try exact name
                fp = vpl_dir / name
                if fp.exists():
                    candidates = [fp]

            for fp in candidates:
                if fp.suffix in ('.fpsx', '.dcp') and fp.is_file():
                    actual_crc = f"{compute_crc32(fp):08x}"
                    match = actual_crc == expected_crc
                    status = "OK" if match else "MISMATCH"
                    if not match:
                        all_ok = False
                    print(f"  {fp.name:<55} expected={expected_crc} actual={actual_crc} [{status}]")
                    break
            else:
                if name and 'fpsx' in name.lower():
                    print(f"  {name:<55} FILE NOT FOUND")

        print(f"\n{'All CRC32s match.' if all_ok else 'MISMATCHES FOUND!'}")

    elif args[1] == '--update':
        fpsx_path = Path(args[2])
        if not fpsx_path.exists():
            print(f"ERROR: {fpsx_path} not found")
            sys.exit(1)
        new_crc = compute_crc32(fpsx_path)
        new_crc_hex = f"{new_crc:08x}"
        print(f"File: {fpsx_path.name}")
        print(f"New CRC32: {new_crc_hex}")

        # Find matching entry by filename stem
        stem = fpsx_path.stem.lower()
        updated = update_crc_in_vpl(vpl_text, stem, new_crc_hex)

        if updated != vpl_text:
            vpl_path.write_text(updated, encoding='utf-8')
            print(f"VPL updated: {vpl_path.name}")
        else:
            # Try with just the type (core, rofs2, etc.)
            for part in ['core', 'rofs2', 'rofs3', 'uda', 'eno']:
                if part in stem:
                    updated = update_crc_in_vpl(vpl_text, part, new_crc_hex)
                    if updated != vpl_text:
                        vpl_path.write_text(updated, encoding='utf-8')
                        print(f"VPL updated (matched on '{part}'): {vpl_path.name}")
                        break
            else:
                print("WARNING: no matching entry found in VPL")

    elif args[1] == '--set':
        name = args[2]
        crc_hex = args[3].lower()
        updated = update_crc_in_vpl(vpl_text, name, crc_hex)
        if updated != vpl_text:
            vpl_path.write_text(updated, encoding='utf-8')
            print(f"VPL updated: set {name} -> {crc_hex}")
        else:
            print(f"WARNING: '{name}' not found in VPL")

    else:
        print(__doc__)
        sys.exit(1)


if __name__ == '__main__':
    main()
