import sys,time,os,shutil
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import emu
kick,cpu,var,name=sys.argv[1:5]
adf=emu.W+'/t6.adf'; shutil.copy(emu.HERE+'/build/ALFBoot-%s.adf'%var,adf)
a,w=emu.start('t6',emu.HERE+'/../dump/board0.rom',[(0,emu.W+'/big.hdf','hd'),(3,os.path.expanduser('~/Amiberry/CDROMs/AmigaOS3.2CD.iso'),'cd')],adf,kick,cpu)
t=time.time()
try:
    time.sleep(11); print('eject',a.cmd('EJECT_FLOPPY',0))
    end=t+27
    while time.time()<end: a.cmd('SEND_MOUSE',0,0,2); time.sleep(.3)
    a.cmd('SEND_MOUSE',0,0,0); a.shot(w+'/%s-menu.png'%name)
    a.key(68); time.sleep(11); a.shot(w+'/%s-end.png'%name)
finally: a.close()
