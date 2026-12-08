#!/usr/bin/env python3
import struct
import sys


def c_string(blob, offset):
	end = blob.find(b"\0", offset)
	if end < 0:
		end = len(blob)
	return blob[offset:end].decode("ascii", "replace")


def main():
	if len(sys.argv) < 3:
		print("usage: patch_elf_symbol_visibility.py <elf32-object> <symbol>...", file=sys.stderr)
		return 2

	path = sys.argv[1]
	wanted = set(sys.argv[2:])

	with open(path, "r+b") as f:
		data = bytearray(f.read())

		if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
			print(f"{path}: expected little-endian ELF32", file=sys.stderr)
			return 2

		e_shoff = struct.unpack_from("<I", data, 32)[0]
		e_shentsize = struct.unpack_from("<H", data, 46)[0]
		e_shnum = struct.unpack_from("<H", data, 48)[0]

		sections = []
		for i in range(e_shnum):
			off = e_shoff + i * e_shentsize
			sh_type = struct.unpack_from("<I", data, off + 4)[0]
			sh_offset = struct.unpack_from("<I", data, off + 16)[0]
			sh_size = struct.unpack_from("<I", data, off + 20)[0]
			sh_link = struct.unpack_from("<I", data, off + 24)[0]
			sh_entsize = struct.unpack_from("<I", data, off + 36)[0]
			sections.append((sh_type, sh_offset, sh_size, sh_link, sh_entsize))

		found = set()
		changed = 0
		for sh_type, sh_offset, sh_size, sh_link, sh_entsize in sections:
			if sh_type != 2:
				continue
			if sh_link >= len(sections):
				continue
			_, str_off, str_size, _, _ = sections[sh_link]
			strtab = data[str_off:str_off + str_size]
			entry_size = sh_entsize or 16
			for entry in range(sh_size // entry_size):
				sym_off = sh_offset + entry * entry_size
				st_name = struct.unpack_from("<I", data, sym_off)[0]
				name = c_string(strtab, st_name)
				if name not in wanted:
					continue
				found.add(name)
				other_off = sym_off + 13
				old_other = data[other_off]
				new_other = old_other & ~0x3
				if new_other != old_other:
					data[other_off] = new_other
					changed += 1

		missing = sorted(wanted - found)
		if missing:
			print(f"{path}: missing symbols: {' '.join(missing)}", file=sys.stderr)
			return 1

		f.seek(0)
		f.write(data)
		f.truncate()

	print(f"{path}: patched visibility entries={changed}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
