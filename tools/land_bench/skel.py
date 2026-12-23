# The same two windows, but with the main valleys laid first over the whole square, one through every model cell (some 10 km),
# as the world's model would give them to every tile alike: each cell's lowest ground, let down the way its water runs.
import numpy as np, struct, subprocess, sys, heapq
from held import load, png
CELL=98
def skeleton(S,A,seed=5):
    base,cur,held,mask,wat=[a.copy() for a in A]; n=S//CELL+2; rng=np.random.default_rng(seed)
    P=np.zeros((n,n,2)); L=np.full((n,n),1e30); out=np.zeros((n,n),bool)
    for j in range(n):
        for i in range(n):
            y0,x0=(j-0.5)*CELL,(i-0.5)*CELL; ys=slice(max(int(y0),0),min(int(y0+CELL),S)); xs=slice(max(int(x0),0),min(int(x0+CELL),S))
            b=base[ys,xs]
            if b.size<200: out[j,i]=True; P[j,i]=(j*CELL,i*CELL); continue
            # the valley's place in the cell: its lowest smooth ground, a little off by chance
            lo=np.percentile(b,12); k=np.argmin(np.abs(b-lo)+rng.random(b.shape)*2000); yy,xx=np.unravel_index(k,b.shape)
            P[j,i]=(ys.start+0.5*b.shape[0]+0.6*(yy-0.5*b.shape[0]),xs.start+0.5*b.shape[1]+0.6*(xx-0.5*b.shape[1])); L[j,i]=lo
            if (held[ys,xs]>0.5).mean()>0.3 or i in(0,n-1) or j in(0,n-1): out[j,i]=True
    down=-np.ones((n,n),int); seen=np.zeros((n,n),bool); q=[]
    for j in range(n):
        for i in range(n):
            if out[j,i] and L[j,i]<1e29: heapq.heappush(q,(L[j,i],j,i)); seen[j,i]=True
    lev=L.copy(); area=np.ones((n,n)); order=[]
    while q:
        h,j,i=heapq.heappop(q); order.append((j,i))
        for dj in(-1,0,1):
            for di in(-1,0,1):
                a,b=j+dj,i+di
                if (dj or di) and 0<=a<n and 0<=b<n and not seen[a,b] and L[a,b]<1e29:
                    seen[a,b]=True; down[a,b]=j*n+i; lev[a,b]=max(L[a,b],h+3000); heapq.heappush(q,(lev[a,b],a,b))
    for j,i in order[::-1]:
        if down[j,i]>=0: area[down[j,i]//n,down[j,i]%n]+=area[j,i]
    for j,i in order:
        if down[j,i]<0: continue
        r=(down[j,i]//n,down[j,i]%n); p0,p1=P[j,i],P[r]; m=int(np.hypot(*(p1-p0))*2)+1; w=np.array([-(p1-p0)[1],(p1-p0)[0]]); am=rng.uniform(-0.12,0.12); am2=rng.uniform(-0.05,0.05)
        for t in np.linspace(0,1,m):
            y,x=p0+(p1-p0)*t+w*(am*np.sin(np.pi*t)+am2*np.sin(3*np.pi*t)); y,x=int(round(y)),int(round(x))
            if 0<=y<S and 0<=x<S and held[y,x]<0.5: held[y,x]=1; base[y,x]=lev[j,i]+(lev[r]-lev[j,i])*t**0.8
    return [base,cur,held,mask,wat]
def write(A,c,x0,x1,y0,y1,fn):
    B=np.stack(A)[:,y0:y1,x0:x1]; open(fn,'wb').write(struct.pack('<4i d',1,x1-x0,5,0,c)+B.astype(np.float32).tobytes())
if __name__=='__main__':
    opts=sys.argv[1:]
    for n in ('rmA','rmB','rhA','rhB','rpA'):
        S,c,A=load(n); A=skeleton(S,A); write(A,c,0,S,0,S,'k_%s.bin'%n)
        print(subprocess.run(['./range.exe','k_%s.bin'%n,'v3_%s'%n,'snow=3600',*opts],capture_output=True,text=True).stdout.split('water\'s')[1].strip()[:400])
        out=[]
        for i,(x0,x1) in enumerate(((0,440),(200,640))):
            write(A,c,x0,x1,100,540,'w.bin'); subprocess.run(['./range.exe','w.bin','w%d'%i,'ox=%d'%x0,'oy=100',*opts],capture_output=True,check=True)
            out.append(np.fromfile('w%d_water.f32'%i,np.float32).reshape(440,440))
        a=out[0][60:380,310:330]/100; b=out[1][60:380,110:130]/100; d=np.abs(a-b)
        print('==',n,'on one skeleton, 12 km in: differ by %.1f m at the middle place, %.1f m at the 90th, %.0f m at the 99th; relief %.0f m'%(np.median(d),np.percentile(d,90),np.percentile(d,99),np.percentile(a,95)-np.percentile(a,5)))
