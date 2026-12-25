"""Only a CD drive, and the ALFBoot floppy left in: choosing Boot in the menu must
boot the CD, not the floppy. cdmenu.py kick cpu ro|rw name [iso]"""
import sys,time,os,shutil
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import emu
kick,cpu,var,name=sys.argv[1:5]
iso=os.path.expanduser(sys.argv[5] if len(sys.argv)>5 else '~/Amiberry/CDROMs/AmigaOS3.2CD.iso')
adf=emu.W+'/t8.adf'; shutil.copy(emu.HERE+'/build/ALFBoot-%s.adf'%var,adf)
a,w=emu.start('t8',emu.HERE+'/../dump/board0.rom',[(3,iso,'cd')],adf,kick,cpu)
t=time.time()
try:
    time.sleep(11)
    while time.time()<t+(85 if cpu=='68000' else 38): a.cmd('SEND_MOUSE',0,0,2); time.sleep(.3)
    a.cmd('SEND_MOUSE',0,0,0); a.shot(w+'/%s-menu.png'%name)
    a.key(68); time.sleep(50 if cpu=='68000' else 20); a.shot(w+'/%s-end.png'%name)
finally: a.close()
from PIL import Image
o=Image.new('RGB',(1504,576))
for k,s in enumerate(('menu','end')): o.paste(Image.open(w+'/%s-%s.png'%(name,s)).convert('RGB'),(752*k,0))
o.save(w+'/%s.png'%name)
