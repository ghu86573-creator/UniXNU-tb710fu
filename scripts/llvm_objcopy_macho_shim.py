#!/usr/bin/env python3
"""LLVM 19 Mach-O compatibility wrapper for --remove-section=__DATA,__mod_init_func --globalize-symbol=..."""
import os
import struct
import sys
from pathlib import Path

real = str(Path(__file__).resolve().with_name("llvm-objcopy.real"))
args = sys.argv[1:]
rem = [a for a in args if a.startswith("--remove-section=")]
glob = [a.split("=", 1)[1] for a in args if a.startswith("--globalize-symbol=")]
pos = [a for a in args if not a.startswith("-")]

if rem == ["--remove-section=__DATA,__mod_init_func"] and len(glob) == 1 and len(pos) == 2:
    src, dst = Path(pos[0]), Path(pos[1])
    data = bytearray(src.read_bytes())
    if len(data) >= 32 and struct.unpack_from("<I", data)[0] == 0xFEEDFACF:
        count = struct.unpack_from("<I", data, 16)[0]
        symtab, renamed, offset = None, 0, 32
        for _ in range(count):
            cmd, sz = struct.unpack_from("<II", data, offset)
            if cmd == 0x19:
                nsects = struct.unpack_from("<I", data, offset + 64)[0]
                for idx in range(nsects):
                    sec = offset + 72 + idx * 80
                    if data[sec : sec + 16].rstrip(b"\0") == b"__mod_init_func":
                        data[sec : sec + 16] = b"__mod_deferred\0\0"
                        flags = struct.unpack_from("<I", data, sec + 64)[0]
                        struct.pack_into("<I", data, sec + 64, flags & ~0xFF)
                        renamed += 1
            elif cmd == 0x2:
                symtab = struct.unpack_from("<IIII", data, offset + 8)
            offset += sz
        if not renamed or symtab is None:
            sys.exit("Mach-O __mod_init_func or symtab missing")
        symoff, nsyms, stroff, _ = symtab
        target = glob[0].encode()
        ext = 0
        for idx in range(nsyms):
            ent = symoff + idx * 16
            soff, ntype = struct.unpack_from("<IB", data, ent)
            name = bytes(data[stroff + soff :]).split(b"\0", 1)[0]
            if name == target:
                struct.pack_into("<B", data, ent + 4, ntype | 0x01)
                ext += 1
        if not ext:
            sys.exit(f"Mach-O symbol {glob[0]} missing")
        dst.write_bytes(bytes(data))
        sys.exit(0)

os.execv(real, [real, *args])
