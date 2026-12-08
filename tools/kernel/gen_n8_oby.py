#!/usr/bin/env python3
"""Generate N8 ROM OBY from Syborg OBY — replace platform-specific binaries."""

import re, os, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "../.."))
SYBORG_OBY = os.path.join(ROOT, "Build-Work/syborg-rom-preprocess/rom.oby")
OUT_OBY = os.path.join(ROOT, "Build-Work/n8-rom/rom.oby")
REL = os.path.join(ROOT, "Kernel-Corpus/src/epoc32/release/armv5/udeb")
REL_NODBG = os.path.join(ROOT, "Kernel-Corpus/src/epoc32/release/armv5")

SYBORG_HWVD = "0x0b0a0001"
N8_HWVD = "0x09080001"

# source binary (lowercase) → (N8 replacement binary, ROM destination name or None=keep)
PLATFORM_MAP = {
    "_syborg_bootloader_bootrom.bin": ("_beagle_bootrom.bin", None),
    "_syborg_ekern.exe": ("_n8rm596_ekern.exe", None),
    "_syborg_btracex.ldd": (None, None),
    "_syborg_kasyborg.dll": ("_n8rm596_kan8rm596.dll", "KAN8RM596.DLL"),
    "_syborg_exmoncommon.dll": (None, None),
    "_syborg_exmondebug.dll": (None, None),
    "_syborg_lcd.dll": (None, None),
    "_syborg_eserial.pdd": ("_n8rm596_euart.pdd", None),
    "_syborg_epointer.dll": (None, None),
    "_syborg_ekeyb.dll": (None, None),
    "_syborg_ekdata.dll": ("_n8rm596_ekdata.dll", None),
    "_syborg_svphostfsdriver.ldd": (None, None),
    "_syborg_e32strt.exe": (None, None),
    "_syborg_webcamera.pdd": (None, None),
    "_syborg_ewebcamera.ldd": (None, None),
    "_syborg_mednvmemory.pdd": (None, None),
    "_syborg_ethernet.pdd": (None, None),
    "_syborg_medint.pdd": (None, None),
    "_syborg_soundsc.pdd": (None, None),
    "_syborg_euser.dll": ("_n8rm596_euser.dll", None),
    "_syborg_hal.dll": ("_n8rm596_hal.dll", None),
}

# Extra DLLs to add (OMAP3530 BSP support needed by euart.pdd)
EXTRA_LINES = [
    "extension[{hwvd}]=\t\\epoc32\\release\\armv5\\udeb\\_omap3XXX_mstick.dll\t\\sys\\bin\\mstick.dll",
    "extension[{hwvd}]=\t\\epoc32\\release\\armv5\\urel\\_omap3530_i2c.dll\t\\sys\\bin\\i2c.dll",
    "extension[{hwvd}]=\t\\epoc32\\release\\armv5\\udeb\\tps65950.dll\t\\sys\\bin\\tps65950.dll",
    "extension[{hwvd}]=\t\\epoc32\\release\\armv5\\udeb\\_omap3530_kaomap3530.dll\t\\sys\\bin\\kaomap3530.dll",
    "extension[{hwvd}]=\t\\epoc32\\release\\armv5\\udeb\\_beagle_ecust.dll\t\\sys\\bin\\ecust.dll",
    "extension[{hwvd}]=\t\\epoc32\\release\\armv5\\udeb\\_omap3530_prcm.dll\t\\sys\\bin\\prcm.dll",
    "extension[{hwvd}]=\t\\epoc32\\release\\armv5\\udeb\\_omap3530_uart.dll\t\\sys\\bin\\uart.dll",
]

def file_exists_ci(dirpath, name):
    name_lower = name.lower()
    try:
        for f in os.listdir(dirpath):
            if f.lower() == name_lower:
                return f
    except OSError:
        pass
    return None


def main():
    with open(SYBORG_OBY) as f:
        lines = f.readlines()

    out = []
    skipped = []
    replaced = []
    added_extras = False

    for line in lines:
        stripped = line.strip()
        if not stripped:
            out.append(line)
            continue

        if stripped.startswith("romname="):
            out.append("romname=n8_webb_rom.img\n")
            continue

        modified = line.replace(SYBORG_HWVD, N8_HWVD)

        m = re.search(r'_syborg_\S+', modified, re.IGNORECASE)
        if m:
            syborg_name = m.group(0)
            syborg_key = syborg_name.lower()
            entry = PLATFORM_MAP.get(syborg_key)

            if entry is not None:
                replacement, dest_rename = entry
                if replacement is None:
                    skipped.append(syborg_name)
                    continue

                actual = file_exists_ci(REL, replacement) or file_exists_ci(REL_NODBG, replacement)
                if not actual:
                    print(f"WARNING: {replacement} not found, skipping", file=sys.stderr)
                    skipped.append(f"{syborg_name} ({replacement} missing)")
                    continue

                if file_exists_ci(REL, replacement):
                    new_path = f"\\epoc32\\release\\ARMV5\\udeb\\{actual}"
                else:
                    new_path = f"\\epoc32\\release\\armv5\\{actual}"

                path_match = re.search(r'\\[^\s]+' + re.escape(syborg_name), modified, re.IGNORECASE)
                if path_match:
                    modified = modified.replace(path_match.group(0), new_path)
                else:
                    modified = re.sub(re.escape(syborg_name), actual, modified, flags=re.IGNORECASE)

                if dest_rename:
                    old_dest = re.search(r'(\\sys\\bin\\)\S+', modified, re.IGNORECASE)
                    if old_dest:
                        modified = modified[:old_dest.start()] + old_dest.group(1) + dest_rename + modified[old_dest.end():]

                replaced.append(f"{syborg_name} → {actual}")

                # Add OMAP BSP extras after variant line
                if "variant[" in modified.lower() and not added_extras:
                    out.append(modified)
                    for extra in EXTRA_LINES:
                        out.append(extra.format(hwvd=N8_HWVD) + "\n")
                    added_extras = True
                    continue
            else:
                print(f"WARNING: unknown syborg binary {syborg_name}, keeping", file=sys.stderr)

        out.append(modified)

    os.makedirs(os.path.dirname(OUT_OBY), exist_ok=True)
    with open(OUT_OBY, "w") as f:
        f.writelines(out)

    print(f"Generated {OUT_OBY}")
    print(f"  Lines: {len(out)}")
    print(f"  Replaced: {len(replaced)}")
    for r in replaced:
        print(f"    {r}")
    print(f"  Skipped: {len(skipped)}")
    for s in skipped:
        print(f"    {s}")
    if added_extras:
        print(f"  Added {len(EXTRA_LINES)} OMAP3530 BSP support DLLs")

if __name__ == "__main__":
    main()
