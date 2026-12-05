#!/usr/bin/env python3
"""
ROFS filesystem extractor for Nokia BB5 FPSX images.
Parses TRofsHeader, TRofsDir, TRofsEntry to extract all files.

TCheckedUid = TUidType(12) + TUint32 iCheck = 16 bytes.
TRofsEntry header = 30 bytes (not 24 or 26).
Entries are packed consecutively with NO alignment padding.

Usage:
    python3 rofs_extractor.py info <fpsx_or_bin>
    python3 rofs_extractor.py list <fpsx_or_bin> [--offset 0xNNNN]
    python3 rofs_extractor.py extract <fpsx_or_bin> <outdir> [--offset 0xNNNN]
    python3 rofs_extractor.py manifest <fpsx_or_bin> [--offset 0xNNNN]
"""

import struct
import sys
import os
import hashlib
from pathlib import Path


ROFS_ENTRY_HEADER_SIZE = 30  # _FOFF(TRofsEntry, iName)
ROFS_DIR_HEADER_SIZE = 12    # _FOFF(TRofsDir, iSubDir)


class RofsHeader:
    SIZE = 48

    def __init__(self, data, offset=0):
        d = data[offset:offset + self.SIZE]
        self.identifier = d[0:4]
        self.header_size = d[4]
        self.reserved = d[5]
        self.format_version = struct.unpack_from('<H', d, 6)[0]
        self.dir_tree_offset = struct.unpack_from('<I', d, 8)[0]
        self.dir_tree_size = struct.unpack_from('<I', d, 12)[0]
        self.dir_file_entries_offset = struct.unpack_from('<I', d, 16)[0]
        self.dir_file_entries_size = struct.unpack_from('<I', d, 20)[0]
        self.time = struct.unpack_from('<q', d, 24)[0]
        self.image_version_major = d[32]
        self.image_version_minor = d[33]
        self.image_version_build = struct.unpack_from('<H', d, 34)[0]
        self.image_size = struct.unpack_from('<I', d, 36)[0]
        self.checksum = struct.unpack_from('<I', d, 40)[0]
        self.max_image_size = struct.unpack_from('<I', d, 44)[0]
        self.base_offset = offset

    def valid(self):
        return (self.identifier == b'ROFS' and
                self.format_version == 0x200 and
                self.header_size >= 40 and
                self.image_size > 0)

    def __repr__(self):
        return (f"RofsHeader(offset=0x{self.base_offset:08x}, ver=0x{self.format_version:04x}, "
                f"dirTree=+0x{self.dir_tree_offset:x}/{self.dir_tree_size}, "
                f"dirFile=+0x{self.dir_file_entries_offset:x}/{self.dir_file_entries_size}, "
                f"imgSize={self.image_size:,})")


def read_entry(data, offset):
    """Parse a TRofsEntry at the given absolute offset.

    TRofsEntry layout (sizeof(TCheckedUid)=16):
      +0:  iStructSize   (uint16)
      +2:  iUids[16]     (TCheckedUid)
      +18: iNameOffset   (uint8)  — byte offset of iName from entry start
      +19: iAtt          (uint8)  — 0x10 = directory
      +20: iFileSize     (uint32)
      +24: iFileAddress  (uint32) — relative to ROFS image base
      +28: iAttExtra     (uint8)
      +29: iNameLength   (uint8)  — count of UTF-16LE chars
      +30: iName[...]    (uint16 per char)
    """
    if offset + ROFS_ENTRY_HEADER_SIZE > len(data):
        return None
    struct_size = struct.unpack_from('<H', data, offset)[0]
    if struct_size < ROFS_ENTRY_HEADER_SIZE or struct_size > 8192:
        return None
    uids = data[offset + 2:offset + 18]
    name_offset = data[offset + 18]
    att = data[offset + 19]
    file_size = struct.unpack_from('<I', data, offset + 20)[0]
    file_address = struct.unpack_from('<I', data, offset + 24)[0]
    att_extra = data[offset + 28]
    name_length = data[offset + 29]
    if name_length == 0:
        return None
    name_start = offset + name_offset
    name_end = name_start + name_length * 2
    if name_end > len(data) or name_end > offset + struct_size:
        return None
    try:
        name = data[name_start:name_end].decode('utf-16-le')
    except UnicodeDecodeError:
        return None
    return {
        'struct_size': struct_size,
        'uids': uids,
        'att': att,
        'att_extra': att_extra,
        'file_size': file_size,
        'file_address': file_address,
        'name': name,
        'is_dir': bool(att & 0x10),
    }


def walk_entries(data, start, end):
    """Yield entries packed consecutively from start to end (no alignment)."""
    off = start
    while off + ROFS_ENTRY_HEADER_SIZE <= end:
        entry = read_entry(data, off)
        if entry is None:
            break
        yield entry
        nxt = off + entry['struct_size']
        if nxt <= off:
            break
        off = nxt


def walk_dir_tree(data, base, dir_offset, path, results, depth=0):
    """Recursively walk ROFS directory tree."""
    if depth > 20 or dir_offset == 0:
        return
    abs_off = base + dir_offset
    if abs_off + ROFS_DIR_HEADER_SIZE > len(data):
        return

    d_struct_size = struct.unpack_from('<H', data, abs_off)[0]
    d_first_entry = data[abs_off + 3]
    d_fb_addr = struct.unpack_from('<I', data, abs_off + 4)[0]
    d_fb_size = struct.unpack_from('<I', data, abs_off + 8)[0]

    if d_struct_size < ROFS_DIR_HEADER_SIZE or d_struct_size > 65536:
        return

    # Subdirectory entries
    if d_first_entry >= ROFS_DIR_HEADER_SIZE:
        entry_start = abs_off + d_first_entry
        entry_end = abs_off + d_struct_size
        for entry in walk_entries(data, entry_start, entry_end):
            if entry['is_dir'] and entry['file_address'] > 0:
                walk_dir_tree(data, base, entry['file_address'],
                              path + entry['name'] + '/', results, depth + 1)

    # File entries in the file block
    if d_fb_addr > 0 and d_fb_size > 0:
        fb_abs = base + d_fb_addr
        fb_end = fb_abs + d_fb_size
        if fb_abs < len(data):
            for entry in walk_entries(data, fb_abs, min(fb_end, len(data))):
                if not entry['is_dir']:
                    results.append({
                        'path': path + entry['name'],
                        'size': entry['file_size'],
                        'address': entry['file_address'],
                        'att': entry['att'],
                        'uids': entry['uids'],
                    })


def find_all_rofs(data):
    """Find all ROFS headers in data."""
    headers = []
    pos = 0
    while True:
        idx = data.find(b'ROFS', pos)
        if idx == -1:
            break
        if idx + RofsHeader.SIZE <= len(data):
            hdr = RofsHeader(data, idx)
            if hdr.valid():
                headers.append(hdr)
        pos = idx + 1
    return headers


def find_rofs_header(data, offset=None):
    """Find the first (or specific) ROFS header."""
    if offset is not None:
        if offset + RofsHeader.SIZE <= len(data):
            hdr = RofsHeader(data, offset)
            if hdr.valid():
                return hdr
        return None
    headers = find_all_rofs(data)
    return headers[0] if headers else None


def parse_rofs(data, offset=None):
    """Parse ROFS image and return header + file list."""
    hdr = find_rofs_header(data, offset)
    if not hdr:
        print("ERROR: No valid ROFS header found", file=sys.stderr)
        sys.exit(1)

    base = hdr.base_offset
    print(f"ROFS: {hdr}", file=sys.stderr)

    results = []

    dir_tree_abs = base + hdr.dir_tree_offset
    if dir_tree_abs + ROFS_DIR_HEADER_SIZE > len(data):
        return hdr, results

    root_sz = struct.unpack_from('<H', data, dir_tree_abs)[0]
    root_first = data[dir_tree_abs + 3]
    root_fb_addr = struct.unpack_from('<I', data, dir_tree_abs + 4)[0]
    root_fb_size = struct.unpack_from('<I', data, dir_tree_abs + 8)[0]

    # Root subdirectories
    if root_first >= ROFS_DIR_HEADER_SIZE:
        entry_start = dir_tree_abs + root_first
        entry_end = dir_tree_abs + root_sz
        for entry in walk_entries(data, entry_start, entry_end):
            if entry['is_dir'] and entry['file_address'] > 0:
                walk_dir_tree(data, base, entry['file_address'],
                              '/' + entry['name'] + '/', results, 1)

    # Root file block
    if root_fb_addr > 0 and root_fb_size > 0:
        fb_abs = base + root_fb_addr
        fb_end = fb_abs + root_fb_size
        if fb_abs < len(data):
            for entry in walk_entries(data, fb_abs, min(fb_end, len(data))):
                if not entry['is_dir']:
                    results.append({
                        'path': '/' + entry['name'],
                        'size': entry['file_size'],
                        'address': entry['file_address'],
                        'att': entry['att'],
                        'uids': entry['uids'],
                    })

    return hdr, results


def classify_file(path):
    ext = Path(path).suffix.lower()
    classmap = {
        '.exe': 'EXE', '.dll': 'DLL', '.pdd': 'PDD', '.ldd': 'LDD',
        '.fsy': 'FSY', '.nif': 'NIF', '.csy': 'CSY', '.tsy': 'TSY',
        '.prt': 'PRT', '.agt': 'AGT', '.drv': 'DRV', '.pxy': 'PXY',
        '.pxt': 'PXT',
        '.rsc': 'RSC', '.r01': 'RSC', '.r02': 'RSC', '.r03': 'RSC',
        '.esk': 'ESK', '.cmi': 'CMI', '.ini': 'INI', '.cfg': 'CFG',
        '.iby': 'IBY', '.oby': 'OBY',
        '.mbm': 'MBM', '.svg': 'SVG', '.mif': 'MIF',
        '.cer': 'CERT', '.crt': 'CERT', '.der': 'CERT',
        '.dat': 'DATA', '.txt': 'TEXT', '.xml': 'XML', '.html': 'HTML',
        '.wav': 'AUDIO',
    }
    return classmap.get(ext, 'OTHER')


def parse_offset_arg(args):
    for i, a in enumerate(args):
        if a == '--offset' and i + 1 < len(args):
            return int(args[i + 1], 0)
    return None


def cmd_info(data):
    headers = find_all_rofs(data)
    if not headers:
        print("No ROFS headers found.")
        return
    print(f"Found {len(headers)} ROFS image(s):\n")
    for i, hdr in enumerate(headers):
        print(f"  [{i}] {hdr}")
        base = hdr.base_offset
        dir_tree_abs = base + hdr.dir_tree_offset
        if dir_tree_abs + ROFS_DIR_HEADER_SIZE <= len(data):
            root_sz = struct.unpack_from('<H', data, dir_tree_abs)[0]
            root_first = data[dir_tree_abs + 3]
            if root_first >= ROFS_DIR_HEADER_SIZE:
                entry_start = dir_tree_abs + root_first
                entry_end = dir_tree_abs + root_sz
                dirs = []
                for entry in walk_entries(data, entry_start, entry_end):
                    if entry['is_dir']:
                        dirs.append(entry['name'])
                if dirs:
                    print(f"       root dirs: {', '.join(dirs)}")
        print()


def cmd_list(data, offset=None):
    hdr, files = parse_rofs(data, offset)
    print(f"\n{'Path':<70} {'Size':>10} {'Type':<6} {'Addr':>10}")
    print("-" * 100)
    for f in sorted(files, key=lambda x: x['path'].lower()):
        ftype = classify_file(f['path'])
        print(f"{f['path']:<70} {f['size']:>10,} {ftype:<6} 0x{f['address']:08x}")
    total_sz = sum(f['size'] for f in files)
    print(f"\nTotal: {len(files)} files, {total_sz:,} bytes ({total_sz/1024/1024:.1f} MB)")


def cmd_extract(data, outdir, offset=None):
    hdr, files = parse_rofs(data, offset)
    base = hdr.base_offset
    extracted = 0
    errors = 0
    total_bytes = 0

    for f in files:
        abs_addr = base + f['address']
        size = f['size']
        clean_path = f['path'].lstrip('/').replace('\x00', '_')
        if not clean_path or '..' in clean_path:
            errors += 1
            continue
        outpath = os.path.join(outdir, clean_path)
        os.makedirs(os.path.dirname(outpath), exist_ok=True)

        if size > 0 and abs_addr + size <= len(data):
            with open(outpath, 'wb') as out:
                out.write(data[abs_addr:abs_addr + size])
            extracted += 1
            total_bytes += size
        elif size == 0:
            with open(outpath, 'wb') as out:
                pass
            extracted += 1
        else:
            with open(outpath + '.MISSING', 'wb') as out:
                pass
            errors += 1

    print(f"Extracted {extracted} files ({total_bytes:,} bytes) to {outdir}")
    if errors:
        print(f"  {errors} files out-of-bounds (marked .MISSING)")


def cmd_manifest(data, offset=None):
    hdr, files = parse_rofs(data, offset)
    base = hdr.base_offset

    print("Path\tSize\tType\tSHA256\tImgOffset")
    for f in sorted(files, key=lambda x: x['path'].lower()):
        abs_addr = base + f['address']
        size = f['size']
        ftype = classify_file(f['path'])

        if size > 0 and abs_addr + size <= len(data):
            sha = hashlib.sha256(data[abs_addr:abs_addr + size]).hexdigest()
        elif size == 0:
            sha = hashlib.sha256(b'').hexdigest()
        else:
            sha = "OUT_OF_BOUNDS"

        print(f"{f['path']}\t{size}\t{ftype}\t{sha}\t0x{abs_addr:08x}")


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)

    cmd = sys.argv[1]
    filepath = sys.argv[2]
    extra_args = sys.argv[3:]

    with open(filepath, 'rb') as f:
        data = f.read()

    if cmd == 'info':
        cmd_info(data)
    elif cmd == 'list':
        cmd_list(data, parse_offset_arg(extra_args))
    elif cmd == 'extract':
        if not extra_args or extra_args[0].startswith('--'):
            print("Usage: rofs_extractor.py extract <file> <outdir> [--offset 0xN]")
            sys.exit(1)
        cmd_extract(data, extra_args[0], parse_offset_arg(extra_args[1:]))
    elif cmd == 'manifest':
        cmd_manifest(data, parse_offset_arg(extra_args))
    else:
        print(f"Unknown command: {cmd}")
        print(__doc__)
        sys.exit(1)


if __name__ == '__main__':
    main()
