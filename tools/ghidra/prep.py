#!/usr/bin/env python3
"""Helpers for decompile.sh: join and relocate hunks, name library calls, write a listing."""
import re, struct, subprocess, sys, pathlib

def link(src, base, out):
    d = pathlib.Path(src).read_bytes(); base = int(base, 16)
    L = lambda o: struct.unpack_from('>I', d, o)[0]
    o = 4
    while L(o): o += 4 + 4 * L(o)
    o += 4; o += 12 + 4 * (L(o + 8) - L(o + 4) + 1)
    hunks = []
    while o < len(d):
        t = L(o) & 0x3FFFFFFF; o += 4
        if t in (0x3E9, 0x3EA): n = L(o) * 4; hunks.append((bytearray(d[o+4:o+4+n]), [])); o += 4 + n
        elif t == 0x3EB: hunks.append((bytearray(L(o) * 4), [])); o += 4
        elif t == 0x3EC:
            while L(o):
                n, h = L(o), L(o + 4)
                hunks[-1][1].extend((L(o + 8 + 4 * i), h) for i in range(n)); o += 8 + 4 * n
            o += 4
        elif t != 0x3F2: raise SystemExit(f'hunk {t:#x} not handled')
    at, a = [], base
    for h, _ in hunks: at.append(a); a += len(h)
    for h, rel in hunks:
        for off, tgt in rel:
            struct.pack_into('>I', h, off, struct.unpack_from('>I', h, off)[0] + at[tgt])
    pathlib.Path(out).write_bytes(b''.join(bytes(h) for h, _ in hunks))

def lvos(fd, lib):
    out, bias = {}, 30
    for l in open(f'{fd}/{lib}_lib.fd', encoding='latin1'):
        if m := re.match(r'##bias (\d+)', l): bias = int(m[1])
        elif re.match(r'\w', l): out[bias] = l.split('(')[0]; bias += 6
    return out

# A6 holds exec almost everywhere; these offsets are used only with other libraries.
def names(fd):
    n = lvos(fd, 'exec'); n[90] = 'DisplayAlert (intuition)'
    n[72] = 'FindConfigDev (expansion)'; n[270] = 'WaitTOF (graphics) / AddTail (exec)'
    return n

# Registers in ALF.device's command functions: A2 = caller's IOStdReq, A3 = the
# structure DevOpen makes, A6 = device base.
IO = {0x18: 'io_Unit', 0x1C: 'io_Command', 0x1E: 'io_Flags', 0x1F: 'io_Error', 0x20: 'io_Actual',
      0x24: 'io_Length', 0x28: 'io_Data', 0x2C: 'io_Offset'}
OP = {0: 'unit', 4: 'openFlags', 0x46: 'req.io_Command', 0x49: 'req.io_Error', 0x4A: 'req.io_Actual',
      0x4E: 'req.io_Length', 0x52: 'req.io_Data', 0x56: 'req.io_Offset', 0x6C: 'cmd.scsi_Data',
      0x70: 'cmd.scsi_Length', 0x74: 'cmd.scsi_Actual', 0x78: 'cmd.scsi_Command',
      0x7C: 'cmd.scsi_CmdLength', 0x7E: 'cmd.scsi_CmdActual', 0x80: 'cmd.scsi_Flags',
      0x81: 'cmd.scsi_Status', 0x82: 'cmd.scsi_SenseData', 0x86: 'cmd.scsi_SenseLength',
      0x88: 'cmd.scsi_SenseActual', **{0x5A + i: f'sense[{i}]' for i in range(8)},
      **{0x62 + i: f'cdb[{i}]' for i in range(10)}}

def c_names(fd, src, out):
    n = names(fd); parts = re.split(r'(?m)^(?=/\* [0-9a-f]{8}  )', open(src).read())
    def call(m):
        k = int(m[2], 0); return f'{m[0]}/*{n[k]}*/' if k in n else m[0]
    for i, t in enumerate(parts):
        t = re.sub(r'\(\*\*\(code \*\*\)\(([^;\n]*?) \+ -(0x[0-9a-f]+|\d+)\)\)', call, t)
        if ('alf.device' in out or 'rom' in out) and re.match(r'/\* \w+  (Cmd_|Td_|ReadWrite|StartStop|RawEaster)', t):
            for reg, var, tab in (('A2', 'io', IO), ('A3', 'op', OP)):
                t = re.sub(r'\*\([\w ]+ \*+\)\(unaff_%s \+ (0x[0-9a-f]+|\d+)\)' % reg,
                           lambda m: f'{var}->{tab[int(m[1], 0)]}' if int(m[1], 0) in tab else m[0], t)
        parts[i] = t
    open(out, 'w').write(''.join(parts))

def asm(fd, binf, base, sym, objdump, out):
    n = names(fd); base = int(base, 16); data = pathlib.Path(binf).read_bytes().rstrip(b'\xff'); labels = {}
    for l in open(sym):
        if l.strip() and l[0] != '#':
            p = l.strip().lstrip('=').split(None, 2); labels[int(p[0], 16)] = (p[1], p[2] if len(p) > 2 else '')
    # Disassemble from each label, so data in between cannot shift the code after it.
    cuts = sorted(a for a in {base, *labels} if a < base + len(data)) + [base + len(data)]
    with open(out, 'w') as f:
        for a, b in zip(cuts, cuts[1:]):
            if a in labels: f.write(f'\n; {labels[a][1]}\n{labels[a][0]}:\n' if labels[a][1] else f'\n{labels[a][0]}:\n')
            t = subprocess.run([objdump, '-D', '-b', 'binary', '-m', 'm68k:68020', f'--adjust-vma={base}',
                f'--start-address={a}', f'--stop-address={b}', binf], capture_output=True, text=True, check=True).stdout
            for l in t.splitlines():
                m = re.match(r'\s*([0-9a-f]+):\t([0-9a-f ]+?)\s*(?:\t(.*))?$', l)
                if not m: continue
                ins = (m[3] or '').replace('\t', ' ').replace('%', '')
                k = re.search(r'j(?:sr|mp) fp@\(-(\d+)\)|j(?:sr|mp) -(\d+)\((?:a6|fp)\)', ins)
                note = '; ' + n[int(k[1] or k[2])] if k and int(k[1] or k[2]) in n else ''
                t2 = re.search(r'\b0x([0-9a-f]+)(?:\(pc\))?$', ins)
                if t2 and int(t2[1], 16) in labels: note = '; ' + labels[int(t2[1], 16)][0]
                raw = bytes.fromhex(m[2].replace(' ', ''))
                txt = ''.join(chr(c) if 32 <= c < 127 else '.' for c in raw)
                f.write(f'{int(m[1],16):06x}  {m[2]:<26}{ins:<38} |{txt:<10}| {note}'.rstrip() + '\n')

cmd, *a = sys.argv[1:]
{'link': link, 'names': c_names, 'asm': asm}[cmd](*a)
