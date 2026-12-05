#!/usr/bin/env python3
"""
FPSX CRC32 fixer + VPL updater for Nokia BB5 firmware.

Recalculates CRC32 of a modified FPSX file and optionally updates
the matching entry in the VPL (Variant Packing List) XML.

CRC32 is standard zlib.crc32 over the entire file.
Confirmed: original CORE FPSX CRC32 = 0x54996cc0 matches zlib.crc32().

Usage:
    python3 fpsx_crc_fixer.py check <fpsx_file>
    python3 fpsx_crc_fixer.py check <fpsx_file> --vpl <vpl_file>
    python3 fpsx_crc_fixer.py fix <fpsx_file> --vpl <vpl_file> [--output <new_vpl>]
    python3 fpsx_crc_fixer.py batch <directory> --vpl <vpl_file> [--output <new_vpl>]
"""

import sys
import os
import zlib
import re
import xml.etree.ElementTree as ET
from pathlib import Path


def compute_crc32(filepath):
    BUF = 1 << 20
    crc = 0
    size = 0
    with open(filepath, 'rb') as f:
        while True:
            chunk = f.read(BUF)
            if not chunk:
                break
            crc = zlib.crc32(chunk, crc)
            size += len(chunk)
    return crc & 0xffffffff, size


def parse_vpl(vpl_path):
    tree = ET.parse(vpl_path)
    root = tree.getroot()
    entries = []
    for file_el in root.iter('File'):
        name_el = file_el.find('Name')
        crc_el = file_el.find('Crc')
        signed_el = file_el.find('Signed')
        ftype_el = file_el.find('FileType')
        if name_el is not None and crc_el is not None:
            entries.append({
                'name': name_el.text,
                'crc': crc_el.text,
                'signed': signed_el.text if signed_el is not None else 'unknown',
                'type': ftype_el.text if ftype_el is not None else 'unknown',
                'crc_element': crc_el,
            })
    return tree, entries


def cmd_check(fpsx_path, vpl_path=None):
    crc, size = compute_crc32(fpsx_path)
    fname = os.path.basename(fpsx_path)
    print(f'{fname}:')
    print(f'  Size:  {size:,} bytes ({size/1024/1024:.1f} MB)')
    print(f'  CRC32: {crc:08x}')

    if vpl_path:
        _, entries = parse_vpl(vpl_path)
        matched = False
        for e in entries:
            if e['name'] == fname or fname.startswith(e['name'].split('.')[0]):
                vpl_crc = int(e['crc'], 16)
                match = '  MATCH' if vpl_crc == crc else '  MISMATCH!'
                print(f'  VPL:   {e["crc"]} (signed={e["signed"]}){match}')
                matched = True
                break
        if not matched:
            for e in entries:
                if fname.lower() in e['name'].lower() or e['name'].lower() in fname.lower():
                    vpl_crc = int(e['crc'], 16)
                    match = '  MATCH' if vpl_crc == crc else '  MISMATCH!'
                    print(f'  VPL:   {e["crc"]} ({e["name"]}) (signed={e["signed"]}){match}')
                    matched = True
                    break
        if not matched:
            print(f'  VPL:   no matching entry found for "{fname}"')

    return crc


def cmd_fix(fpsx_path, vpl_path, output_vpl=None):
    crc, size = compute_crc32(fpsx_path)
    fname = os.path.basename(fpsx_path)

    tree, entries = parse_vpl(vpl_path)

    updated = False
    for e in entries:
        if e['name'] == fname or fname.lower() in e['name'].lower() or e['name'].lower() in fname.lower():
            old_crc = e['crc']
            new_crc = f'{crc:08x}'
            if old_crc == new_crc:
                print(f'{fname}: CRC already correct ({new_crc})')
            else:
                e['crc_element'].text = new_crc
                print(f'{fname}: CRC updated {old_crc} -> {new_crc}')
                updated = True
            break
    else:
        print(f'{fname}: no matching VPL entry found, adding new entry')
        file_list = tree.getroot().find('.//FileList')
        if file_list is not None:
            new_file = ET.SubElement(file_list, 'File')
            ET.SubElement(new_file, 'Name').text = fname
            ET.SubElement(new_file, 'FileType').text = 'Binary'
            ET.SubElement(new_file, 'FileSubType').text = 'Mcu'
            ET.SubElement(new_file, 'Signed').text = 'false'
            ET.SubElement(new_file, 'Optional').text = 'false'
            ET.SubElement(new_file, 'Crc').text = f'{crc:08x}'
            updated = True
            print(f'  Added with CRC {crc:08x}')

    if updated:
        out = output_vpl or vpl_path
        tree.write(out, xml_declaration=True, encoding='unicode')
        print(f'VPL written to: {out}')
    else:
        print('No changes needed.')


def cmd_batch(directory, vpl_path, output_vpl=None):
    fpsx_files = sorted(Path(directory).glob('*.fpsx'))
    if not fpsx_files:
        print(f'No .fpsx files found in {directory}')
        return

    tree, entries = parse_vpl(vpl_path)
    changes = 0

    for fpath in fpsx_files:
        crc, size = compute_crc32(str(fpath))
        fname = fpath.name

        for e in entries:
            if e['name'] == fname:
                old_crc = e['crc']
                new_crc = f'{crc:08x}'
                status = 'OK' if old_crc == new_crc else 'UPDATED'
                if old_crc != new_crc:
                    e['crc_element'].text = new_crc
                    changes += 1
                print(f'  {fname}: {old_crc} -> {new_crc}  [{status}]')
                break
        else:
            print(f'  {fname}: not in VPL (CRC={crc:08x})')

    if changes:
        out = output_vpl or vpl_path
        tree.write(out, xml_declaration=True, encoding='unicode')
        print(f'\n{changes} CRC(s) updated. VPL written to: {out}')
    else:
        print('\nAll CRCs match. No changes.')


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)

    cmd = sys.argv[1]
    args = sys.argv[2:]

    vpl = None
    output = None
    positional = []
    i = 0
    while i < len(args):
        if args[i] == '--vpl' and i + 1 < len(args):
            vpl = args[i + 1]
            i += 2
        elif args[i] == '--output' and i + 1 < len(args):
            output = args[i + 1]
            i += 2
        else:
            positional.append(args[i])
            i += 1

    if cmd == 'check':
        if not positional:
            print('Usage: fpsx_crc_fixer.py check <fpsx_file> [--vpl <vpl>]')
            sys.exit(1)
        cmd_check(positional[0], vpl)
    elif cmd == 'fix':
        if not positional or not vpl:
            print('Usage: fpsx_crc_fixer.py fix <fpsx_file> --vpl <vpl> [--output <new_vpl>]')
            sys.exit(1)
        cmd_fix(positional[0], vpl, output)
    elif cmd == 'batch':
        if not positional or not vpl:
            print('Usage: fpsx_crc_fixer.py batch <directory> --vpl <vpl> [--output <new_vpl>]')
            sys.exit(1)
        cmd_batch(positional[0], vpl, output)
    else:
        print(f'Unknown command: {cmd}')
        print(__doc__)
        sys.exit(1)


if __name__ == '__main__':
    main()
