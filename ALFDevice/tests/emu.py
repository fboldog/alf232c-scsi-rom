"""Runs the driver in Amiberry. Library for the tests; see tests/README in the main README.
run(name, rom, disks, startup, ...) boots a floppy with the given startup-sequence
and returns the files it wrote. Scratch files go to $ALFTEST_DIR."""
import os, subprocess, sys, time
sys.path.insert(0, os.path.expanduser('~/source/repos/RomDump/tests'))
from amiberry import Amiberry
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.environ['ALFTEST_DIR']
CMDS = os.environ.get('ALFTEST_CMDS', '')       # folder with your own Copy, Info, ... for tests
ROMS = os.path.expanduser('~/Amiberry/ROMs/')
KICK = {'31': ROMS + 'Kickstart-v3.1-rev40.68-1993-Commodore-A1200.rom', '322': ROMS + 'kick.a2000.46.143.rom',
        '323': ROMS + 'CDTVA500A600A2000.47.115.rom'}
CPU = {'68000': ['cpu_type=68000', 'cpu_model=68000', 'cpu_compatible=true', 'cpu_24bit_addressing=true'],
       '68030': ['cpu_type=68030', 'cpu_model=68030', 'cpu_compatible=false', 'cpu_24bit_addressing=true']}


def make_adf(path, startup, files):
    ss = path + '.ss'
    open(ss, 'w').write(startup)
    c = ['xdftool', '-f', path, 'format', 'ALFTEST', 'ffs', '+', 'boot', 'install', '+', 'makedir', 'S', '+', 'makedir', 'C',
         '+', 'write', ss, 'S/Startup-Sequence']
    for src, dst in files:
        c += ['+', 'write', src, dst]
    subprocess.run(c, check=True)


def start(name, rom, disks, adf=None, kick='31', cpu='68030', device_id=7, speed='max', extra=(), opts=''):
    w = os.path.join(W, name)
    os.makedirs(w, exist_ok=True)
    l = ['use_gui=no', 'kickstart_rom_file=' + KICK[kick], 'chipset=ecs_agnus' if cpu == '68000' else 'chipset=aga',
         'cpu_speed=' + speed, 'chipmem_size=2', 'fastmem_size=4', 'sound_output=none', 'floppy_speed=0',
         'alf3_rom_file=' + rom, 'alf3_rom_options=id=%d%s' % (device_id, opts)] + CPU[cpu] + list(extra)
    if adf:
        l += ['floppy0=' + adf, 'floppy0type=0', 'floppy0wp=false']
    for k, (sid, path, kind) in enumerate(disks):
        if kind == 'cd':
            l += ['cdimage0=%s,image' % path, 'uaehf%d=cd0,ro,:,0,0,0,2048,0,,scsi%d_alf3' % (k, sid)]
        else:
            l += ['hardfile2=rw,:%s,0,0,0,512,0,,scsi%d_alf3' % (path, sid),
                  'uaehf%d=hdf,rw,:%s,0,0,0,512,0,,scsi%d_alf3' % (k, path, sid)]
    uae = os.path.join(w, 't.uae')
    open(uae, 'w').write('\n'.join(l) + '\n')
    return Amiberry(uae, w), w


def fetch(adf, name, w):
    p = os.path.join(w, name)
    if os.path.exists(p):
        os.remove(p)
    subprocess.run(['xdftool', adf, 'read', name, p], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open(p, encoding='latin1').read() if os.path.exists(p) else None
