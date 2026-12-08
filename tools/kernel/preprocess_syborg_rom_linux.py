#!/usr/bin/env python3
"""
Linux-side ROM preprocessor for the Syborg target.

The original Nokia rom.pl assumes Windows paths and a case-insensitive
filesystem. This tool keeps the vendor script untouched and produces:
  - rom.oby: a cpp-expanded ROM obey file
  - rom_sources.tsv: resolved source-file inventory
  - missing_sources.txt: source files referenced by rom.oby but absent locally
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
KERNEL_ROOT = ROOT / "Kernel-Corpus" / "src"
ROMBUILD_SRC = KERNEL_ROOT / "sf" / "os" / "kernelhwsrv" / "kernel" / "eka" / "rombuild"
EPOC32 = KERNEL_ROOT / "epoc32"
EPOC_ROM = EPOC32 / "rom"
ROM_OVERLAYS = {
    KERNEL_ROOT / "sf" / "os" / "kernelhwsrv" / "kernel" / "eka" / "compsupp" / "compsupp.iby":
        Path("epoc32/rom/include/compsupp.iby"),
    KERNEL_ROOT / "sf" / "os" / "kernelhwsrv" / "halservices" / "hal" / "rom" / "hal.iby":
        Path("epoc32/rom/hal/hal.iby"),
    KERNEL_ROOT / "sf" / "os" / "kernelhwsrv" / "userlibandfileserver" / "fileserver" / "rom" / "f32.iby":
        Path("epoc32/rom/f32/f32.iby"),
}

TEXT_EXTS = {".oby", ".iby", ".hby", ".hrh", ".settings", ".txt", ".bat", ".cmd", ".cfg"}


def ensure_inside_root(path: Path) -> Path:
    resolved = path.resolve()
    try:
        resolved.relative_to(ROOT)
    except ValueError:
        raise SystemExit(f"Refusing path outside workspace: {resolved}")
    return resolved


def normalize_include_paths(text: str) -> str:
    def repl(match: re.Match[str]) -> str:
        prefix, opener, body, closer = match.groups()
        return f"{prefix}{opener}{body.replace(chr(92), '/')}{closer}"

    return re.sub(r"(^\s*#\s*include\s+)([<\"])([^>\"]+)([>\"])", repl, text, flags=re.MULTILINE)


def replace_tokens(text: str, values: dict[str, str]) -> str:
    for key, value in values.items():
        text = text.replace(f"##{key}##", value)
    return text


def transform_text(text: str, values: dict[str, str]) -> str:
    text = normalize_include_paths(text)
    return replace_tokens(text, values)


def mirror_text_tree(src: Path, dst: Path, values: dict[str, str]) -> None:
    for path in src.rglob("*"):
        if not path.is_file():
            continue
        rel = path.relative_to(src)
        out = dst / rel
        out.parent.mkdir(parents=True, exist_ok=True)
        if path.suffix.lower() in TEXT_EXTS:
            data = path.read_text(errors="replace")
            out.write_text(transform_text(data, values))
        else:
            shutil.copy2(path, out)


def mirror_text_file(src: Path, dst: Path, values: dict[str, str]) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    data = src.read_text(errors="replace")
    dst.write_text(transform_text(data, values))


def run_cpp(work_dir: Path, shadow: Path, values: dict[str, str], rom_type: str, extra_defines: list[str]) -> None:
    skeleton = ROMBUILD_SRC / f"{rom_type}.oby"
    if not skeleton.is_file():
        raise SystemExit(f"Unknown ROM type: {rom_type}")

    rom1 = work_dir / "rom1.tmp"
    rom2 = work_dir / "rom2.tmp"
    rom1.write_text("\nromname=syborgarmv5d.img\n" + transform_text(skeleton.read_text(errors="replace"), values))

    defines = [
        "MAIN=ARMV5",
        "KMAIN=ARMV5",
        "EUSERDIR=ARMV5",
        "ELOCLDIR=ARMV5",
        "E32PATH=/",
        r"BASEPATH=\sf\os\\",
        f"EPOCROOT={KERNEL_ROOT}/",
        "BUILD=UDEB",
        "VARIANT=syborg",
        "__SYBORG__",
        "__ARM_HW_PLATFORM__",
        "INST_ARMV5",
        "BUILD_UDEB",
        "RVCT",
    ]
    defines.extend(extra_defines)

    cmd = [
        "cpp",
        "-P",
        "-undef",
        "-traditional",
        "-lang-c++",
        "-nostdinc",
        "-I",
        str(shadow / "rombuild"),
        "-I",
        str(shadow / "epoc32"),
        "-I",
        str(shadow / "epoc32" / "rom" / "include"),
    ]
    cmd.extend(f"-D{define}" for define in defines)
    cmd.extend([str(rom1), str(rom2)])

    log = work_dir / "cpp.log"
    with log.open("w") as fh:
        proc = subprocess.run(cmd, cwd=work_dir, text=True, stdout=fh, stderr=subprocess.STDOUT)
    if proc.returncode != 0:
        raise SystemExit(f"cpp failed, see {log}")


def cleanup_cpp_output(work_dir: Path, drop_patchdata: bool) -> Path:
    src = work_dir / "rom2.tmp"
    dst = work_dir / "rom.oby"
    last_blank = False
    lines_out: list[str] = []
    for raw in src.read_text(errors="replace").splitlines():
        line = raw.replace("##", "")
        line = re.sub(r"\s*//.*$", "", line)
        line = re.sub(r"\bpaging_unmovable\b", "", line)
        if re.match(r"^\s*REM\s+", line, flags=re.IGNORECASE):
            continue
        if drop_patchdata and re.match(r"^\s*patchdata\s+", line, flags=re.IGNORECASE):
            continue
        blank = not line.strip()
        if blank and last_blank:
            continue
        last_blank = blank
        lines_out.append(line)
    dst.write_text("\n".join(lines_out) + "\n")
    return dst


def resolve_epoc_source(source: str) -> Path | None:
    source = source.strip().strip('"')
    if not source:
        return None
    normalized = source.replace("\\", "/")
    lower = normalized.lower()
    marker = "/epoc32/"
    if lower.startswith("/epoc32/"):
        rel = normalized[len("/epoc32/") :]
        return EPOC32 / rel
    if marker in lower:
        rel_start = lower.index(marker) + len(marker)
        return EPOC32 / normalized[rel_start:]
    if lower.startswith("epoc32/"):
        return EPOC32 / normalized[len("epoc32/") :]
    if lower.startswith("/sf/os/"):
        return KERNEL_ROOT / normalized[len("/") :]
    if lower.startswith("sf/os/"):
        return KERNEL_ROOT / normalized
    return None


def resolve_case_insensitive(path: Path) -> Path:
    if path.exists():
        return path
    parts = path.parts
    if not parts:
        return path

    current = Path(parts[0])
    for part in parts[1:]:
        candidate = current / part
        if candidate.exists():
            current = candidate
            continue
        if not current.is_dir():
            return path
        lowered = part.lower()
        match = None
        for child in current.iterdir():
            if child.name.lower() == lowered:
                match = child
                break
        if match is None:
            return path
        current = match
    return current


def inventory_sources(oby: Path, work_dir: Path) -> tuple[int, int]:
    inventory = work_dir / "rom_sources.tsv"
    missing = work_dir / "missing_sources.txt"
    total = 0
    missing_count = 0
    inv_lines = ["status\tsource\tresolved_path"]
    missing_lines: list[str] = []

    pattern = re.compile(r"^\s*(primary|extension|variant|device|file|secondary|data)(?:\[[^\]]+\])?\s*=\s*(\S+)", re.IGNORECASE)
    for line in oby.read_text(errors="replace").splitlines():
        match = pattern.match(line)
        if not match:
            continue
        total += 1
        source = match.group(2)
        resolved = resolve_epoc_source(source)
        if resolved is None:
            status = "unresolved"
            resolved_text = ""
            missing_count += 1
            missing_lines.append(source)
        else:
            resolved = resolve_case_insensitive(resolved)
            exists = resolved.is_file()
            status = "ok" if exists else "missing"
            resolved_text = str(resolved)
            if not exists:
                missing_count += 1
                missing_lines.append(str(resolved))
        inv_lines.append(f"{status}\t{source}\t{resolved_text}")

    inventory.write_text("\n".join(inv_lines) + "\n")
    missing.write_text("\n".join(missing_lines) + ("\n" if missing_lines else ""))
    return total, missing_count


def main() -> int:
    parser = argparse.ArgumentParser(description="Preprocess Syborg ROM obey files on Linux.")
    parser.add_argument("--type", default="tshell", dest="rom_type", help="ROM type from kernel/eka/rombuild, default: tshell")
    parser.add_argument("--out-dir", default="Build-Work/syborg-rom-preprocess", help="Output directory inside workspace")
    parser.add_argument("--define", action="append", default=[], help="Extra C preprocessor define, e.g. PAGED_CODE")
    parser.add_argument("--drop-patchdata", action="store_true", help="Drop patchdata directives instead of resolving them")
    parser.add_argument("--clean", action="store_true", help="Recreate the output directory")
    args = parser.parse_args()

    out_dir = ensure_inside_root(ROOT / args.out_dir)
    if args.clean and out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    values = {
        "ASSP": "syborg",
        "VARIANT": "syborg",
        "BUILD": "udeb",
        "MAIN": "ARMV5",
        "KMAIN": "ARMV5",
        "EUSERDIR": "ARMV5",
        "ELOCLDIR": "ARMV5",
        "E32PATH": "/",
        "BASEPATH": r"\sf\os\\",
        "KBDIR": "kbsyborg",
    }

    shadow = out_dir / "shadow"
    if shadow.exists():
        shutil.rmtree(shadow)
    mirror_text_tree(ROMBUILD_SRC, shadow / "rombuild", values)
    mirror_text_tree(EPOC_ROM, shadow / "epoc32" / "rom", values)
    for src, rel_dst in ROM_OVERLAYS.items():
        if src.is_file():
            mirror_text_file(src, shadow / rel_dst, values)

    run_cpp(out_dir, shadow, values, args.rom_type, args.define)
    oby = cleanup_cpp_output(out_dir, args.drop_patchdata)
    total, missing = inventory_sources(oby, out_dir)

    print(f"rom_oby={oby}")
    print(f"source_entries={total}")
    print(f"missing_or_unresolved={missing}")
    print(f"inventory={out_dir / 'rom_sources.tsv'}")
    print(f"missing={out_dir / 'missing_sources.txt'}")
    return 0 if missing == 0 else 3


if __name__ == "__main__":
    sys.exit(main())
