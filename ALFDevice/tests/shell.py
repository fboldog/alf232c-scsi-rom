import sys,time,os,hashlib
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import emu
name,rom,kick,cpu,secs,body=sys.argv[1:7]; opt=sys.argv[7:]
adf=emu.W+'/t7.adf'; cm=emu.CMDS+'/'
emu.make_adf(adf,'FailAt 21\n'+body.replace(';','\n')+'\nEcho "ALL DONE"\n',[(emu.HERE+'/build/ALFTest','C/ALFTest')]+[(cm+c,'C/'+c) for c in ('Info','Copy') if emu.CMDS])
a,w=emu.start('t7',rom,[(0,emu.W+'/ctl2.hdf','hd')],adf,kick,cpu,extra=opt)
try: time.sleep(int(secs)); a.shot(w+'/%s.png'%name)
finally: a.close()
