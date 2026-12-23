# Two overlapping windows of one square, each worked out alone, compared in the middle of their overlap.
import numpy as np, struct, subprocess, sys
from held import load
import os
D=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','unreal','Saved','LandLab','dumps')
def crop(n,x0,x1,y0,y1,fn):
    S,c,A=load(n)
    if os.environ.get('WHOLE'):
        # (What the game would read off the whole world, the level wanted, worked out once over the square.)
        w='whole_%s'%n
        if x0==0: subprocess.run([EXE,os.path.join(D,n+'.bin'),w,'save=1','quiet=1',*opts],capture_output=True,check=True)
        A=np.concatenate([A,np.fromfile(w+'_want.f32',np.float32).reshape(1,S,S)])
    B=A[:,y0:y1,x0:x1]
    open(fn,'wb').write(struct.pack('<4i d',1,x1-x0,len(B),0,c)+B.astype(np.float32).tobytes())
opts=sys.argv[1:]; EXE=os.path.join(os.path.dirname(os.path.abspath(__file__)),os.environ.get('BENCH','range')+'.exe')
for n in ('rmA','rmB','rmC','rhA','rhB','rpA'):
    # windows 440 cells wide, 240 overlapping: the middle of the overlap is 12 km inside each
    out=[]
    for i,(x0,x1) in enumerate(((0,440),(200,640))):
        crop(n,x0,x1,100,540,'w.bin'); subprocess.run([os.path.join(os.path.dirname(os.path.abspath(__file__)),os.environ.get('BENCH','range')+'.exe'),'w.bin','w%d'%i,'ox=%d'%x0,'oy=100',*opts],capture_output=True,check=True)
        out.append(np.fromfile('w%d_water.f32'%i,np.float32).reshape(440,440))
    a=out[0][60:380,310:330]/100; b=out[1][60:380,110:130]/100
    d=np.abs(a-b); rel=np.percentile(a,95)-np.percentile(a,5)
    print(n,'12 km in from both edges: differ by %.0f m at the middle place, %.0f m at the 90th of 100; relief there %.0f m'%(np.median(d),np.percentile(d,90),rel))
