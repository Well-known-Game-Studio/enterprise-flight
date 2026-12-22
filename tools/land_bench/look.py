# A window of a square: the shaped land's shade, and over it the valleys' floors by how far under (blue) or over (red) today's land they lie.
import numpy as np, sys
from held import load, png
n,x0,x1,y0,y1,out=sys.argv[1],*map(int,sys.argv[2:6]),sys.argv[6]
S,c,A=load(n); W=np.fromfile(out,np.float32).reshape(S,S)
base,mask,lev=A[0],A[5],A[6]
d=(lev-base)/100; m=(mask>0)&(A[2]<=0.5)
print(n,'valley floors over the land by 50 m and more: %.1f%%, under it by 300 m and more: %.1f%%; middle %.0f m'%(100*np.mean(d[m]>50),100*np.mean(d[m]<-300),np.median(d[m])))
gy,gx=np.gradient(W/c); v=60+190*np.clip((gx*0.5-gy*0.5+0.707)/np.sqrt(1+gx*gx+gy*gy),0,1); im=np.stack([v]*3,-1)
k=np.clip(np.abs(d)/300,0.15,1)[...,None]; col=np.where((d>0)[...,None],np.array([255,40,40.]),np.array([40,90,255.])); im=np.where(m[...,None],im*(1-k)+col*k,im)
im[A[2]>0.5]*=np.array([0.6,0.8,1.0])
w=im[y0:y1,x0:x1][::-1].repeat(3,0).repeat(3,1); png('out/look_%s.png'%n,w.astype(np.uint8).copy())
if len(sys.argv)>7:
    r=int(sys.argv[7]); print('row',r); print(' '.join('%d:%.0f/%.0f%s'%(i,base[r,i]/100,W[r,i]/100,'v%.0f'%(lev[r,i]/100) if m[r,i] else '') for i in range(x0,x1,6)))
