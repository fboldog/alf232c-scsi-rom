#!/usr/bin/env python3
"""Decode the ALF 232C RAM snapshots in dump/ and compare them with ALF.device 2.13.

usage: analyze_dump.py [path/to/ALF.device]     (from BSC's Oktagon-13 install disk)
"""
import struct, sys, pathlib
ROOT = pathlib.Path(__file__).resolve().parent.parent
ALF, SOFT = 0x4000CCD4, 0x4000C0FC          # device bases = start of each file
REBASE = 0xE901A4                           # card address of ALF.device's first byte

class Mem:
    def __init__(s, data, base): s.d, s.b = data, base
    def B(s, a): return s.d[a - s.b]
    def W(s, a): return struct.unpack_from('>H', s.d, a - s.b)[0]
    def L(s, a): return struct.unpack_from('>I', s.d, a - s.b)[0]

a = Mem((ROOT / 'dump/alf-device.rom').read_bytes(), ALF)
s = Mem((ROOT / 'dump/softscsi-c9xae9-device.rom').read_bytes(), SOFT)

def library(m, base, what):
    print(f'{what} at {base:08x}: type {m.B(base+8)} (3=device) v{m.W(base+20)}.{m.W(base+22)} '
          f'neg {m.W(base+16):#x} pos {m.W(base+18):#x} opens {m.W(base+32)}')
    print(f'  succ {m.L(base):08x} pred {m.L(base+4):08x} name@{m.L(base+10):08x} id@{m.L(base+24):08x}')

library(a, ALF, 'alf-device.rom ')
library(s, SOFT, 'softscsi....rom')
vec = {}
for i, n in enumerate(('Open', 'Close', 'Expunge', 'Null', 'BeginIO', 'AbortIO'), 1):
    at = ALF - 6 * i
    assert s.W(at) == 0x4EF9
    vec[n] = s.L(at + 2)
print('ALF jump table (only in the softscsi file):', {k: f'{v:06x}' for k, v in vec.items()})

print('\nALF.device base')
print(f'  SoftSCSI.resource {a.L(ALF+50):08x}   unit list {"empty" if a.L(ALF+58) == ALF+62 else "in use"}')
t1, t2 = s.L(ALF + 54), a.L(ALF + 54)
print(f'  seconds counter: {t1} in softscsi file, {t2} in alf file')

print('\nSoftSCSI base')
print(f'  board/chip pointer {s.L(SOFT+0x19e):08x}  VBlank ticks {s.L(SOFT+0x1a2)} '
      f'({s.L(SOFT+0x1a2)/t1:.2f} per ALF second)')
print(f'  own SCSI ID {s.B(SOFT+0x199)}  last status {s.B(SOFT+0x19a):02x}  last interrupt {s.B(SOFT+0x19b):02x}')
for o in (0x1a6, 0x1bc):
    n = SOFT + o
    print(f'  interrupt server: type {s.B(n+8)} pri {s.B(n+9)} data {s.L(n+14):08x} code {s.L(n+18):06x}')
print('  resource: type %d name@%06x slots %s' % (s.B(0x4000cc88), s.L(0x4000cc8a),
      [f'{s.L(0x4000cc8e+4*i):08x}' for i in range(8)]))
for i in range(88):
    u = s.L(SOFT + 0x24 + 4 * i)
    if u:
        print(f'  unit slot {i}: struct {u:08x} opens {s.W(u+0x24)} number {s.L(u+0x26)} '
              f'id {s.B(u+0x38)} lun {s.B(u+0x39)>>5} identify {s.B(u+0x3a):02x}')

if len(sys.argv) > 1:
    f = pathlib.Path(sys.argv[1]).read_bytes()
    code = f[f.index(b'\x70\xff\x4e\x75\x4a\xfc'):]
    want = {'name': (a.L(ALF+10), b'ALF.device\0'), 'id': (a.L(ALF+24), b'ALF.device 2.13'),
            'task name': (a.L(ALF+0x72), b'ALF.device.task\0'),
            'Open': (vec['Open'], b'\x48\xe7'), 'Close': (vec['Close'], b'\x48\xe7'),
            'Expunge': (vec['Expunge'], b'\x48\xe7'), 'Null': (vec['Null'], b'\x70\x00\x4e\x75'),
            'BeginIO': (vec['BeginIO'], b'\x48\xe7'), 'AbortIO': (vec['AbortIO'], b'\x70\xfd\x4e\x75')}
    print(f'\nALF.device file against the card, first byte at {REBASE:06x}')
    ok = 0
    for k, (addr, b) in want.items():
        hit = code[addr-REBASE:].startswith(b); ok += hit
        print(f'  {k:10} {addr:06x} {"match" if hit else "NO MATCH"}')
    r = a.L(0x4000d18c); hit = code[r-REBASE-4:r-REBASE] == b'\x4e\xae\xfe\x38'; ok += hit
    print(f'  {"task PC":10} {r:06x} {"match, right after DoIO()" if hit else "NO MATCH"}')
    hit = struct.pack('>I', a.W(ALF+18)) in code; ok += hit
    print(f'  {"base size":10} {a.W(ALF+18):#x} {"match" if hit else "NO MATCH"}\n  {ok}/11')
