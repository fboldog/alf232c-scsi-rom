import sys,time,os,subprocess
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import emu
B=emu.HERE+'/build/'; ISO=os.path.expanduser('~/Amiberry/CDROMs/AmigaOS3.2CD.iso')
kick,cpu,secs=sys.argv[1:4]; adf=emu.W+'/t2.adf'
ss='FailAt 21\nPath CD0:C ADD\nALFTest >DF0:out.txt\n'
for k,(d,f) in enumerate((('DH0','Fonts'),('DH1','Workbench3.2'),('DH2','Storage3.2'))):
    ss+='CD0:System/Format <NIL: >DF0:f%s.txt DRIVE %s: NAME T%s QUICK FFS INTL NOICONS\nCopy CD0:ADF/%s.adf %s:a.adf >>DF0:out.txt\n'%(d,d,d,f,d)
ss+='''MakeDir DH0:S
MakeDir DH0:C
Copy DF0:C/ALFTest DH0:C/ALFTest
Copy DF0:hdss DH0:S/Startup-Sequence
Copy DH1:a.adf DH0:b.adf
Copy DH2:a.adf DH1:b.adf
Info >DF0:info.txt
Echo >DF0:done.txt "done"
'''
hd=emu.W+'/hdss'; open(hd,'w').write('FailAt 21\nALFTest >DH0:out.txt\nEcho >DH0:booted.txt "booted from DH0"\n')
emu.make_adf(adf,ss,[(B+'ALFTest','C/ALFTest'),(hd,'hdss')])
a,w=emu.start('t2',B+'alfscsi-rw.bin',[(0,emu.W+'/big.hdf','hd'),(3,ISO,'cd')],adf,kick,cpu)
try:
    t=time.time()
    while time.time()-t<int(secs) and not os.path.exists(emu.W+'/never'): time.sleep(1)
    a.shot(w+'/end.png')
finally: a.close()
for n in('out.txt','fDH0.txt','fDH1.txt','fDH2.txt','info.txt','done.txt'): print('---',n); print(emu.fetch(adf,n,w))
if '--check' in sys.argv:
    os.makedirs(w+'/iso',exist_ok=True)
    for d,n,f in (('DH0','a.adf','Fonts'),('DH1','a.adf','Workbench3.2'),('DH2','a.adf','Storage3.2'),('DH0','b.adf','Workbench3.2'),('DH1','b.adf','Storage3.2')):
        o=w+'/%s-%s'%(d,n)
        if os.path.exists(o): os.remove(o)
        r=subprocess.run(['xdftool',emu.W+'/big.hdf','open','part='+d,'+','read',n,o],capture_output=True,text=True)
        ref=subprocess.run(['bsdtar','-xOf',ISO,'ADF/'+f+'.adf'],capture_output=True).stdout
        print(d,n,'identical' if os.path.exists(o) and open(o,'rb').read()==ref else 'WRONG '+r.stderr+r.stdout)
