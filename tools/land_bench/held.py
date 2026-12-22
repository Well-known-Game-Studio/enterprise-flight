import numpy as np, struct, sys, zlib
import os
D=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','unreal','Saved','LandLab','dumps')
def load(n):
    b=open(f'{D}\\{n}.bin','rb').read(); _,S,N,_=struct.unpack('<4i',b[:16]); c=struct.unpack('<d',b[16:24])[0]
    return S,c,np.frombuffer(b,np.float32,offset=24).reshape(N,S,S)
def png(fn,a):
    h,w,_=a.shape; raw=b''.join(b'\0'+a[y].tobytes() for y in range(h))
    ch=lambda t,d: struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
    open(fn,'wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>2I5B',w,h,8,2,0,0,0))+ch(b'IDAT',zlib.compress(raw,6))+ch(b'IEND',b''))
if __name__ == "__main__":
    row=[]
    for n in ('rmA','rmB','rhB','rhA'):
        S,c,A=load(n); base,cur,held,mask,wat=A
        print(n,'held>0.5 dry %.2f%%'%(100*np.mean((held>0.5)&(wat<0.5)&(base>0))),'held>0.1 %.2f%%'%(100*np.mean((held>0.1)&(base>0))),'water',np.mean(wat>0.5).round(3),'mask mean',mask.mean().round(2))
        gy,gx=np.gradient(base/c); sh=np.clip((gx*0.5-gy*0.5+0.707)/np.sqrt(1+gx*gx+gy*gy),0,1); v=(60+190*sh)
        im=np.stack([v,v,v],-1); h=np.clip(held,0,1)[...,None]; im=im*(1-h)+np.array([40,90,255])*h; row.append(im[::-1].astype(np.uint8))
    png('held.png',np.concatenate([np.concatenate(row[:2],1),np.concatenate(row[2:],1)],0))
