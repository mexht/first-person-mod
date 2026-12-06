#!/usr/bin/env python3
"""Check that a GTA VI Xbox dump is the build first_person.asi expects.

    python3 tools/check_game.py game_scarlett_master.exe

Checks the one call the plugin redirects (RVA 0x4224457), the camera update
function it calls (RVA 0xAA00F0), and that a usable int3 padding run exists
near the call site. Exit 0 when everything matches.
"""
import struct
import sys

KNOWN_TIMESTAMP = 1794606036
CALL_SITE = 0x4224457
CAMERA_UPDATE = 0xAA00F0
CAMERA_PROLOGUE = bytes.fromhex("56 57 53 48 83 EC 20 48 89 CE")
STUB_SIZE = 25


def sections(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise SystemExit("not a PE image")
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    opt_size = struct.unpack_from("<H", data, pe + 20)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic != 0x20B:
        raise SystemExit("not a PE32+ image")
    image_base = struct.unpack_from("<Q", data, opt + 24)[0]
    timestamp = struct.unpack_from("<I", data, pe + 8)[0]
    sh = opt + opt_size
    out = []
    for i in range(nsec):
        off = sh + i * 40
        name = data[off:off + 8].rstrip(b"\0").decode("ascii", "replace")
        vs, va, rs, ra = struct.unpack_from("<IIII", data, off + 8)
        out.append((name, va, vs, ra, rs))
    return image_base, timestamp, out


def rva_to_offset(secs, rva):
    for _name, va, vs, ra, rs in secs:
        if va <= rva < va + max(vs, rs):
            return ra + (rva - va)
    return None


def text_bounds(secs):
    for name, va, vs, _ra, _rs in secs:
        if name == ".text":
            return va, va + vs
    return None


def find_cave(data, secs, start_rva):
    bounds = text_bounds(secs)
    if not bounds:
        return None
    lo, hi = bounds
    min_run = STUB_SIZE + 8 + 15
    p = start_rva if lo < start_rva < hi - min_run else lo
    while p + min_run < hi:
        off = rva_to_offset(secs, p)
        if off is None or data[off] != 0xCC:
            p += 1
            continue
        n = 0
        while p + n < hi and data[rva_to_offset(secs, p + n)] == 0xCC:
            n += 1
        if n >= min_run:
            aligned = p + 8 + ((16 - ((p + 8) & 15)) & 15)
            return aligned, n
        p += n
    return None


def main(argv):
    if len(argv) != 2:
        raise SystemExit(__doc__)
    data = open(argv[1], "rb").read()
    image_base, timestamp, secs = sections(data)
    print(f"image base 0x{image_base:X}, build {timestamp}")
    ok = True
    if timestamp != KNOWN_TIMESTAMP:
        print(f"FAIL build is not {KNOWN_TIMESTAMP}")
        ok = False
    else:
        print(f"PASS build is {KNOWN_TIMESTAMP}")

    off = rva_to_offset(secs, CALL_SITE)
    if off is None:
        print("FAIL call site RVA is outside the image")
        return 1
    opcode = data[off]
    rel = struct.unpack_from("<i", data, off + 1)[0]
    target = (CALL_SITE + 5 + rel) & 0xFFFFFFFFFFFFFFFF
    if opcode == 0xE8 and target == CAMERA_UPDATE:
        print(f"PASS call at 0x{CALL_SITE:X} -> 0x{CAMERA_UPDATE:X}")
    else:
        print(f"FAIL call at 0x{CALL_SITE:X}: opcode {opcode:02X}, target 0x{target:X}")
        ok = False

    off = rva_to_offset(secs, CAMERA_UPDATE)
    prologue = data[off:off + len(CAMERA_PROLOGUE)]
    if prologue == CAMERA_PROLOGUE:
        print(f"PASS camera update prologue at 0x{CAMERA_UPDATE:X}")
    else:
        print(f"FAIL camera update prologue at 0x{CAMERA_UPDATE:X}: {prologue.hex(' ')}")
        ok = False

    cave = find_cave(data, secs, CALL_SITE)
    if cave:
        print(f"PASS int3 padding for the stub at RVA 0x{cave[0]:X} ({cave[1]} bytes in the run)")
    else:
        print("FAIL no usable int3 padding run near the call site")
        ok = False

    print("OK" if ok else "NOT THIS BUILD")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
