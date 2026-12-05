#!/usr/bin/env python3
"""Nokia BB5 FPSX Firmware Toolkit — comprehensive flash image analysis and modification.

Subcommands:
  info              Show header, TOC NAND partition map, data signatures, NALO markers
  verify            CRC32 verification against VPL file or expected value
  extract           Extract all discoverable partitions/images to a directory
  extract-partition Extract a single named partition or data region
  replace           Replace a partition/ROM region in-place and recompute CRC32
  nalo              Full NALO signature block analysis
  vpl               VPL file operations (show, verify, update)

Targets: Nokia N8 (RM-596) and Nokia N95 (RM-159) BB5 Elf2flash images.
"""

import argparse
import hashlib
import json
import os
import struct
import sys
import zlib
from pathlib import Path

# ── Constants ──────────────────────────────────────────────────────────────────

FPSX_MAGIC = b'\xb2\x00\x00\x02'
TOC_SENTINEL = b'\xff' * 12
ROFS_MAGIC = b'ROFx'
NALO_MAGIC = b'NALO'
EPOC_MAGIC = b'EPOCARM5ROM'
E32_DLL_UID1 = 0x10000079
E32_EXE_UID1 = 0x1000007A

BLOCK_SIZE = 512  # NAND block size for address calculations


# ── Low-level parsers ─────────────────────────────────────────────────────────

def parse_header(data):
    """Parse Elf2flash header from first 256 bytes."""
    info = {'magic': data[:4].hex()}
    hdr = data[:256]

    for label, pattern in [
        ('elf2flash_version', b'Elf2flash'),
        ('cmt_pi', b'CMT PI'),
        ('xsr_version', b'XSR'),
    ]:
        idx = hdr.find(pattern)
        if idx < 0:
            continue
        end = idx + 32
        for e in range(idx, min(idx + 32, 256)):
            if hdr[e] in (0, 0x0a):
                end = e
                break
        info[label] = hdr[idx:end].decode('ascii', errors='replace').strip()

    if hdr.find(b'BB5') >= 0:
        info['platform'] = 'BB5'

    return info


def find_toc_nand(data, search_limit=0x4000):
    """Locate TOC NAND by finding RAP3NAND (first partition entry)."""
    idx = data[:search_limit].find(b'RAP3NAND')
    return (idx - 7) if idx >= 0 else None


def parse_toc_entry(data, offset):
    """Parse one 32-byte TOC NAND entry.

    Layout:
      [0:7]   flags_prefix
      [7:19]  name (12 bytes, null-padded ASCII)
      [19:23] start_block (LE uint32)
      [23:27] size_blocks (LE uint32)
      [27:32] flags_suffix
    """
    if offset + 32 > len(data):
        return None

    raw = data[offset:offset + 32]
    name_raw = raw[7:19]

    if name_raw == TOC_SENTINEL or all(b == 0xff for b in name_raw):
        return None

    null = name_raw.find(b'\x00')
    name = (name_raw[:null] if null >= 0 else name_raw).decode('ascii', errors='replace')
    if not name or not name[0].isalpha():
        return None

    return {
        'name': name,
        'start_block': struct.unpack_from('<I', raw, 19)[0],
        'size_blocks': struct.unpack_from('<I', raw, 23)[0],
        'flags_prefix': raw[:7].hex(),
        'flags_suffix': raw[27:32].hex(),
        'raw_hex': raw.hex(),
        'toc_offset': offset,
    }


def parse_toc(data, toc_start, max_entries=64):
    """Parse all TOC NAND entries."""
    entries = []
    for i in range(max_entries):
        e = parse_toc_entry(data, toc_start + i * 32)
        if e is None:
            break
        entries.append(e)
    return entries


def find_nalo_blocks(data, limit=None):
    """Find all NALO signature blocks in the file."""
    end = limit or len(data)
    blocks = []
    pos = 0
    while pos < end:
        idx = data.find(NALO_MAGIC, pos, end)
        if idx < 0:
            break
        block_data = data[idx:idx + 128] if idx + 128 <= len(data) else data[idx:]
        flags = struct.unpack_from('<I', block_data, 4)[0] if len(block_data) >= 8 else 0
        blocks.append({
            'offset': idx,
            'flags': flags,
            'header_hex': block_data[:32].hex(),
        })
        pos = idx + 4
    return blocks


def find_data_signatures(data):
    """Locate key data structures by signature scanning."""
    sigs = {}

    epoc_idx = data.find(EPOC_MAGIC)
    if epoc_idx >= 0:
        sigs['EPOCARM5ROM'] = epoc_idx

    rofs_offsets = []
    pos = 0
    while True:
        idx = data.find(ROFS_MAGIC, pos)
        if idx < 0:
            break
        rofs_offsets.append(idx)
        pos = idx + 4
    if rofs_offsets:
        sigs['ROFx'] = rofs_offsets

    return sigs


def parse_rom_header(data, epoc_offset):
    """Parse TRomHeader at EPOCARM5ROM location."""
    info = {
        'epoc_offset': epoc_offset,
        'epoc_string': data[epoc_offset:epoc_offset + 16].decode('ascii', errors='replace').rstrip('\x00'),
    }

    search = data[epoc_offset:epoc_offset + 0x400]
    for off in range(0x140, 0x300, 4):
        if off + 4 > len(search):
            break
        val = struct.unpack_from('<I', search, off)[0]
        if val == 0x80000000:
            hdr_start = epoc_offset + off - 0x14
            hdr = data[hdr_start:hdr_start + 0x200]
            info['rom_header_offset'] = hdr_start
            info['iRomBase'] = struct.unpack_from('<I', hdr, 0x14)[0]
            info['iRomSize'] = struct.unpack_from('<I', hdr, 0x18)[0]
            info['iRomRootDirectoryList'] = struct.unpack_from('<I', hdr, 0x1C)[0]
            info['iKernDataAddress'] = struct.unpack_from('<I', hdr, 0x30)[0]
            info['iKernelLimit'] = struct.unpack_from('<I', hdr, 0x34)[0]
            info['iPrimaryFile'] = struct.unpack_from('<I', hdr, 0x38)[0]
            info['iSecondaryFile'] = struct.unpack_from('<I', hdr, 0x3C)[0]
            info['iRomHeaderSize'] = struct.unpack_from('<I', hdr, 0x48)[0]
            info['iVariantFile'] = struct.unpack_from('<I', hdr, 0x54)[0]
            info['iExtensionFile'] = struct.unpack_from('<I', hdr, 0x58)[0]
            break

    return info


def parse_rofs_header(data, offset):
    """Parse ROFS header at given offset."""
    if offset + 0x30 > len(data) or data[offset:offset + 4] != ROFS_MAGIC:
        return None
    hdr = data[offset:offset + 0x40]
    return {
        'offset': offset,
        'headerSize': hdr[4],
        'type': hdr[5],
        'iImageSize': struct.unpack_from('<I', hdr, 0x08)[0],
        'iCheckSum': struct.unpack_from('<I', hdr, 0x0C)[0],
        'iDirTreeOffset': struct.unpack_from('<I', hdr, 0x20)[0],
        'iDirTreeSize': struct.unpack_from('<I', hdr, 0x24)[0],
        'iDirFileEntriesOffset': struct.unpack_from('<I', hdr, 0x28)[0],
        'iDirFileEntriesSize': struct.unpack_from('<I', hdr, 0x2C)[0],
    }


def walk_rofs_file_entries(data, rofs_offset, file_entries_offset, file_entries_size):
    """Walk ROFS file entries block and return file listings."""
    files = []
    abs_start = rofs_offset + file_entries_offset
    abs_end = abs_start + file_entries_size
    if abs_end > len(data):
        abs_end = len(data)

    pos = abs_start
    safety = 0
    while pos < abs_end and safety < 50000:
        safety += 1
        if pos + 0x1E > abs_end:
            break

        struct_size = struct.unpack_from('<H', data, pos)[0]
        if struct_size < 0x1E or struct_size > 1024 or pos + struct_size > abs_end:
            break

        entry = data[pos:pos + struct_size]
        file_size = struct.unpack_from('<I', entry, 0x14)[0]
        file_addr = struct.unpack_from('<I', entry, 0x18)[0]
        att = entry[0x13]
        name_len = entry[0x1D]

        name = ''
        if name_len > 0 and 0x1E + name_len * 2 <= len(entry):
            try:
                name = entry[0x1E:0x1E + name_len * 2].decode('utf-16-le', errors='replace')
            except Exception:
                name = f'<decode_error_{hex(pos)}>'

        if name:
            ext = name.rsplit('.', 1)[-1].lower() if '.' in name else ''
            files.append({
                'name': name,
                'size': file_size,
                'address': file_addr,
                'attributes': att,
                'extension': ext,
            })
        pos += struct_size

    return files


def classify_file(name):
    """Classify a file by extension into PDD/LDD/EXE/DLL/RSC/CONFIG/MEDIA/OTHER."""
    ext = name.rsplit('.', 1)[-1].lower() if '.' in name else ''
    n = name.lower()
    if ext == 'pdd' or '.pdd' in n:
        return 'PDD'
    if ext == 'ldd' or '.ldd' in n:
        return 'LDD'
    if ext == 'exe':
        return 'EXE'
    if ext == 'dll':
        return 'DLL'
    if ext in ('rsc', 'r01', 'r02', 'r03', 'r04', 'r05'):
        return 'RSC'
    if ext in ('esk', 'cmi', 'ini', 'cfg', 'xml', 'txt'):
        return 'CONFIG'
    if ext in ('mbm', 'mif', 'svg', 'svgt', 'gif', 'png', 'jpg', 'bmp'):
        return 'MEDIA'
    return 'OTHER'


# ── Hash/CRC helpers ──────────────────────────────────────────────────────────

def compute_crc32_file(filepath):
    """CRC32 of a file (streaming, matches Nokia VPL convention)."""
    crc = 0
    with open(filepath, 'rb') as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            crc = zlib.crc32(chunk, crc)
    return crc & 0xFFFFFFFF


def compute_crc32_data(data):
    return zlib.crc32(data) & 0xFFFFFFFF


def compute_sha256_file(filepath):
    h = hashlib.sha256()
    with open(filepath, 'rb') as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


# ── VPL parsing ───────────────────────────────────────────────────────────────

import re

def parse_vpl(vpl_text):
    """Extract file entries from VPL XML."""
    entries = []
    for block in re.findall(r'<File>(.*?)</File>', vpl_text, re.DOTALL):
        entry = {}
        for tag in ('Name', 'FileType', 'FileSubType', 'Crc', 'Signed',
                     'Optional', 'EnableCRCVerification'):
            m = re.search(rf'<{tag}>(.*?)</{tag}>', block)
            if m:
                entry[tag] = m.group(1).strip()
        if 'Name' in entry:
            entries.append(entry)
    return entries


def find_vpl_for_fpsx(fpsx_path):
    """Auto-discover VPL file in the same directory as an FPSX."""
    for f in fpsx_path.parent.glob('*.vpl'):
        return f
    return None


def update_crc_in_vpl(vpl_text, name_pattern, new_crc_hex):
    """Replace CRC value for matching file entry in VPL XML."""
    def replacer(match):
        block = match.group(0)
        if name_pattern.lower() in block.lower():
            old = re.search(r'<Crc>(.*?)</Crc>', block)
            if old:
                block = block.replace(
                    f'<Crc>{old.group(1).strip()}</Crc>',
                    f'<Crc>{new_crc_hex}</Crc>'
                )
        return block
    return re.sub(r'<File>.*?</File>', replacer, vpl_text, flags=re.DOTALL)


# ── Subcommand: info ──────────────────────────────────────────────────────────

def cmd_info(args):
    """Show comprehensive FPSX information."""
    fpsx = Path(args.fpsx)
    data = fpsx.read_bytes()
    fsize = len(data)

    print(f"=== FPSX Info: {fpsx.name} ===")
    print(f"File size: {fsize:,} bytes ({fsize / (1024*1024):.1f} MB)")
    print()

    # Header
    hdr = parse_header(data)
    print("── Header ──")
    for k, v in hdr.items():
        print(f"  {k}: {v}")
    print()

    # CRC32 + SHA256
    crc = compute_crc32_data(data)
    sha = hashlib.sha256(data).hexdigest()
    print("── Integrity ──")
    print(f"  CRC32:  {crc:08x}")
    print(f"  SHA256: {sha}")

    vpl = find_vpl_for_fpsx(fpsx)
    if vpl:
        vpl_entries = parse_vpl(vpl.read_text(encoding='utf-8'))
        for e in vpl_entries:
            if fpsx.name.lower() in e.get('Name', '').lower():
                expected = e['Crc'].lower()
                match = f"{crc:08x}" == expected
                print(f"  VPL expected: {expected}  {'MATCH' if match else 'MISMATCH!'}")
                break
    print()

    # TOC NAND
    toc_start = find_toc_nand(data)
    if toc_start is None:
        print("── TOC NAND: NOT FOUND ──")
    else:
        entries = parse_toc(data, toc_start)
        print(f"── TOC NAND ({len(entries)} partitions, starts at 0x{toc_start:x}) ──")
        print(f"  {'#':<3} {'Name':<16} {'Start':>12} {'Size':>12} {'Size (dec)':>12} {'Flags'}")
        print(f"  {'─'*3} {'─'*16} {'─'*12} {'─'*12} {'─'*12} {'─'*20}")
        for i, e in enumerate(entries):
            sb = e['start_block']
            szb = e['size_blocks']
            flags = e['flags_prefix']
            if flags != '00000000000000':
                flags_str = flags
            else:
                flags_str = '—'
            print(f"  {i:<3} {e['name']:<16} 0x{sb:08x}   0x{szb:08x}   {szb:>12,}   {flags_str}")
        print()

    # Data signatures
    sigs = find_data_signatures(data)
    print("── Data Signatures ──")
    if 'EPOCARM5ROM' in sigs:
        off = sigs['EPOCARM5ROM']
        print(f"  EPOCARM5ROM (Symbian kernel): 0x{off:08x}")
        rom = parse_rom_header(data, off)
        if 'iRomBase' in rom:
            print(f"    iRomBase: 0x{rom['iRomBase']:08x}")
            print(f"    iRomSize: 0x{rom['iRomSize']:08x} ({rom['iRomSize']:,} bytes)")
    if 'ROFx' in sigs:
        for i, off in enumerate(sigs['ROFx']):
            rofs = parse_rofs_header(data, off)
            if rofs:
                print(f"  ROFx[{i}] at 0x{off:08x}: {rofs['iImageSize']:,} bytes (type={rofs['type']})")
    print()

    # NALO summary
    nalo_blocks = find_nalo_blocks(data)
    print(f"── NALO Blocks: {len(nalo_blocks)} found ──")
    if nalo_blocks and len(nalo_blocks) >= 2:
        spacings = [nalo_blocks[i+1]['offset'] - nalo_blocks[i]['offset']
                     for i in range(min(len(nalo_blocks) - 1, 10))]
        common = max(set(spacings), key=spacings.count) if spacings else 0
        print(f"  Common spacing: {common} bytes (0x{common:x})")
        print(f"  First: 0x{nalo_blocks[0]['offset']:08x}  Last: 0x{nalo_blocks[-1]['offset']:08x}")
    print()

    # JSON output
    if args.json:
        result = {
            'file': str(fpsx),
            'file_size': fsize,
            'header': hdr,
            'crc32': f"{crc:08x}",
            'sha256': sha,
            'toc_start': hex(toc_start) if toc_start else None,
            'partitions': [{k: (hex(v) if k == 'toc_offset' else v)
                           for k, v in e.items()} for e in entries] if toc_start else [],
            'signatures': {k: (hex(v) if isinstance(v, int) else [hex(x) for x in v])
                          for k, v in sigs.items()},
            'nalo_count': len(nalo_blocks),
        }
        out = fpsx.with_suffix('.info.json')
        out.write_text(json.dumps(result, indent=2))
        print(f"JSON saved: {out}")


# ── Subcommand: verify ────────────────────────────────────────────────────────

def cmd_verify(args):
    """Verify FPSX CRC32 against VPL or explicit value."""
    fpsx = Path(args.fpsx)
    crc = compute_crc32_file(fpsx)
    sha = compute_sha256_file(fpsx)
    fsize = fpsx.stat().st_size

    print(f"File:   {fpsx.name}")
    print(f"Size:   {fsize:,} bytes")
    print(f"CRC32:  {crc:08x}")
    print(f"SHA256: {sha}")

    if args.expected:
        expected = args.expected.lower().replace('0x', '')
        match = f"{crc:08x}" == expected
        print(f"\nExpected: {expected}")
        print(f"Result:   {'PASS — CRC32 matches' if match else 'FAIL — CRC32 mismatch!'}")
        return 0 if match else 1

    vpl_path = Path(args.vpl) if args.vpl else find_vpl_for_fpsx(fpsx)
    if vpl_path and vpl_path.exists():
        print(f"\nVPL: {vpl_path.name}")
        vpl_entries = parse_vpl(vpl_path.read_text(encoding='utf-8'))
        vpl_dir = vpl_path.parent

        all_ok = True
        checked = 0
        for e in vpl_entries:
            name = e.get('Name', '')
            expected_crc = e.get('Crc', '').lower()
            if not expected_crc:
                continue

            fp = vpl_dir / name
            if not fp.exists():
                candidates = list(vpl_dir.glob(f"*{Path(name).stem}*"))
                fp = next((c for c in candidates if c.suffix in ('.fpsx', '.dcp') and c.is_file()), None)
                if not fp:
                    if '.fpsx' in name.lower():
                        print(f"  {name:<55} NOT FOUND")
                    continue

            actual = f"{compute_crc32_file(fp):08x}"
            ok = actual == expected_crc
            if not ok:
                all_ok = False
            checked += 1
            status = 'OK' if ok else 'MISMATCH'
            print(f"  {fp.name:<55} expected={expected_crc} actual={actual} [{status}]")

        print(f"\n{'All' if all_ok else 'NOT all'} {checked} verified files match.")
        return 0 if all_ok else 1

    print("\nNo VPL found and no --expected given. CRC32 computed but not verified.")
    return 0


# ── Subcommand: extract ───────────────────────────────────────────────────────

def cmd_extract(args):
    """Extract all discoverable partitions/images from FPSX."""
    fpsx = Path(args.fpsx)
    data = fpsx.read_bytes()
    out_dir = Path(args.output) if args.output else fpsx.parent / 'extracted_toolkit'
    out_dir.mkdir(parents=True, exist_ok=True)

    print(f"=== Extract: {fpsx.name} → {out_dir}/ ===\n")

    sigs = find_data_signatures(data)
    manifest = []

    # Extract EPOCARM5ROM (SOS+CORE kernel)
    if 'EPOCARM5ROM' in sigs:
        epoc_off = sigs['EPOCARM5ROM']
        rom = parse_rom_header(data, epoc_off)
        rom_size = rom.get('iRomSize', 0)
        if rom_size > 0 and epoc_off + rom_size <= len(data):
            rom_data = data[epoc_off:epoc_off + rom_size]
        else:
            # Fallback: extract until next signature or large 0xFF run
            scan_end = min(epoc_off + 20 * 1024 * 1024, len(data))
            rom_data = data[epoc_off:scan_end]
            rom_size = len(rom_data)

        out_path = out_dir / 'SOS_CORE_kernel.bin'
        out_path.write_bytes(rom_data)
        crc = compute_crc32_data(rom_data)
        sha = hashlib.sha256(rom_data).hexdigest()
        manifest.append({
            'name': 'SOS+CORE',
            'type': 'EPOCARM5ROM',
            'file': out_path.name,
            'offset': epoc_off,
            'size': len(rom_data),
            'crc32': f"{crc:08x}",
            'sha256': sha,
        })
        print(f"  SOS+CORE kernel: {len(rom_data):,} bytes → {out_path.name}")

    # Extract ROFS images
    if 'ROFx' in sigs:
        for i, rofs_off in enumerate(sigs['ROFx']):
            rofs_info = parse_rofs_header(data, rofs_off)
            if rofs_info is None:
                continue

            img_size = rofs_info['iImageSize']
            if img_size <= 0 or rofs_off + img_size > len(data):
                img_size = min(len(data) - rofs_off, 128 * 1024 * 1024)

            rofs_data = data[rofs_off:rofs_off + img_size]
            label = f'ROFS_{i}'
            out_path = out_dir / f'{label}.bin'
            out_path.write_bytes(rofs_data)
            crc = compute_crc32_data(rofs_data)
            sha = hashlib.sha256(rofs_data).hexdigest()
            manifest.append({
                'name': label,
                'type': 'ROFx',
                'file': out_path.name,
                'offset': rofs_off,
                'size': len(rofs_data),
                'crc32': f"{crc:08x}",
                'sha256': sha,
            })
            print(f"  {label}: {len(rofs_data):,} bytes (type={rofs_info['type']}) → {out_path.name}")

            # Extract ROFS file listing
            files = walk_rofs_file_entries(
                data, rofs_off,
                rofs_info['iDirFileEntriesOffset'],
                rofs_info['iDirFileEntriesSize'],
            )
            if files:
                tsv_path = out_dir / f'{label}_manifest.tsv'
                with open(tsv_path, 'w') as f:
                    f.write("Name\tSize\tAddress\tType\tExtension\n")
                    for fi in sorted(files, key=lambda x: x['name'].lower()):
                        ftype = classify_file(fi['name'])
                        f.write(f"{fi['name']}\t{fi['size']}\t0x{fi['address']:08x}\t{ftype}\t{fi['extension']}\n")
                print(f"    File manifest: {len(files)} entries → {tsv_path.name}")

                # Extract individual files from ROFS if requested
                if args.rofs_files:
                    rofs_files_dir = out_dir / label
                    rofs_files_dir.mkdir(exist_ok=True)
                    extracted_count = 0
                    for fi in files:
                        addr = fi['address']
                        sz = fi['size']
                        abs_addr = rofs_off + addr
                        if sz > 0 and abs_addr + sz <= len(data):
                            safe_name = fi['name'].replace('\\', '_').replace('/', '_')
                            fpath = rofs_files_dir / safe_name
                            fpath.write_bytes(data[abs_addr:abs_addr + sz])
                            extracted_count += 1
                    print(f"    Extracted {extracted_count} individual files → {label}/")

    # Extract NALO block region
    nalo_blocks = find_nalo_blocks(data)
    if nalo_blocks:
        first = nalo_blocks[0]['offset']
        last = nalo_blocks[-1]['offset']
        # NALO blocks are ~128 bytes each; extract the region
        nalo_end = last + 256
        if nalo_end > len(data):
            nalo_end = len(data)
        nalo_data = data[first:nalo_end]
        out_path = out_dir / 'nalo_region.bin'
        out_path.write_bytes(nalo_data)
        manifest.append({
            'name': 'NALO_region',
            'type': 'NALO',
            'file': out_path.name,
            'offset': first,
            'size': len(nalo_data),
            'block_count': len(nalo_blocks),
        })
        print(f"  NALO region: {len(nalo_data):,} bytes ({len(nalo_blocks)} blocks) → {out_path.name}")

    # Driver inventory
    all_drivers = {'PDD': [], 'LDD': [], 'EXE': [], 'DLL': []}
    for entry in manifest:
        if entry['type'] == 'ROFx':
            tsv_file = out_dir / entry['file'].replace('.bin', '_manifest.tsv')
            if tsv_file.exists():
                for line in tsv_file.read_text().strip().split('\n')[1:]:
                    parts = line.split('\t')
                    if len(parts) >= 4 and parts[3] in all_drivers:
                        all_drivers[parts[3]].append(parts[0])

    inv_path = out_dir / 'driver_inventory.json'
    inventory = {k: sorted(set(v)) for k, v in all_drivers.items()}
    inventory['total_drivers'] = len(inventory['PDD']) + len(inventory['LDD'])
    inv_path.write_text(json.dumps(inventory, indent=2))
    print(f"\n  Driver inventory: {inventory['total_drivers']} drivers → {inv_path.name}")

    # Save manifest
    manifest_path = out_dir / 'extraction_manifest.json'
    manifest_path.write_text(json.dumps(manifest, indent=2))
    print(f"  Manifest: {manifest_path.name}")

    print(f"\nExtracted {len(manifest)} regions to {out_dir}/")


# ── Subcommand: extract-partition ─────────────────────────────────────────────

def cmd_extract_partition(args):
    """Extract a single named partition or data region."""
    fpsx = Path(args.fpsx)
    data = fpsx.read_bytes()
    name = args.name.upper()

    sigs = find_data_signatures(data)

    # Match by known signatures
    if name in ('SOS+CORE', 'CORE', 'KERNEL', 'EPOCARM5ROM'):
        if 'EPOCARM5ROM' not in sigs:
            print(f"ERROR: EPOCARM5ROM signature not found in {fpsx.name}")
            return 1
        epoc_off = sigs['EPOCARM5ROM']
        rom = parse_rom_header(data, epoc_off)
        rom_size = rom.get('iRomSize', 0)
        if rom_size > 0 and epoc_off + rom_size <= len(data):
            region = data[epoc_off:epoc_off + rom_size]
        else:
            region = data[epoc_off:min(epoc_off + 20*1024*1024, len(data))]

        out = Path(args.output) if args.output else Path(f'SOS_CORE_{fpsx.stem}.bin')
        out.write_bytes(region)
        print(f"Extracted SOS+CORE: {len(region):,} bytes → {out}")
        print(f"  CRC32: {compute_crc32_data(region):08x}")
        return 0

    if name.startswith('ROFS') or name in ('SOS,ROFS1', 'SOS,ROFS2', 'SOS,ROFS3'):
        if 'ROFx' not in sigs:
            print(f"ERROR: No ROFx signatures found in {fpsx.name}")
            return 1

        # Determine which ROFS index
        idx = 0
        for c in name:
            if c.isdigit():
                idx = int(c) - 1
                break

        rofs_offsets = sigs['ROFx']
        if idx >= len(rofs_offsets):
            print(f"ERROR: ROFS index {idx} not found (have {len(rofs_offsets)} ROFS images)")
            return 1

        rofs_off = rofs_offsets[idx]
        rofs_info = parse_rofs_header(data, rofs_off)
        if not rofs_info:
            print(f"ERROR: failed to parse ROFS header at 0x{rofs_off:x}")
            return 1

        region = data[rofs_off:rofs_off + rofs_info['iImageSize']]
        out = Path(args.output) if args.output else Path(f'ROFS{idx+1}_{fpsx.stem}.bin')
        out.write_bytes(region)
        print(f"Extracted ROFS{idx+1}: {len(region):,} bytes → {out}")
        print(f"  CRC32: {compute_crc32_data(region):08x}")
        return 0

    # Try matching a TOC entry name and extracting raw data
    toc_start = find_toc_nand(data)
    if toc_start:
        entries = parse_toc(data, toc_start)
        matches = [e for e in entries if e['name'].upper() == name or
                   e['name'].upper().replace('+', '').replace(',', '').replace('*', '').replace('-', '') ==
                   name.replace('+', '').replace(',', '').replace('*', '').replace('-', '')]
        if matches:
            e = matches[0]
            print(f"Found TOC entry: {e['name']}")
            print(f"  NAND start_block: 0x{e['start_block']:08x}")
            print(f"  NAND size_blocks: 0x{e['size_blocks']:08x} ({e['size_blocks']:,} bytes)")
            print(f"  NOTE: TOC offsets are NAND addresses, not file offsets.")
            print(f"  Use signature-based extraction (SOS+CORE, ROFS1, etc.) for data extraction.")
            return 0

    print(f"ERROR: partition '{name}' not found. Known names: SOS+CORE, ROFS1, ROFS2, ROFS3")
    toc_start = find_toc_nand(data)
    if toc_start:
        entries = parse_toc(data, toc_start)
        print(f"TOC entries: {', '.join(e['name'] for e in entries)}")
    return 1


# ── Subcommand: replace ──────────────────────────────────────────────────────

def cmd_replace(args):
    """Replace a partition/ROM region in FPSX and recompute CRC32."""
    fpsx = Path(args.fpsx)
    replacement = Path(args.replacement)
    output = Path(args.output)

    data = bytearray(fpsx.read_bytes())
    rep_data = replacement.read_bytes()
    original_crc = compute_crc32_data(bytes(data))

    print(f"Input:  {fpsx.name} ({len(data):,} bytes, CRC32={original_crc:08x})")
    print(f"Replacement: {replacement.name} ({len(rep_data):,} bytes)")

    target = args.target.upper()

    if target in ('SOS+CORE', 'CORE', 'KERNEL', 'ROM', 'EPOCARM5ROM'):
        epoc_idx = data.find(EPOC_MAGIC)
        if epoc_idx < 0:
            print("ERROR: EPOCARM5ROM not found")
            return 1

        rom = parse_rom_header(bytes(data), epoc_idx)
        rom_size = rom.get('iRomSize', 0)
        if rom_size <= 0:
            print("WARNING: could not determine ROM size, using replacement size")
            rom_size = len(rep_data)

        if len(rep_data) > rom_size:
            print(f"ERROR: replacement ({len(rep_data):,}) larger than ROM slot ({rom_size:,})")
            return 1

        padded = rep_data + b'\xff' * (rom_size - len(rep_data))
        data[epoc_idx:epoc_idx + rom_size] = padded
        print(f"Replaced EPOCARM5ROM at 0x{epoc_idx:x}: {len(rep_data):,} bytes + {rom_size - len(rep_data):,} padding")

    elif target.startswith('OFFSET:'):
        offset = int(target[7:], 0)
        if offset + len(rep_data) > len(data):
            print(f"ERROR: replacement at 0x{offset:x} + {len(rep_data)} exceeds file size")
            return 1
        data[offset:offset + len(rep_data)] = rep_data
        print(f"Patched {len(rep_data):,} bytes at offset 0x{offset:x}")

    else:
        print(f"ERROR: unknown target '{target}'")
        print("Supported: SOS+CORE, CORE, KERNEL, ROM, EPOCARM5ROM, OFFSET:0x...")
        return 1

    new_crc = compute_crc32_data(bytes(data))
    output.write_bytes(bytes(data))
    print(f"\nOutput: {output.name} ({len(data):,} bytes)")
    print(f"CRC32:  {original_crc:08x} → {new_crc:08x}")

    # Update VPL if requested
    if args.update_vpl:
        vpl_path = Path(args.update_vpl)
        if vpl_path.exists():
            vpl_text = vpl_path.read_text(encoding='utf-8')
            stem = fpsx.stem.lower()
            updated = update_crc_in_vpl(vpl_text, stem, f"{new_crc:08x}")
            if updated != vpl_text:
                vpl_path.write_text(updated, encoding='utf-8')
                print(f"VPL updated: {vpl_path.name} → CRC {new_crc:08x}")
            else:
                for part in ('core', 'rofs2', 'rofs3', 'uda', 'eno'):
                    if part in stem:
                        updated = update_crc_in_vpl(vpl_text, part, f"{new_crc:08x}")
                        if updated != vpl_text:
                            vpl_path.write_text(updated, encoding='utf-8')
                            print(f"VPL updated (matched '{part}'): {vpl_path.name}")
                            break

    return 0


# ── Subcommand: nalo ──────────────────────────────────────────────────────────

def cmd_nalo(args):
    """Full NALO signature block analysis."""
    fpsx = Path(args.fpsx)
    data = fpsx.read_bytes()

    print(f"=== NALO Analysis: {fpsx.name} ===\n")

    blocks = find_nalo_blocks(data)
    print(f"Total NALO blocks: {len(blocks)}")

    if not blocks:
        print("No NALO blocks found.")
        return 0

    # Group by spacing (signature groups)
    groups = []
    current_group = [blocks[0]]
    for i in range(1, len(blocks)):
        delta = blocks[i]['offset'] - blocks[i-1]['offset']
        if delta < 2000:
            current_group.append(blocks[i])
        else:
            groups.append(current_group)
            current_group = [blocks[i]]
    groups.append(current_group)

    print(f"NALO groups (by proximity): {len(groups)}\n")

    for gi, group in enumerate(groups):
        first_off = group[0]['offset']
        last_off = group[-1]['offset']
        print(f"  Group {gi}: {len(group)} blocks, 0x{first_off:08x}—0x{last_off:08x}")
        for bi, blk in enumerate(group):
            delta = blk['offset'] - group[bi-1]['offset'] if bi > 0 else 0
            flags_str = f"flags=0x{blk['flags']:08x}" if blk['flags'] else "flags=0"
            print(f"    [{bi:2d}] 0x{blk['offset']:08x} Δ={delta:5d}  {flags_str}")
            if args.hex:
                print(f"         {blk['header_hex']}")
        print()

    # NALO block structure analysis
    print("── NALO Block Structure ──")
    unique_flags = set(b['flags'] for b in blocks)
    print(f"  Unique flag values: {len(unique_flags)}")
    for f in sorted(unique_flags):
        count = sum(1 for b in blocks if b['flags'] == f)
        print(f"    0x{f:08x}: {count} blocks")
    print()

    # Dump to JSON if requested
    if args.json:
        result = {
            'file': str(fpsx),
            'total_blocks': len(blocks),
            'groups': len(groups),
            'blocks': [{'offset': hex(b['offset']), 'flags': hex(b['flags'])} for b in blocks],
            'group_boundaries': [{'start': hex(g[0]['offset']), 'end': hex(g[-1]['offset']),
                                  'count': len(g)} for g in groups],
        }
        out = fpsx.with_suffix('.nalo.json')
        out.write_text(json.dumps(result, indent=2))
        print(f"JSON saved: {out}")


# ── Subcommand: vpl ───────────────────────────────────────────────────────────

def cmd_vpl(args):
    """VPL file operations."""
    vpl = Path(args.vpl)
    vpl_text = vpl.read_text(encoding='utf-8')
    vpl_dir = vpl.parent
    entries = parse_vpl(vpl_text)

    if args.action == 'show':
        print(f"VPL: {vpl.name}")
        print(f"{'Name':<60} {'CRC':>10} {'Signed':>8} {'Type':>8}")
        print("─" * 90)
        for e in entries:
            print(f"{e.get('Name', '?'):<60} {e.get('Crc', '?'):>10} "
                  f"{e.get('Signed', '?'):>8} {e.get('FileType', '?'):>8}")

    elif args.action == 'verify':
        print(f"Verifying CRC32s in {vpl_dir}/")
        all_ok = True
        checked = 0
        for e in entries:
            name = e.get('Name', '')
            expected = e.get('Crc', '').lower()
            if not expected:
                continue
            fp = vpl_dir / name
            if not fp.exists():
                candidates = list(vpl_dir.glob(f"*{Path(name).stem}*"))
                fp = next((c for c in candidates if c.is_file()), None)
                if not fp:
                    if any(ext in name.lower() for ext in ('.fpsx', '.dcp')):
                        print(f"  {name:<55} NOT FOUND")
                    continue

            actual = f"{compute_crc32_file(fp):08x}"
            ok = actual == expected
            if not ok:
                all_ok = False
            checked += 1
            print(f"  {fp.name:<55} expected={expected} actual={actual} [{'OK' if ok else 'MISMATCH'}]")

        print(f"\n{'All' if all_ok else 'NOT all'} {checked} files verified OK.")

    elif args.action == 'update':
        if not args.fpsx_file:
            print("ERROR: --fpsx-file required for update")
            return 1
        fpsx = Path(args.fpsx_file)
        new_crc = f"{compute_crc32_file(fpsx):08x}"
        print(f"File: {fpsx.name}, CRC32: {new_crc}")
        updated = update_crc_in_vpl(vpl_text, fpsx.stem.lower(), new_crc)
        if updated == vpl_text:
            for part in ('core', 'rofs2', 'rofs3', 'uda', 'eno'):
                if part in fpsx.stem.lower():
                    updated = update_crc_in_vpl(vpl_text, part, new_crc)
                    if updated != vpl_text:
                        break
        if updated != vpl_text:
            vpl.write_text(updated, encoding='utf-8')
            print(f"VPL updated: {vpl.name}")
        else:
            print("WARNING: no matching entry found in VPL")


# ── CLI ───────────────────────────────────────────────────────────────────────

def build_parser():
    p = argparse.ArgumentParser(
        prog='fpsx_toolkit',
        description='Nokia BB5 FPSX Firmware Toolkit — parse, verify, extract, modify flash images.',
    )
    sub = p.add_subparsers(dest='command', required=True)

    # info
    sp = sub.add_parser('info', help='Show FPSX header, TOC, signatures, NALO summary')
    sp.add_argument('fpsx', help='Path to .fpsx file')
    sp.add_argument('--json', action='store_true', help='Also save results as JSON')

    # verify
    sp = sub.add_parser('verify', help='CRC32 verification against VPL or expected value')
    sp.add_argument('fpsx', help='Path to .fpsx file')
    sp.add_argument('--vpl', help='Path to VPL file (auto-detected if omitted)')
    sp.add_argument('--expected', help='Expected CRC32 hex value (e.g. 54996cc0)')

    # extract
    sp = sub.add_parser('extract', help='Extract all discoverable partitions/images')
    sp.add_argument('fpsx', help='Path to .fpsx file')
    sp.add_argument('--output', '-o', help='Output directory (default: extracted_toolkit/)')
    sp.add_argument('--rofs-files', action='store_true', help='Also extract individual ROFS files')

    # extract-partition
    sp = sub.add_parser('extract-partition', help='Extract a single named partition')
    sp.add_argument('fpsx', help='Path to .fpsx file')
    sp.add_argument('name', help='Partition name: SOS+CORE, ROFS1, ROFS2, ROFS3, etc.')
    sp.add_argument('--output', '-o', help='Output file path')

    # replace
    sp = sub.add_parser('replace', help='Replace partition/ROM in FPSX, recompute CRC32')
    sp.add_argument('fpsx', help='Input .fpsx file')
    sp.add_argument('target', help='Target: SOS+CORE, OFFSET:0x...')
    sp.add_argument('replacement', help='Replacement binary file')
    sp.add_argument('output', help='Output .fpsx file')
    sp.add_argument('--update-vpl', help='Also update CRC32 in this VPL file')

    # nalo
    sp = sub.add_parser('nalo', help='Full NALO signature block analysis')
    sp.add_argument('fpsx', help='Path to .fpsx file')
    sp.add_argument('--hex', action='store_true', help='Show hex dump of each NALO header')
    sp.add_argument('--json', action='store_true', help='Also save results as JSON')

    # vpl
    sp = sub.add_parser('vpl', help='VPL file operations')
    sp.add_argument('vpl', help='Path to .vpl file')
    sp.add_argument('action', choices=['show', 'verify', 'update'], help='Operation')
    sp.add_argument('--fpsx-file', help='FPSX file (for update action)')

    return p


def main():
    p = build_parser()
    args = p.parse_args()

    dispatch = {
        'info': cmd_info,
        'verify': cmd_verify,
        'extract': cmd_extract,
        'extract-partition': cmd_extract_partition,
        'replace': cmd_replace,
        'nalo': cmd_nalo,
        'vpl': cmd_vpl,
    }
    # extract-partition → argparse stores it as extract_partition
    cmd = args.command.replace('-', '_')
    fn = dispatch.get(args.command) or dispatch.get(cmd)
    if fn:
        result = fn(args)
        sys.exit(result or 0)
    else:
        p.print_help()


if __name__ == '__main__':
    main()
