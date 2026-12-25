#!/usr/bin/env python3
"""Check a 32 KB ALF 232C ROM dump, and optionally split it for the two chips.

usage: check_rom.py [rom] [--split DIR]     default rom: dump/board0.rom
"""
import argparse, pathlib, struct
ROOT = pathlib.Path(__file__).resolve().parent.parent
ap = argparse.ArgumentParser(); ap.add_argument('rom', nargs='?', default=ROOT / 'dump/board0.rom')
ap.add_argument('--split', metavar='DIR'); arg = ap.parse_args()
d = pathlib.Path(arg.rom).read_bytes()
L = lambda a: struct.unpack_from('>I', d, a)[0]
ok = len(d) == 0x8000
print(f'size {len(d)} {"ok" if ok else "should be 32768"}')
if not ok: raise SystemExit(1)
er = [(d[i] & 0xF0 | d[i + 2] >> 4) ^ (0xFF if i else 0) for i in range(0, 0x30, 4)]
print(f'autoconfig: type {er[0]:02x} manufacturer {er[4] << 8 | er[5]} product {er[1]} boot area {er[10] << 8 | er[11]:#x}')
# Each module stores: xor fix, long count, then the longs. Their sum and their xor
# with the fix are both 0; the ROM makes the same checks when it starts.
for name, a in ('ALF.device', 0x1F4), ('SoftSCSI', 0x1770), ('MountALF', 0x29EC):
    n, x, s = L(a - 4), L(a - 8), 0
    good = n * 4 <= len(d) - a
    for i in range(n if good else 0): s += L(a + 4 * i); x ^= L(a + 4 * i)
    good = good and not s & 0xFFFFFFFF and not x; ok &= good
    print(f'{name:11} {a:05x}-{a + 4 * n - 1:05x} checksums {"ok" if good else "BAD"}')
if arg.split and ok:
    out = pathlib.Path(arg.split); out.mkdir(parents=True, exist_ok=True)
    for name, half in ('even', d[0::2]), ('odd', d[1::2]):   # even = D8-D15, odd = D0-D7
        for chip, times in ('27c256', 2), ('27c512', 4):     # repeated: works at any A14/A15 level
            (out / f'{name}-{chip}.bin').write_bytes(half * times)
    print('chip images in', out)
raise SystemExit(not ok)
