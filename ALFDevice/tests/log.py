"""The ALFBoot floppy saves ALFTest.log: a CD only. log.py kick cpu ro|rw [wp]"""
import sys,time,os,shutil
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import emu
kick,cpu,var=sys.argv[1:4]; wp=sys.argv[4:]==['wp']
adf=emu.W+'/t9.adf'; os.path.exists(adf) and os.remove(adf); shutil.copyfile(emu.HERE+'/build/ALFBoot-%s.adf'%var,adf)
if wp: os.chmod(adf,0o444)          # Amiberry then reports it as write-protected
a,w=emu.start('t9',emu.HERE+'/../dump/board0.rom',[(3,os.path.expanduser('~/Amiberry/CDROMs/AmigaOS3.2CD.iso'),'cd')],adf,kick,cpu)
try: time.sleep(45); a.shot(w+'/%s.png'%('wp' if wp else 'end'))
finally: a.close()
print(emu.fetch(adf,'ALFTest.log',w))
