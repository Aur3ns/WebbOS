#!/usr/bin/env python3
"""Extract partitions and catalog contents from Nokia BB5 FPSX CORE firmware.
Covers tasks A3-A8: SOS+CORE extraction, ROFS1 extraction, ekern disassembly prep,
and PDD/LDD inventory."""

import struct
import sys
import hashlib
import json
import os
from pathlib import Path

CORE_FPSX = None  # loaded at runtime


def read_fpsx(path):
    with open(path, 'rb') as f:
        return f.read()


# --- TRomHeader parsing (Symbian EKA2 ROM header) ---

def parse_rom_header(data, epoc_offset):
    """Parse TRomHeader at EPOCARM5ROM offset.

    The actual TRomHeader struct starts 256 bytes after EPOCARM5ROM string.
    Layout based on Symbian source (kernel/eka/include/e32rom.h):

    offset 0x00: iVersion (8 bytes: major.minor.build)
    offset 0x08: iTime (8 bytes: TInt64)
    offset 0x10: iTimeHi (4 bytes)
    offset 0x14: iRomBase (4 bytes) — virtual base address of ROM
    offset 0x18: iRomSize (4 bytes) — size of ROM
    offset 0x1C: iRomRootDirectoryList (4 bytes)
    ...

    But the EPOCARM5ROM string + padding is 256 bytes, then exception vectors,
    then the actual TRomHeader is at a known offset.
    """
    # The exception vectors are at epoc_offset + 0x100 (after 256-byte EPOC header)
    vec_offset = epoc_offset + 0x100

    # TRomHeader is typically at epoc_offset + 0x180 (after vectors + padding)
    # Let's find it by looking for the ROM base address pattern (0x80000000)
    # Search in the area after EPOCARM5ROM
    search = data[epoc_offset:epoc_offset + 0x400]

    info = {
        'epoc_offset': hex(epoc_offset),
        'epoc_string': data[epoc_offset:epoc_offset+16].decode('ascii', errors='replace'),
    }

    # Find ARM exception vectors (branch instructions: 0xEAxxxxxx or 0xEBxxxxxx)
    for off in range(0x100, 0x120, 4):
        word = struct.unpack_from('<I', search, off)[0]
        if (word >> 24) in (0xEA, 0xEB):
            info['exception_vectors_offset'] = hex(epoc_offset + off)
            break

    # Find TRomHeader by scanning for ROM base 0x80000000
    for off in range(0x140, 0x300, 4):
        val = struct.unpack_from('<I', search, off)[0]
        if val == 0x80000000:
            # This is likely iRomBase
            hdr_start = epoc_offset + off - 0x14  # iRomBase is at offset 0x14 in TRomHeader
            info['rom_header_offset'] = hex(hdr_start)

            # Parse key fields
            hdr = data[hdr_start:hdr_start + 0x200]
            info['iRomBase'] = hex(struct.unpack_from('<I', hdr, 0x14)[0])
            info['iRomSize'] = hex(struct.unpack_from('<I', hdr, 0x18)[0])
            info['iRomRootDirectoryList'] = hex(struct.unpack_from('<I', hdr, 0x1C)[0])
            info['iKernDataAddress'] = hex(struct.unpack_from('<I', hdr, 0x30)[0])
            info['iKernelLimit'] = hex(struct.unpack_from('<I', hdr, 0x34)[0])
            info['iPrimaryFile'] = hex(struct.unpack_from('<I', hdr, 0x38)[0])
            info['iSecondaryFile'] = hex(struct.unpack_from('<I', hdr, 0x3C)[0])
            info['iRomHeaderSize'] = hex(struct.unpack_from('<I', hdr, 0x48)[0])
            info['iRomSectionHeader'] = hex(struct.unpack_from('<I', hdr, 0x4C)[0])
            info['iTotalSvDataSize'] = hex(struct.unpack_from('<I', hdr, 0x50)[0])
            info['iVariantFile'] = hex(struct.unpack_from('<I', hdr, 0x54)[0])
            info['iExtensionFile'] = hex(struct.unpack_from('<I', hdr, 0x58)[0])
            info['iRelocInfo'] = hex(struct.unpack_from('<I', hdr, 0x5C)[0])
            info['iTraceMask0'] = hex(struct.unpack_from('<I', hdr, 0x68)[0])

            # ROM directory list offset
            root_dir_list = struct.unpack_from('<I', hdr, 0x1C)[0]
            rom_base = struct.unpack_from('<I', hdr, 0x14)[0]
            if root_dir_list > rom_base:
                info['root_dir_file_offset'] = hex(epoc_offset + (root_dir_list - rom_base))

            break

    return info


# --- ROFS parsing ---

ROFS_MAGIC = b'ROFx'

def find_rofs_headers(data):
    """Find all ROFx magic occurrences."""
    offsets = []
    pos = 0
    while True:
        idx = data.find(ROFS_MAGIC, pos)
        if idx < 0:
            break
        offsets.append(idx)
        pos = idx + 4
    return offsets


def parse_rofs_header(data, offset):
    """Parse ROFS header at given offset.

    TRofsHeader layout (from Symbian sources):
    0x00: magic 'ROFx' (4 bytes)
    0x04: headerSize (1 byte)
    0x05: type (1 byte)
    0x06: padding (2 bytes)
    0x08: iImageSize (4 bytes)
    0x0C: iCheckSum (4 bytes)
    0x10: iVersion (4 bytes: major.minor.build encoded)
    0x14: iTime (8 bytes)
    0x1C: iTimeHi (4 bytes)
    0x20: iDirTreeOffset (4 bytes)
    0x24: iDirTreeSize (4 bytes)
    0x28: iDirFileEntriesOffset (4 bytes)
    0x2C: iDirFileEntriesSize (4 bytes)
    """
    if offset + 0x30 > len(data):
        return None

    magic = data[offset:offset+4]
    if magic != ROFS_MAGIC:
        return None

    hdr = data[offset:offset+0x40]

    info = {
        'offset': hex(offset),
        'magic': magic.decode('ascii'),
        'headerSize': hdr[4],
        'type': hdr[5],
        'iImageSize': struct.unpack_from('<I', hdr, 0x08)[0],
        'iCheckSum': hex(struct.unpack_from('<I', hdr, 0x0C)[0]),
        'iDirTreeOffset': struct.unpack_from('<I', hdr, 0x20)[0],
        'iDirTreeSize': struct.unpack_from('<I', hdr, 0x24)[0],
        'iDirFileEntriesOffset': struct.unpack_from('<I', hdr, 0x28)[0],
        'iDirFileEntriesSize': struct.unpack_from('<I', hdr, 0x2C)[0],
    }

    return info


def walk_rofs_dir_tree(data, rofs_offset, dir_tree_offset, dir_tree_size,
                        file_entries_offset, file_entries_size):
    """Walk the ROFS directory tree and extract file listings.

    Directory tree entries (TRofsDir):
    0x00: iStructSize (2 bytes)
    0x02: padding (1 byte)
    0x03: iFirstEntryOffset (1 byte) - offset to first sub-entry
    0x04: iFileBlockAddress (4 bytes) - offset into file entries block
    0x08: iFileBlockSize (4 bytes)
    0x0C: iNameLength (1 byte)
    0x0D: name (iNameLength * 2 bytes, UTF-16LE)
    """
    files = []
    abs_dir_tree = rofs_offset + dir_tree_offset
    abs_file_entries = rofs_offset + file_entries_offset

    # Walk file entries block to list files
    if file_entries_size > 0 and abs_file_entries + file_entries_size <= len(data):
        pos = abs_file_entries
        end = abs_file_entries + file_entries_size
        safety = 0
        while pos < end and safety < 50000:
            safety += 1
            if pos + 10 > end:
                break

            # TRofsEntry:
            # 0x00: iStructSize (2 bytes)
            # 0x02: iUids (16 bytes: 4 TUid)
            # 0x12: iNameOffset (1 byte)
            # 0x13: iAtt (1 byte) - attributes
            # 0x14: iFileSize (4 bytes)
            # 0x18: iFileAddress (4 bytes) - offset from ROFS start
            # 0x1C: iAttExtra (1 byte)
            # 0x1D: iNameLength (1 byte)
            # 0x1E: name (iNameLength * 2 bytes, UTF-16LE)

            struct_size = struct.unpack_from('<H', data, pos)[0]
            if struct_size < 10 or struct_size > 1024 or pos + struct_size > end:
                break

            entry = data[pos:pos+struct_size]
            if len(entry) < 0x1E:
                pos += struct_size
                continue

            file_size = struct.unpack_from('<I', entry, 0x14)[0]
            file_addr = struct.unpack_from('<I', entry, 0x18)[0]
            name_len = entry[0x1D] if len(entry) > 0x1D else 0
            att = entry[0x13] if len(entry) > 0x13 else 0

            name = ''
            if name_len > 0 and 0x1E + name_len * 2 <= len(entry):
                try:
                    name = entry[0x1E:0x1E + name_len * 2].decode('utf-16-le', errors='replace')
                except:
                    name = f"<decode_error_at_{hex(pos)}>"

            if name and name_len > 0:
                ext = name.rsplit('.', 1)[-1].lower() if '.' in name else ''
                files.append({
                    'name': name,
                    'size': file_size,
                    'address': hex(file_addr),
                    'attributes': hex(att),
                    'extension': ext,
                })

            pos += struct_size

    return files


def extract_rofs_files(data, rofs_offset, rofs_info):
    """Extract file listing from a ROFS image."""
    return walk_rofs_dir_tree(
        data, rofs_offset,
        rofs_info['iDirTreeOffset'],
        rofs_info['iDirTreeSize'],
        rofs_info['iDirFileEntriesOffset'],
        rofs_info['iDirFileEntriesSize'],
    )


# --- E32Image detection ---

def find_e32_images(data, search_start, search_end, max_find=500):
    """Find E32Image headers by searching for the uid1 magic.

    E32Image uid1 = 0x10000079 (DLL) or 0x1000007A (EXE)
    """
    results = []
    pos = search_start
    dll_magic = struct.pack('<I', 0x10000079)
    exe_magic = struct.pack('<I', 0x1000007A)

    while pos < search_end and len(results) < max_find:
        # Search for either magic
        idx_dll = data.find(dll_magic, pos, search_end)
        idx_exe = data.find(exe_magic, pos, search_end)

        if idx_dll < 0 and idx_exe < 0:
            break

        if idx_dll < 0:
            idx = idx_exe
            img_type = 'EXE'
        elif idx_exe < 0:
            idx = idx_dll
            img_type = 'DLL'
        elif idx_dll < idx_exe:
            idx = idx_dll
            img_type = 'DLL'
        else:
            idx = idx_exe
            img_type = 'EXE'

        # Quick validation: uid2 and uid3 should be non-zero plausible values
        if idx + 12 <= search_end:
            uid2 = struct.unpack_from('<I', data, idx + 4)[0]
            uid3 = struct.unpack_from('<I', data, idx + 8)[0]
            # uid2 should be in plausible range
            if 0x10000000 <= uid2 <= 0x2FFFFFFF or uid2 == 0:
                results.append({
                    'offset': hex(idx),
                    'type': img_type,
                    'uid1': hex(struct.unpack_from('<I', data, idx)[0]),
                    'uid2': hex(uid2),
                    'uid3': hex(uid3),
                })

        pos = idx + 4

    return results


# --- Main extraction ---

def classify_driver(name):
    """Classify a file as PDD, LDD, EXE, DLL, or other based on extension."""
    ext = name.rsplit('.', 1)[-1].lower() if '.' in name else ''
    name_lower = name.lower()

    if ext == 'pdd' or '.pdd' in name_lower:
        return 'PDD'
    elif ext == 'ldd' or '.ldd' in name_lower:
        return 'LDD'
    elif ext == 'exe':
        return 'EXE'
    elif ext == 'dll':
        return 'DLL'
    elif ext in ('rsc', 'r01', 'r02', 'r03', 'r04', 'r05'):
        return 'RSC'
    elif ext in ('esk', 'cmi', 'ini', 'cfg', 'xml', 'txt'):
        return 'CONFIG'
    elif ext in ('mbm', 'mif', 'svg', 'svgt', 'gif', 'png', 'jpg', 'bmp'):
        return 'MEDIA'
    else:
        return 'OTHER'


def main():
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <core.fpsx> [--output-dir <dir>]")
        sys.exit(1)

    fpsx_path = Path(sys.argv[1])
    output_dir = Path(sys.argv[3]) if '--output-dir' in sys.argv else Path('Build-Artifacts/n8-firmware')
    output_dir.mkdir(parents=True, exist_ok=True)

    print(f"=== FPSX Extractor — {fpsx_path.name} ===")
    print(f"Output: {output_dir}")
    print()

    data = read_fpsx(fpsx_path)
    file_size = len(data)

    # === A3: Extract SOS+CORE (kernel) ===
    print("--- A3: SOS+CORE Kernel Extraction ---")

    epoc_idx = data.find(b'EPOCARM5ROM')
    if epoc_idx < 0:
        print("ERROR: EPOCARM5ROM not found")
        sys.exit(1)

    print(f"  EPOCARM5ROM at: {hex(epoc_idx)}")
    rom_info = parse_rom_header(data, epoc_idx)
    for k, v in rom_info.items():
        print(f"  {k}: {v}")

    # Save ROM header info
    with open(output_dir / 'rom_header.json', 'w') as f:
        json.dump(rom_info, f, indent=2)
    print(f"  Saved: {output_dir / 'rom_header.json'}")
    print()

    # === A4: Extract ROFS1 file listing ===
    print("--- A4: ROFS1 Extraction ---")

    rofs_offsets = find_rofs_headers(data)
    print(f"  Found {len(rofs_offsets)} ROFS headers at: {[hex(o) for o in rofs_offsets]}")

    all_rofs_files = {}
    for i, rofs_off in enumerate(rofs_offsets):
        rofs_info = parse_rofs_header(data, rofs_off)
        if rofs_info is None:
            continue

        label = f"ROFS_{i}"
        print(f"\n  {label} at {hex(rofs_off)}:")
        print(f"    Image size: {rofs_info['iImageSize']:,} bytes ({rofs_info['iImageSize']/(1024*1024):.1f} MB)")
        print(f"    DirTree: offset={rofs_info['iDirTreeOffset']}, size={rofs_info['iDirTreeSize']}")
        print(f"    FileEntries: offset={rofs_info['iDirFileEntriesOffset']}, size={rofs_info['iDirFileEntriesSize']}")

        files = extract_rofs_files(data, rofs_off, rofs_info)
        print(f"    Files found: {len(files)}")

        if files:
            all_rofs_files[label] = {
                'header': rofs_info,
                'files': files,
            }

            # Save file listing as TSV
            tsv_path = output_dir / f'{label.lower()}_manifest.tsv'
            with open(tsv_path, 'w') as f:
                f.write("Name\tSize\tAddress\tType\tExtension\n")
                for fi in sorted(files, key=lambda x: x['name'].lower()):
                    ftype = classify_driver(fi['name'])
                    f.write(f"{fi['name']}\t{fi['size']}\t{fi['address']}\t{ftype}\t{fi['extension']}\n")
            print(f"    Saved: {tsv_path}")

            # Print type summary
            type_counts = {}
            for fi in files:
                t = classify_driver(fi['name'])
                type_counts[t] = type_counts.get(t, 0) + 1
            print(f"    Types: {dict(sorted(type_counts.items()))}")

    print()

    # === A7: Find E32 images in ROM area ===
    print("--- A7: E32Image Detection (kernel area) ---")

    # Search in SOS+CORE area: from EPOCARM5ROM to +10MB (reasonable ROM size)
    search_end = min(epoc_idx + 10 * 1024 * 1024, file_size)
    e32_images = find_e32_images(data, epoc_idx, search_end)
    print(f"  Found {len(e32_images)} E32 images in kernel area")

    exe_count = sum(1 for e in e32_images if e['type'] == 'EXE')
    dll_count = sum(1 for e in e32_images if e['type'] == 'DLL')
    print(f"  EXE: {exe_count}, DLL: {dll_count}")

    # Save E32 image list
    e32_path = output_dir / 'e32_images_core.json'
    with open(e32_path, 'w') as f:
        json.dump(e32_images, f, indent=2)
    print(f"  Saved: {e32_path}")
    print()

    # === A8: PDD/LDD Inventory ===
    print("--- A8: PDD/LDD Driver Inventory ---")

    all_drivers = {'PDD': [], 'LDD': []}
    all_exes = []
    all_dlls = []

    for label, rofs_data in all_rofs_files.items():
        for fi in rofs_data['files']:
            ftype = classify_driver(fi['name'])
            if ftype == 'PDD':
                all_drivers['PDD'].append(fi['name'])
            elif ftype == 'LDD':
                all_drivers['LDD'].append(fi['name'])
            elif ftype == 'EXE':
                all_exes.append(fi['name'])
            elif ftype == 'DLL':
                all_dlls.append(fi['name'])

    print(f"  PDD (Physical Device Drivers): {len(all_drivers['PDD'])}")
    for d in sorted(all_drivers['PDD']):
        print(f"    {d}")

    print(f"\n  LDD (Logical Device Drivers): {len(all_drivers['LDD'])}")
    for d in sorted(all_drivers['LDD']):
        print(f"    {d}")

    print(f"\n  EXE: {len(all_exes)}")
    print(f"  DLL: {len(all_dlls)}")

    # Save driver inventory
    inv_path = output_dir / 'driver_inventory.json'
    inventory = {
        'PDD': sorted(all_drivers['PDD']),
        'LDD': sorted(all_drivers['LDD']),
        'EXE': sorted(all_exes),
        'DLL': sorted(all_dlls),
        'total_files': sum(len(r['files']) for r in all_rofs_files.values()),
    }
    with open(inv_path, 'w') as f:
        json.dump(inventory, f, indent=2)
    print(f"\n  Saved: {inv_path}")

    # === Summary ===
    print("\n=== SUMMARY ===")
    print(f"  EPOCARM5ROM kernel at: {hex(epoc_idx)}")
    print(f"  ROFS images found: {len(rofs_offsets)}")
    total_files = sum(len(r['files']) for r in all_rofs_files.values())
    print(f"  Total files in ROFS: {total_files}")
    print(f"  E32 images in kernel: {len(e32_images)} ({exe_count} EXE, {dll_count} DLL)")
    print(f"  Drivers: {len(all_drivers['PDD'])} PDD, {len(all_drivers['LDD'])} LDD")
    print(f"  Output directory: {output_dir}")


if __name__ == '__main__':
    main()
