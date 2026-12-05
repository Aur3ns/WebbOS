#!/usr/bin/env python3
"""
ROFS filesystem repacker for Nokia BB5 FPSX images.
Strips files from ROFS1 and rebuilds a valid image with recalculated offsets.

Layout: [Header 48] [DirTree] [FileEntries] [FileData]
All offsets relative to ROFS image base.
TCheckedUid = 16 bytes. Entries packed with NO alignment padding.

Usage:
    python3 rofs_repacker.py verify <fpsx> --offset 0xNNNN
    python3 rofs_repacker.py strip <input_fpsx> <output_fpsx> --offset 0xNNNN --strip-list strip.txt
    python3 rofs_repacker.py inject <input_fpsx> <output_fpsx> --offset 0xNNNN --add-file local:rofs_name
"""

import struct
import sys
import os
import hashlib

ENTRY_HDR = 30
DIR_HDR = 12
ROFS_HDR = 48


# ── Parsing ──────────────────────────────────────────────────────────────────

class FileEntry:
    __slots__ = ('name', 'uids', 'att', 'att_extra', 'name_offset',
                 'file_size', 'file_address', 'file_data')

    def __init__(self, name, uids, att, att_extra, name_offset,
                 file_size, file_address, file_data):
        self.name = name
        self.uids = uids
        self.att = att
        self.att_extra = att_extra
        self.name_offset = name_offset
        self.file_size = file_size
        self.file_address = file_address
        self.file_data = file_data

    def entry_size(self):
        return ENTRY_HDR + len(self.name.encode('utf-16-le'))


class DirNode:
    __slots__ = ('name', 'uids', 'att', 'att_extra', 'name_offset',
                 'padding', 'subdirs', 'files')

    def __init__(self, name, uids=b'\x00'*16, att=0x10, att_extra=0,
                 name_offset=ENTRY_HDR, padding=0xff):
        self.name = name
        self.uids = uids
        self.att = att
        self.att_extra = att_extra
        self.name_offset = name_offset
        self.padding = padding
        self.subdirs = []
        self.files = []


def parse_entry_raw(data, offset):
    if offset + ENTRY_HDR > len(data):
        return None
    ss = struct.unpack_from('<H', data, offset)[0]
    if ss < ENTRY_HDR or ss > 8192:
        return None
    nlen = data[offset + 29]
    if nlen == 0:
        return None
    noff = data[offset + 18]
    ns = offset + noff
    ne = ns + nlen * 2
    if ne > len(data) or ne > offset + ss:
        return None
    try:
        name = data[ns:ne].decode('utf-16-le')
    except UnicodeDecodeError:
        return None
    return {
        'struct_size': ss,
        'uids': data[offset + 2:offset + 18],
        'name_offset': noff,
        'att': data[offset + 19],
        'file_size': struct.unpack_from('<I', data, offset + 20)[0],
        'file_address': struct.unpack_from('<I', data, offset + 24)[0],
        'att_extra': data[offset + 28],
        'name': name,
        'is_dir': bool(data[offset + 19] & 0x10),
    }


def iter_entries(data, start, end):
    off = start
    while off + ENTRY_HDR <= end:
        e = parse_entry_raw(data, off)
        if e is None:
            break
        yield e
        nxt = off + e['struct_size']
        if nxt <= off:
            break
        off = nxt


def parse_dir_node(data, base, dir_rel_offset, depth=0):
    if depth > 20 or dir_rel_offset == 0:
        return None
    abs_off = base + dir_rel_offset
    if abs_off + DIR_HDR > len(data):
        return None

    d_sz = struct.unpack_from('<H', data, abs_off)[0]
    d_pad = data[abs_off + 2]
    d_first = data[abs_off + 3]
    d_fb_addr = struct.unpack_from('<I', data, abs_off + 4)[0]
    d_fb_size = struct.unpack_from('<I', data, abs_off + 8)[0]

    if d_sz < DIR_HDR or d_sz > 65536:
        return None

    node = DirNode(name='', padding=d_pad)

    if d_first >= DIR_HDR:
        for e in iter_entries(data, abs_off + d_first, abs_off + d_sz):
            if e['is_dir'] and e['file_address'] > 0:
                child = parse_dir_node(data, base, e['file_address'], depth + 1)
                if child:
                    child.name = e['name']
                    child.uids = e['uids']
                    child.att = e['att']
                    child.att_extra = e['att_extra']
                    child.name_offset = e['name_offset']
                    node.subdirs.append(child)

    if d_fb_addr > 0 and d_fb_size > 0:
        fb_abs = base + d_fb_addr
        fb_end = fb_abs + d_fb_size
        if fb_abs < len(data):
            for e in iter_entries(data, fb_abs, min(fb_end, len(data))):
                if not e['is_dir']:
                    faddr = e['file_address']
                    fsz = e['file_size']
                    abs_data_off = base + faddr
                    if fsz > 0 and abs_data_off + fsz <= len(data):
                        fdata = data[abs_data_off:abs_data_off + fsz]
                    elif fsz == 0:
                        fdata = b''
                    else:
                        fdata = None
                    node.files.append(FileEntry(
                        name=e['name'], uids=e['uids'], att=e['att'],
                        att_extra=e['att_extra'], name_offset=e['name_offset'],
                        file_size=fsz, file_address=faddr, file_data=fdata))

    return node


def parse_rofs_tree(data, base):
    hdr = data[base:base + ROFS_HDR]
    if hdr[0:4] != b'ROFS':
        raise ValueError(f"No ROFS magic at 0x{base:x}")

    info = {
        'header_size': hdr[4],
        'reserved': hdr[5],
        'format_version': struct.unpack_from('<H', hdr, 6)[0],
        'dir_tree_offset': struct.unpack_from('<I', hdr, 8)[0],
        'dir_tree_size': struct.unpack_from('<I', hdr, 12)[0],
        'dir_file_offset': struct.unpack_from('<I', hdr, 16)[0],
        'dir_file_size': struct.unpack_from('<I', hdr, 20)[0],
        'time': struct.unpack_from('<q', hdr, 24)[0],
        'ver_major': hdr[32],
        'ver_minor': hdr[33],
        'ver_build': struct.unpack_from('<H', hdr, 34)[0],
        'image_size': struct.unpack_from('<I', hdr, 36)[0],
        'checksum': struct.unpack_from('<I', hdr, 40)[0],
        'max_image_size': struct.unpack_from('<I', hdr, 44)[0],
    }

    root_abs = base + info['dir_tree_offset']
    root_pad = data[root_abs + 2]
    root = DirNode(name='', padding=root_pad)

    root_sz = struct.unpack_from('<H', data, root_abs)[0]
    root_first = data[root_abs + 3]
    root_fb_addr = struct.unpack_from('<I', data, root_abs + 4)[0]
    root_fb_size = struct.unpack_from('<I', data, root_abs + 8)[0]

    if root_first >= DIR_HDR:
        for e in iter_entries(data, root_abs + root_first, root_abs + root_sz):
            if e['is_dir'] and e['file_address'] > 0:
                child = parse_dir_node(data, base, e['file_address'], 1)
                if child:
                    child.name = e['name']
                    child.uids = e['uids']
                    child.att = e['att']
                    child.att_extra = e['att_extra']
                    child.name_offset = e['name_offset']
                    root.subdirs.append(child)

    if root_fb_addr > 0 and root_fb_size > 0:
        fb_abs = base + root_fb_addr
        fb_end = fb_abs + root_fb_size
        if fb_abs < len(data):
            for e in iter_entries(data, fb_abs, min(fb_end, len(data))):
                if not e['is_dir']:
                    faddr = e['file_address']
                    fsz = e['file_size']
                    abs_data_off = base + faddr
                    if fsz > 0 and abs_data_off + fsz <= len(data):
                        fdata = data[abs_data_off:abs_data_off + fsz]
                    elif fsz == 0:
                        fdata = b''
                    else:
                        fdata = None
                    root.files.append(FileEntry(
                        name=e['name'], uids=e['uids'], att=e['att'],
                        att_extra=e['att_extra'], name_offset=e['name_offset'],
                        file_size=fsz, file_address=faddr, file_data=fdata))

    return info, root


# ── Filtering ────────────────────────────────────────────────────────────────

def strip_tree(node, strip_set):
    removed = 0
    before = len(node.files)
    node.files = [f for f in node.files if f.name.lower() not in strip_set]
    removed += before - len(node.files)
    for child in node.subdirs:
        removed += strip_tree(child, strip_set)
    return removed


def count_files(node):
    n = len(node.files)
    for child in node.subdirs:
        n += count_files(child)
    return n


# ── Serialization ────────────────────────────────────────────────────────────

def serialize_entry(uids, att, att_extra, name_offset, file_size, file_address, name):
    name_bytes = name.encode('utf-16-le')
    struct_size = ENTRY_HDR + len(name_bytes)
    buf = bytearray(struct_size)
    struct.pack_into('<H', buf, 0, struct_size)
    buf[2:18] = uids
    buf[18] = name_offset
    buf[19] = att
    struct.pack_into('<I', buf, 20, file_size)
    struct.pack_into('<I', buf, 24, file_address)
    buf[28] = att_extra
    buf[29] = len(name)
    buf[ENTRY_HDR:] = name_bytes
    return bytes(buf)


def serialize_rofs(info, root):
    """Serialize the in-memory tree back to ROFS binary.

    Three-pass approach:
      Pass 1: Measure dir tree size (recursive)
      Pass 2: Measure file entries size
      Pass 3: Assign file data offsets, then write everything
    """

    # We need to know the layout before we can fill in offsets.
    # Strategy: pre-compute all dir nodes and file entry blocks, then assign
    # offsets in a final pass once we know where file data starts.

    # Collect all DirNodes in tree order. Each needs:
    #   - Its TRofsDir header bytes (12 + subdir entries)
    #   - Its file entry block bytes (packed file entries)
    # DirNode offsets go in the dir tree area.
    # File entry blocks go in the file entries area.

    dir_nodes = []  # (node, parent_index_or_None, child_index_in_parent)
    file_blocks = []  # parallel to dir_nodes: list of FileEntry for that dir

    def collect(node):
        idx = len(dir_nodes)
        dir_nodes.append(node)
        file_blocks.append(node.files[:])
        child_indices = []
        for child in node.subdirs:
            child_indices.append(collect(child))
        return idx, child_indices

    root_idx, root_child_tree = collect(root)

    # Build a map: dir_nodes index -> list of child indices
    child_map = {}

    def build_child_map(node_idx, child_tree):
        _, children = child_tree if isinstance(child_tree, tuple) else (child_tree, [])
        # Actually let's redo this more cleanly
        pass

    # Simpler: walk again and build child_map directly
    node_children = {}  # node_idx -> [child_node_idx, ...]

    def collect2(node, parent_idx=None):
        idx = len(node_order)
        node_order.append(node)
        kids = []
        for child in node.subdirs:
            kids.append(collect2(child, idx))
        node_children[idx] = kids
        return idx

    node_order = []
    node_children = {}
    collect2(root)

    # Pass 1: Compute dir tree entry sizes (TRofsDir per node)
    # Each TRofsDir = 12 bytes header + packed subdir TRofsEntry items
    dir_entry_sizes = {}  # node_idx -> size of its TRofsDir blob
    for idx, node in enumerate(node_order):
        subdir_bytes = 0
        for child_idx in node_children[idx]:
            child = node_order[child_idx]
            subdir_bytes += ENTRY_HDR + len(child.name.encode('utf-16-le'))
        first_entry = DIR_HDR if subdir_bytes > 0 else DIR_HDR
        dir_entry_sizes[idx] = DIR_HDR + subdir_bytes

    # Dir tree: pack all TRofsDir blobs contiguously
    dir_tree_offset = ROFS_HDR  # starts right after header
    # Assign dir tree offsets
    dir_tree_offsets = {}  # node_idx -> offset relative to ROFS base
    off = dir_tree_offset
    for idx in range(len(node_order)):
        dir_tree_offsets[idx] = off
        off += dir_entry_sizes[idx]
    dir_tree_size = off - dir_tree_offset

    # Pass 2: Compute file entries area
    # Each dir's file block = packed file entries (without data)
    file_entries_offset = dir_tree_offset + dir_tree_size
    file_block_offsets = {}  # node_idx -> offset relative to ROFS base
    file_block_sizes = {}
    fe_off = file_entries_offset
    for idx in range(len(node_order)):
        files = node_order[idx].files
        if not files:
            file_block_offsets[idx] = 0
            file_block_sizes[idx] = 0
            continue
        file_block_offsets[idx] = fe_off
        block_sz = sum(ENTRY_HDR + len(f.name.encode('utf-16-le')) for f in files)
        file_block_sizes[idx] = block_sz
        fe_off += block_sz
    file_entries_size = fe_off - file_entries_offset

    # Pass 3: Assign file data offsets
    file_data_offset = file_entries_offset + file_entries_size
    file_data_map = {}  # id(FileEntry) -> offset relative to ROFS base
    data_off = file_data_offset
    for idx in range(len(node_order)):
        for f in node_order[idx].files:
            file_data_map[id(f)] = data_off
            data_off += f.file_size

    image_size = data_off

    # Now serialize everything
    out = bytearray(image_size)

    # Header
    out[0:4] = b'ROFS'
    out[4] = info['header_size']
    out[5] = info['reserved']
    struct.pack_into('<H', out, 6, info['format_version'])
    struct.pack_into('<I', out, 8, dir_tree_offset)
    struct.pack_into('<I', out, 12, dir_tree_size)
    struct.pack_into('<I', out, 16, file_entries_offset)
    struct.pack_into('<I', out, 20, file_entries_size)
    struct.pack_into('<q', out, 24, info['time'])
    out[32] = info['ver_major']
    out[33] = info['ver_minor']
    struct.pack_into('<H', out, 34, info['ver_build'])
    struct.pack_into('<I', out, 36, image_size)
    struct.pack_into('<I', out, 40, 0)  # checksum placeholder
    struct.pack_into('<I', out, 44, info['max_image_size'])

    # Dir tree
    for idx, node in enumerate(node_order):
        doff = dir_tree_offsets[idx]
        sz = dir_entry_sizes[idx]
        fb_addr = file_block_offsets[idx]
        fb_sz = file_block_sizes[idx]

        struct.pack_into('<H', out, doff, sz)
        out[doff + 2] = node.padding
        out[doff + 3] = DIR_HDR if node.subdirs else DIR_HDR
        struct.pack_into('<I', out, doff + 4, fb_addr)
        struct.pack_into('<I', out, doff + 8, fb_sz)

        # Subdir entries
        eoff = doff + DIR_HDR
        for child_idx in node_children[idx]:
            child = node_order[child_idx]
            child_dir_offset = dir_tree_offsets[child_idx]
            entry = serialize_entry(
                child.uids, child.att, child.att_extra, child.name_offset,
                0, child_dir_offset, child.name)
            out[eoff:eoff + len(entry)] = entry
            eoff += len(entry)

    # File entries
    for idx in range(len(node_order)):
        files = node_order[idx].files
        if not files:
            continue
        eoff = file_block_offsets[idx]
        for f in files:
            faddr = file_data_map[id(f)]
            entry = serialize_entry(
                f.uids, f.att, f.att_extra, f.name_offset,
                f.file_size, faddr, f.name)
            out[eoff:eoff + len(entry)] = entry
            eoff += len(entry)

    # File data
    for idx in range(len(node_order)):
        for f in node_order[idx].files:
            doff = file_data_map[id(f)]
            if f.file_data is not None and f.file_size > 0:
                out[doff:doff + f.file_size] = f.file_data

    return bytes(out)


# ── Verification ─────────────────────────────────────────────────────────────

def verify_rofs(data, base):
    hdr = data[base:base + ROFS_HDR]
    if hdr[0:4] != b'ROFS':
        print(f"FAIL: No ROFS magic at 0x{base:x}")
        return False

    fmt = struct.unpack_from('<H', hdr, 6)[0]
    dt_off = struct.unpack_from('<I', hdr, 8)[0]
    dt_sz = struct.unpack_from('<I', hdr, 12)[0]
    df_off = struct.unpack_from('<I', hdr, 16)[0]
    df_sz = struct.unpack_from('<I', hdr, 20)[0]
    img_sz = struct.unpack_from('<I', hdr, 36)[0]

    print(f"ROFS at 0x{base:x}: fmt=0x{fmt:04x} imgSize={img_sz:,}")
    print(f"  dirTree: +0x{dt_off:x}/{dt_sz}  fileEntries: +0x{df_off:x}/{df_sz}")

    errors = 0
    file_count = 0
    total_bytes = 0

    info, root = parse_rofs_tree(data, base)

    def walk(node, path):
        nonlocal errors, file_count, total_bytes
        for f in node.files:
            fpath = path + f.name
            abs_addr = base + f.file_address
            if f.file_size > 0 and abs_addr + f.file_size > base + img_sz:
                print(f"  ERROR: {fpath} data out of bounds (addr=0x{f.file_address:x} sz={f.file_size})")
                errors += 1
            file_count += 1
            total_bytes += f.file_size
        for child in node.subdirs:
            walk(child, path + child.name + '/')

    walk(root, '/')

    print(f"  Files: {file_count}  TotalData: {total_bytes:,} bytes  Errors: {errors}")

    if errors == 0:
        print("  VERIFY: PASS")
    else:
        print("  VERIFY: FAIL")
    return errors == 0


# ── Commands ─────────────────────────────────────────────────────────────────

def parse_offset_arg(args):
    for i, a in enumerate(args):
        if a == '--offset' and i + 1 < len(args):
            return int(args[i + 1], 0)
    return None


def parse_strip_list_arg(args):
    for i, a in enumerate(args):
        if a == '--strip-list' and i + 1 < len(args):
            return args[i + 1]
    return None


def cmd_verify(filepath, args):
    offset = parse_offset_arg(args)
    if offset is None:
        print("ERROR: --offset required", file=sys.stderr)
        sys.exit(1)
    with open(filepath, 'rb') as f:
        data = f.read()
    verify_rofs(data, offset)


def cmd_strip(input_path, output_path, args):
    offset = parse_offset_arg(args)
    strip_list_path = parse_strip_list_arg(args)
    if offset is None or strip_list_path is None:
        print("ERROR: --offset and --strip-list required", file=sys.stderr)
        sys.exit(1)

    with open(strip_list_path) as f:
        strip_set = set()
        for line in f:
            line = line.strip()
            if line and not line.startswith('#'):
                strip_set.add(line.lower())

    print(f"Strip list: {len(strip_set)} files to remove")

    with open(input_path, 'rb') as f:
        data = f.read()

    info, root = parse_rofs_tree(data, offset)
    orig_size = info['image_size']
    orig_count = count_files(root)
    print(f"Original ROFS: {orig_count} files, {orig_size:,} bytes")

    removed = strip_tree(root, strip_set)
    new_count = count_files(root)
    print(f"Stripped {removed} files, {new_count} remaining")

    if removed == 0:
        print("WARNING: no files matched the strip list")

    new_rofs = serialize_rofs(info, root)
    new_size = len(new_rofs)
    saved = orig_size - new_size
    print(f"New ROFS: {new_size:,} bytes (saved {saved:,} = {saved*100/orig_size:.1f}%)")

    # Splice back into FPSX: replace ROFS region, pad with 0xFF
    out = bytearray(data)
    out[offset:offset + len(new_rofs)] = new_rofs
    if new_size < orig_size:
        out[offset + new_size:offset + orig_size] = b'\xff' * (orig_size - new_size)

    with open(output_path, 'wb') as f:
        f.write(out)
    print(f"Written to {output_path}")

    # Verify the result
    print("\nVerifying output...")
    verify_rofs(bytes(out), offset)


def parse_add_files_arg(args):
    """Parse --add-file local_path:rofs_path arguments. Returns list of (local, rofs)."""
    result = []
    i = 0
    while i < len(args):
        if args[i] == '--add-file' and i + 1 < len(args):
            spec = args[i + 1]
            if ':' not in spec:
                print(f"ERROR: --add-file must be local_path:rofs_path, got {spec}", file=sys.stderr)
                sys.exit(1)
            local, rofs = spec.split(':', 1)
            result.append((local, rofs))
            i += 2
        else:
            i += 1
    return result


def find_or_create_dir(root, dir_parts):
    """Navigate into the directory tree, creating DirNode entries as needed."""
    node = root
    for part in dir_parts:
        found = None
        for child in node.subdirs:
            if child.name.lower() == part.lower():
                found = child
                break
        if found is None:
            new_dir = DirNode(name=part)
            node.subdirs.append(new_dir)
            found = new_dir
        node = found
    return node


def cmd_inject(input_path, output_path, args):
    offset = parse_offset_arg(args)
    add_files = parse_add_files_arg(args)
    if offset is None:
        print("ERROR: --offset required", file=sys.stderr)
        sys.exit(1)
    if not add_files:
        print("ERROR: at least one --add-file required", file=sys.stderr)
        sys.exit(1)

    with open(input_path, 'rb') as f:
        data = f.read()

    info, root = parse_rofs_tree(data, offset)
    orig_size = info['image_size']
    orig_count = count_files(root)
    print(f"Original ROFS: {orig_count} files, {orig_size:,} bytes")

    injected = 0
    replaced = 0
    for local_path, rofs_path in add_files:
        if not os.path.isfile(local_path):
            print(f"ERROR: local file not found: {local_path}", file=sys.stderr)
            sys.exit(1)

        with open(local_path, 'rb') as f:
            file_data = f.read()

        # Parse rofs_path: e.g. sys/bin/myapp.exe or \sys\bin\myapp.exe
        rofs_path = rofs_path.replace('\\', '/').strip('/')
        parts = rofs_path.split('/')
        filename = parts[-1]
        dir_parts = parts[:-1]

        target_dir = find_or_create_dir(root, dir_parts)

        # Check if file already exists in that directory (replace it)
        existing = None
        for f in target_dir.files:
            if f.name.lower() == filename.lower():
                existing = f
                break

        # UIDs: read first 16 bytes from file if it's a Symbian E32Image, else zeroes
        uids = file_data[:16] if len(file_data) >= 16 else (b'\x00' * 16)

        if existing:
            existing.file_data = file_data
            existing.file_size = len(file_data)
            existing.uids = uids
            replaced += 1
            tag = "REPLACE"
        else:
            new_entry = FileEntry(
                name=filename,
                uids=uids,
                att=0x20,  # archive attribute
                att_extra=0,
                name_offset=ENTRY_HDR,
                file_size=len(file_data),
                file_address=0,  # will be assigned by serialize_rofs
                file_data=file_data,
            )
            target_dir.files.append(new_entry)
            injected += 1
            tag = "ADD"

        print(f"  {tag}: {rofs_path} ({len(file_data):,} bytes)")

    new_count = count_files(root)
    print(f"Tree: {orig_count} → {new_count} files ({injected} added, {replaced} replaced)")

    new_rofs = serialize_rofs(info, root)
    new_size = len(new_rofs)
    growth = new_size - orig_size

    max_size = info['max_image_size']
    if max_size > 0 and new_size > max_size:
        print(f"WARNING: new ROFS ({new_size:,}) exceeds max_image_size ({max_size:,})")

    print(f"New ROFS: {new_size:,} bytes (growth: +{growth:,})")

    # Splice back into FPSX
    out = bytearray(data)
    # The ROFS partition must fit in its allocated space
    rofs_end_in_fpsx = offset + orig_size
    if new_size <= orig_size:
        out[offset:offset + new_size] = new_rofs
        if new_size < orig_size:
            out[offset + new_size:rofs_end_in_fpsx] = b'\xff' * (orig_size - new_size)
    else:
        # ROFS grew — check if there's room (partition allocation in FPSX)
        # We extend into padding/free space. The FPSX partition table sets the max.
        out[offset:offset + len(new_rofs)] = new_rofs
        if offset + new_size > len(out):
            print(f"ERROR: new ROFS exceeds FPSX file size", file=sys.stderr)
            sys.exit(1)

    with open(output_path, 'wb') as f:
        f.write(out)
    print(f"Written to {output_path}")

    print("\nVerifying output...")
    verify_rofs(bytes(out), offset)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)

    cmd = sys.argv[1]

    if cmd == 'verify':
        cmd_verify(sys.argv[2], sys.argv[3:])
    elif cmd == 'strip':
        if len(sys.argv) < 4:
            print("Usage: rofs_repacker.py strip <input> <output> --offset 0xN --strip-list file.txt")
            sys.exit(1)
        cmd_strip(sys.argv[2], sys.argv[3], sys.argv[4:])
    elif cmd == 'inject':
        if len(sys.argv) < 4:
            print("Usage: rofs_repacker.py inject <input> <output> --offset 0xN --add-file local:rofs")
            sys.exit(1)
        cmd_inject(sys.argv[2], sys.argv[3], sys.argv[4:])
    else:
        print(f"Unknown command: {cmd}")
        print(__doc__)
        sys.exit(1)


if __name__ == '__main__':
    main()
