#!/usr/bin/env python3
"""Builds the alfscsi.device boot ROM.
SPDX-License-Identifier: GPL-3.0-or-later
Based on mastercard.device, https://github.com/fboldog/mtec-mastercard

    pack.py DRIVER_HUNK DIAG_O OUT_PREFIX

Writes OUT_PREFIX.bin, the 32 KB the card shows, and for the two EPROMs, which
hold the even and the odd bytes, OUT_PREFIX-{even,odd}-27c256.bin and
-27c512.bin (the same 16 KB repeated, so any level on the unused address lines
finds it). The image holds only our own code.
"""
import hashlib
import struct
import sys

ROM = 0x8000
DA = 0x80
BLOB = 0x180            # also in build.sh, for diag.s

# The card's own identity, so programs still find it.
ER_TYPE = 0xD1          # Zorro II, DiagArea valid, 64 KB
ER_PRODUCT = 3
ER_FLAGS = 0x40
ER_MANUFACTURER = 2049
ER_DIAGVEC = DA


def fail(msg):
    sys.exit("pack: " + msg)


def hunks(path):
    """Returns ([(memory bytes, data bytes)], [(hunk, offset, target hunk)], symbols)."""
    b = open(path, "rb").read()
    i = 0

    def L():
        nonlocal i
        v = struct.unpack(">L", b[i:i + 4])[0]
        i += 4
        return v
    if L() != 0x3F3:
        fail("driver is not an Amiga executable")
    while L():
        pass
    L()
    first, last = L(), L()
    sizes = [(L() & 0x3FFFFFFF) * 4 for _ in range(last - first + 1)]
    data = [b""] * len(sizes)
    relocs, syms = [], {}
    h = 0
    while i < len(b):
        t = L() & 0x3FFFFFFF
        if t in (0x3E9, 0x3EA):
            n = L()
            data[h] = b[i:i + n * 4]
            i += n * 4
        elif t == 0x3EB:
            L()
        elif t == 0x3EC:
            while True:
                n = L()
                if not n:
                    break
                th = L()
                for _ in range(n):
                    relocs.append((h, L(), th))
        elif t == 0x3F0:
            while True:
                n = L()
                if not n:
                    break
                name = b[i:i + n * 4].rstrip(b"\0").decode()
                i += n * 4
                syms[name] = (h, L())
        elif t == 0x3F1:
            n = L()
            i += n * 4
        elif t == 0x3F2:
            h += 1
        else:
            fail("unsupported hunk type %x in the driver" % t)
    return list(zip(sizes, data)), relocs, syms


def blob(path):
    hs, relocs, syms = hunks(path)
    base, off = [], 0
    for size, _ in hs:
        base.append(off)
        off += (size + 3) & ~3
    total = off
    # Code and data are stored; a trailing bss hunk is just memory.
    stored = bytearray()
    for k, (size, data) in enumerate(hs):
        if any(len(d) for _, d in hs[k:]):
            stored += data.ljust((size + 3) & ~3, b"\0")
    img = bytearray(stored)
    fix = []
    for h, o, th in relocs:
        p = base[h] + o
        if p + 4 > len(img):
            fail("relocation outside the stored image")
        v = struct.unpack(">L", img[p:p + 4])[0] + base[th]
        img[p:p + 4] = struct.pack(">L", v)
        fix.append(p)
    tag = img.find(b"\x4a\xfc")
    while tag >= 0 and struct.unpack(">L", img[tag + 2:tag + 6])[0] != tag:
        tag = img.find(b"\x4a\xfc", tag + 2)
    if tag < 0:
        fail("no RomTag in the driver")
    if total > 0xFFFF:
        fail("driver is over 64 KB, too big for 16-bit relocation offsets")
    table = b"".join(struct.pack(">H", p) for p in sorted(fix))
    mem = (total + 3) & ~3
    return struct.pack(">4L", mem, len(img), len(fix), tag) + bytes(img) + table, len(fix)


def diagarea(path):
    b = open(path, "rb").read()
    i = 0
    while i < len(b):
        t, n = struct.unpack(">2L", b[i:i + 8])
        i += 8
        t &= 0x3FFFFFFF
        if t == 0x3E9:
            size = struct.unpack(">H", b[i + 2:i + 4])[0]
            return b[i:i + size]
        if t in (0x3E7, 0x3E8):
            i += n * 4
    fail("no code in " + path)


def autoconfig():
    """High nibbles at 0, 4, 8..., low ones 2 bytes on, inverted but the first."""
    er = bytearray(32)
    er[0], er[1], er[2] = ER_TYPE, ER_PRODUCT, ER_FLAGS
    er[4:6] = struct.pack(">H", ER_MANUFACTURER)
    er[10:12] = struct.pack(">H", ER_DIAGVEC)
    out = bytearray()
    for k, v in enumerate(er):
        if k:
            v ^= 0xFF
        out += bytes([v & 0xF0] * 2 + [v << 4 & 0xF0] * 2)
    out[1] &= ~0x10             # as in the original ROM: odd byte without "DiagArea valid"
    out[0x28:0x30] = bytes.fromhex("ffffffff7fffffff")     # er_InitDiagVec with its low nibbles set
    out[0x40:0x44] = bytes(4)   # the interrupt register reads as 0
    return out


def main():
    if len(sys.argv) != 4:
        fail("usage: pack.py DRIVER_HUNK DIAG_O OUT_PREFIX")
    b, nfix = blob(sys.argv[1])
    da = diagarea(sys.argv[2])
    if DA + len(da) > BLOB:
        fail("DiagArea is %d bytes, room for %d" % (len(da), BLOB - DA))
    if BLOB + len(b) > ROM:
        fail("driver is %d bytes too big" % (BLOB + len(b) - ROM))
    img = bytearray(b"\xff" * ROM)
    img[0:DA] = autoconfig()
    img[DA:DA + len(da)] = da
    img[BLOB:BLOB + len(b)] = b
    out = sys.argv[3]
    files = {".bin": bytes(img)}
    for name, half in (("even", bytes(img[0::2])), ("odd", bytes(img[1::2]))):
        files["-%s-27c256.bin" % name] = half * 2
        files["-%s-27c512.bin" % name] = half * 4
    print("DiagArea %d bytes, driver %d bytes, %d relocations, %d bytes free" %
          (len(da), len(b), nfix, ROM - BLOB - len(b)))
    for n, d in files.items():
        open(out + n, "wb").write(d)
        print("%6d  %s  %s%s" % (len(d), hashlib.sha1(d).hexdigest(), out.split("/")[-1], n))


main()
