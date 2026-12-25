import sys,time,os,shutil
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import emu
kick,cpu,secs,var,name=sys.argv[1:6]
adf=emu.W+'/t5.adf'; shutil.copy(emu.HERE+'/build/ALFBoot-%s.adf'%var,adf)
a,w=emu.start('t5',emu.HERE+'/../dump/board0.rom',[(0,emu.W+'/big.hdf','hd')],adf,kick,cpu)
t=time.time()
try:
    for s in secs.split(','):
        time.sleep(max(0,int(s)-(time.time()-t))); a.shot(w+'/%s-%s.png'%(name,s))
finally: a.close()
from PIL import Image
f=secs.split(','); o=Image.new('RGB',(752*len(f),576))
for k,s in enumerate(f): o.paste(Image.open(w+'/%s-%s.png'%(name,s)).convert('RGB'),(752*k,0))
o.save(w+'/%s.png'%name)
