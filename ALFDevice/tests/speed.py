"""ALFSpeed on a disk with the 24-bit DMA mask, with memory above 16 MB: data right at
every transfer size, few commands per write. speed.py kick cpu [secs]"""
import sys,os,time,struct,subprocess
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); import emu
kick,cpu=sys.argv[1:3]; secs=int(sys.argv[3]) if len(sys.argv)>3 else 45
hdf=emu.W+'/speed.hdf'
if os.path.exists(hdf): os.remove(hdf)
subprocess.run(['rdbtool',hdf,'create','size=300Mi','+','init','rdb_cyls=2','+','add','size=250MiB','name=DH0','dostype=DOS3'],check=True)
f=open(hdf,'r+b')
for b in range(16):
    f.seek(b*512); d=bytearray(f.read(512))
    if d[:4]==b'PART':
        n=struct.unpack('>I',d[4:8])[0]; d[0xb4:0xbc]=struct.pack('>II',0xffffff,0xfffffe); d[8:12]=bytes(4)
        d[8:12]=struct.pack('>I',-sum(struct.unpack('>%dI'%n,d[:4*n]))&0xffffffff); f.seek(b*512); f.write(d)
f.close()
adf=emu.W+'/speed.adf'
emu.make_adf(adf,'FailAt 21\nCD0:System/Format <NIL: >NIL: DRIVE DH0: NAME T QUICK FFS INTL NOICONS\nALFSpeed CD0:ADF/Locale.adf DH0: LOG SYS:o\nEcho >DF0:done "done"\n',[(emu.HERE+'/build/ALFSpeed','C/ALFSpeed')])
x=['cpu_24bit_addressing=false','fastmem_size=0','z3mem_size=64'] if cpu!='68000' else []
a,w=emu.start('speed',emu.HERE+'/build/alfscsi-rw.bin',[(1,hdf,'hd'),(3,os.path.expanduser('~/Amiberry/CDROMs/AmigaOS3.2CD.iso'),'cd')],adf,kick,cpu,extra=x)
try: time.sleep(secs); a.shot(w+'/end.png')
finally: a.close()
print(emu.fetch(adf,'o',w)); print('done:',emu.fetch(adf,'done',w))
