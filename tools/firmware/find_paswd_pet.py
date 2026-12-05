#!/usr/bin/env python3
"""
Find the PA_SWD pet function address in Nokia firmware.

The PA_SWD pet function is in the ISASW firmware blob (SOS*ISASW partition
in the CORE FPSX). On the E6 it lives at virtual address 0xc6262b38 and
starts with the Thumb-2 prologue:

    fe b5 05 46 0e 46 f9 4c f7 48 a0 60

This tool searches for that prologue (or close variants) in the CORE FPSX
to identify the N8's PA_SWD pet address.

The ISASW firmware is mapped at virtual 0xc6200000 → physical 0x10480000
(4 MB region) in Symbian's kernel page tables.
"""

import struct
import sys
from pathlib import Path


# Known E6 PA_SWD pet prologue (Thumb-2 code)
# fe b5       PUSH {r1-r7,LR}
# 05 46       MOV  r5, r0
# 0e 46       MOV  r6, r1
# f9 4c       LDR  r4, [PC, #0x3E4]  (variable — pool offset differs per build)
# f7 48       LDR  r0, [PC, #0x3DC]  (variable)
# a0 60       STR  r0, [r4, #8]
E6_PROLOGUE = bytes([0xfe, 0xb5, 0x05, 0x46, 0x0e, 0x46])
# First 6 bytes are the invariant part (PUSH + 2 MOVs)
# The LDR PC-relative offsets will differ between firmware versions

# Extended patterns to check
PATTERNS = [
    # Pattern A: exact E6 prologue (first 6 bytes)
    ("E6-exact-6", E6_PROLOGUE),
    # Pattern B: PUSH {r1-r7,LR} + MOV r5,r0 (might have different second MOV)
    ("PUSH+MOV5", bytes([0xfe, 0xb5, 0x05, 0x46])),
    # Pattern C: common Thumb function entry with these registers
    ("PUSH-FEB5", bytes([0xfe, 0xb5])),
]

# ISASW memory map
ISASW_VIRT_BASE = 0xc6200000
ISASW_PHYS_BASE = 0x10480000
ISASW_SIZE = 4 * 1024 * 1024  # 4 MB


def find_isasw_in_fpsx(data: bytes) -> list:
    """Find ISASW firmware blobs in the FPSX by searching for known markers."""
    results = []

    # Search for ISASW TOC entry
    idx = 0
    while True:
        idx = data.find(b'SOS*ISASW', idx)
        if idx < 0:
            idx = data.find(b'ISASW', idx if idx >= 0 else 0)
            if idx < 0:
                break
        results.append(('ISASW-marker', idx))
        idx += 4

    # Also search for ISASW-like Thumb code regions:
    # Look for dense Thumb-2 code patterns (many PUSH/POP instructions)
    # in the firmware area
    return results


def search_pattern(data: bytes, pattern: bytes, start: int = 0, end: int = -1) -> list:
    """Find all occurrences of pattern in data[start:end]."""
    if end < 0:
        end = len(data)
    matches = []
    idx = start
    while idx < end:
        idx = data.find(pattern, idx, end)
        if idx < 0:
            break
        matches.append(idx)
        idx += 2  # Thumb alignment
    return matches


def analyze_pet_candidate(data: bytes, offset: int) -> dict:
    """Analyze a potential PA_SWD pet function at the given offset."""
    info = {}

    # Read surrounding bytes
    ctx = data[offset:min(offset + 32, len(data))]
    info['hex'] = ctx.hex()

    # Check if it's Thumb-2 code
    if len(ctx) >= 12:
        # Decode first few instructions
        info['push'] = f"PUSH {{...}}" if ctx[1] == 0xb5 else "not PUSH"

        # Check for the response pattern:
        # The pet function typically writes response[0]=1 and response[1]=timeout
        # Look for MOV r0, #1 (0x01 0x20) or similar near this address
        nearby = data[max(0, offset-64):min(offset+128, len(data))]
        # 0x01 0x20 = MOV r0, #1
        if b'\x01\x20' in nearby:
            info['has_mov_r0_1'] = True
        # Look for 240 (0xF0) constant
        if b'\xf0\x00' in nearby or b'\xf0' in nearby:
            info['has_240_const'] = True

    return info


def main():
    if len(sys.argv) < 2:
        print("Usage: find_paswd_pet.py <core.fpsx|firmware.bin> [--offset 0xNNN] [--verbose]")
        sys.exit(1)

    path = Path(sys.argv[1])
    offset = 0
    verbose = '--verbose' in sys.argv

    for i, arg in enumerate(sys.argv):
        if arg == '--offset' and i + 1 < len(sys.argv):
            offset = int(sys.argv[i + 1], 0)

    data = path.read_bytes()
    print(f"Loaded {path.name}: {len(data):,} bytes")

    # Step 1: Find ISASW markers
    print("\n── Step 1: ISASW markers ──")
    markers = find_isasw_in_fpsx(data)
    for name, off in markers:
        print(f"  {name} at 0x{off:08x}")
        ctx = data[off:off+32]
        print(f"    context: {ctx[:16].hex()}")

    # Step 2: Search for pet function prologue patterns
    print("\n── Step 2: PA_SWD pet prologue search ──")
    for name, pattern in PATTERNS:
        matches = search_pattern(data, pattern, offset)
        if len(matches) > 200:
            print(f"  {name} ({pattern.hex()}): {len(matches)} matches (too many, skipping details)")
            continue
        print(f"  {name} ({pattern.hex()}): {len(matches)} matches")
        for m in matches[:20]:
            info = analyze_pet_candidate(data, m)
            marker = ""
            if info.get('has_mov_r0_1') and info.get('has_240_const'):
                marker = " ★ LIKELY PET"
            elif info.get('has_mov_r0_1'):
                marker = " ◆ has MOV r0,#1"
            if verbose or marker:
                print(f"    0x{m:08x}: {info['hex'][:24]}...{marker}")

    # Step 3: Check the ENO (modem firmware) blobs
    print("\n── Step 3: ENO firmware analysis ──")
    eno_dir = Path("Nokia N8 (Delight v6.7)/RM-596/extracted/eno")
    if eno_dir.exists():
        for eno_file in sorted(eno_dir.iterdir()):
            if eno_file.suffix == '.bin':
                eno_data = eno_file.read_bytes()
                print(f"\n  {eno_file.name}: {len(eno_data):,} bytes")

                for name, pattern in PATTERNS:
                    matches = search_pattern(eno_data, pattern)
                    if len(matches) > 200:
                        print(f"    {name}: {len(matches)} matches")
                    else:
                        print(f"    {name}: {len(matches)} matches")
                        for m in matches[:10]:
                            info = analyze_pet_candidate(eno_data, m)
                            marker = ""
                            if info.get('has_mov_r0_1') and info.get('has_240_const'):
                                marker = " ★ LIKELY PET"
                            elif info.get('has_mov_r0_1'):
                                marker = " ◆ has MOV r0,#1"
                            if marker:
                                print(f"      0x{m:08x}: {info['hex'][:24]}...{marker}")

    # Step 4: Search CORE FPSX for the ISASW region
    print("\n── Step 4: ISASW region in CORE FPSX ──")
    # The ISASW is at NAND offset from the TOC. Search for it by looking for
    # dense Thumb code (lots of 0xb5xx push instructions) in a 4MB region
    # We know the ISASW physical address is 0x10480000
    # Search the TOC for the ISASW entry
    toc_markers = [b'SOS*ISASW', b'SOS*ENO', b'ISASW']
    for marker in toc_markers:
        idx = data.find(marker)
        if idx >= 0:
            print(f"  Found '{marker.decode(errors='replace')}' at 0x{idx:08x}")
            # Print context
            ctx = data[idx:idx+48]
            print(f"    Context: {ctx.hex()}")

    print("\n── Summary ──")
    print("PA_SWD pet function identification requires:")
    print("  1. The ISASW firmware blob (modem's ARM code)")
    print("  2. The Thumb-2 prologue: FE B5 05 46 0E 46 xx 4C xx 48 xx 60")
    print("  3. Nearby constants: response[0]=1, response[1]=240|240<<16")
    print("")
    print("The ISASW runs at virtual 0xc6200000 (phys 0x10480000, 4MB)")
    print("Pet function offset within ISASW = pet_virt - 0xc6200000")
    print("")
    print("Three watchdogs to service:")
    print(f"  SoC counter:  0x200336C4, reload 0x3FFFFFFF, ~13s timeout")
    print(f"  PMIC:         CBUS 0x20030700, dev1 reg 0x17, reload 0x30, 48s")
    print(f"  PA_SWD:       secure cmd 0x1f, 240s, ISASW redirect needed")


if __name__ == '__main__':
    main()
