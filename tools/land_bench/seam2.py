# As seam.py, in wider windows (54 of 64 km, the middle of the overlap 22 km inside each), so few valleys' grounds are cut.
import os, sys, numpy as np, subprocess
os.environ['WHOLE']='1'; os.environ['BENCH']='shape'
import importlib; argv=sys.argv; sys.argv=[argv[0]]+argv[1:]
src=open('seam.py').read().split("for n in (")[0]; exec(src)
for n in ('rmA','rmB','rmC','rhA','rhB','rpA'):
    o=[]
    for i,(x0,x1) in enumerate(((0,540),(100,640))):
        crop(n,x0,x1,0,640 if x1-x0==640 else 540,'w.bin') if False else None
        S,c,A=load(n); w='whole_%s'%n
        if x0==0: subprocess.run([EXE,os.path.join(D,n+'.bin'),w,'save=1','quiet=1',*opts],capture_output=True,check=True)
        A=np.concatenate([A,np.fromfile(w+'_want.f32',np.float32).reshape(1,S,S)]); B=A[:,50:590,x0:x1]
        open('w.bin','wb').write(struct.pack('<4i d',1,540,len(B),0,c)+B.astype(np.float32).tobytes())
        subprocess.run([EXE,'w.bin','w%d'%i,'ox=%d'%x0,'oy=50','quiet=1',*opts],capture_output=True,check=True)
        o.append(np.fromfile('w%d_water.f32'%i,np.float32).reshape(540,540))
    a=o[0][220:320,310:330]/100; b=o[1][220:320,210:230]/100; d=np.abs(a-b)
    print(n,'22 km in: differ by %.2f m at the middle place, %.2f m at the 90th, %.1f m at the most'%(np.median(d),np.percentile(d,90),d.max()))
