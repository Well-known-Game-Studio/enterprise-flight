# How high the land as drawn stands, and its relief, before (old/) and now, for each square.
import numpy as np, sys, struct
from held import load
def old(n):
    b=open('old/%s.bin'%n,'rb').read(); _,S,N,_=struct.unpack('<4i',b[:16]); return np.frombuffer(b,np.float32,offset=24).reshape(N,S,S)
def rel(h,w,km):
    k=int(km*10); return np.median([h[j:j+k,i:i+k].max()-h[j:j+k,i:i+k].min() for j in range(0,h.shape[0]-k+1,k) for i in range(0,h.shape[1]-k+1,k) if w[j:j+k,i:i+k].mean()<.3])/100
for n in ('rmA','rmB','rmC','rhA','rhB','rpA','rpB'):
    S,c,A=load(n); B=old(n); w=A[4]>.5; g=~w&(A[0]>0)
    print(n,'before: mean %.0f, top %.0f, relief 1/3/10 km %.0f/%.0f/%.0f | now: mean %.0f, top %.0f, %.0f/%.0f/%.0f'%(B[1][g].mean()/100,B[1].max()/100,*(rel(B[1],w,k) for k in(1,3,10)),A[1][g].mean()/100,A[1].max()/100,*(rel(A[1],w,k) for k in(1,3,10))))
