"""Makes the PS5 button pictures from your own disc's files. Usage: P8_DISC=<disc folder> make.py <out folder>
The game stores each picture file compressed at a fixed size, so a new file is packed to exactly the old size."""
import os,struct,sys,zlib; from multiprocessing import Pool; import numpy as np
from xtex import *; import strip,glyphs
try: import zopfli.zlib as zopfli
except ImportError: zopfli=None
D=os.environ['P8_DISC']+'/DATA/COMPRESSED/'; OUT=sys.argv[1]+'/DATA/COMPRESSED/'
# Middle of each painted stick in the loading tips, per language
STICK={'':((52,51),(110,51)),'_f':((157,51),(212,51)),'_g':((225,52),(277,52)),'_i':((477,51),(534,51)),'_s':((174,51),(232,51))}
def load(name): return zlib.decompressobj(-15).decompress(open(D+name,'rb').read())
def pack(new,name):
    old=os.path.getsize(D+name); best=None
    for level in (9,8):
        for way in (0,1):
            c=zlib.compressobj(9,8,-15,level,way); x=c.compress(new)+c.flush()
            if best is None or len(x)<len(best): best=x
    if len(best)>old and zopfli: best=zopfli.compress(new,numiterations=5)[2:-4]
    d=zlib.decompressobj(-15); assert d.decompress(best)==new and d.eof
    if len(best)>old: return name,False
    os.makedirs(os.path.dirname(OUT+name),exist_ok=True); open(OUT+name,'wb').write(best+bytes(old-len(best))); return name,True
def zone(l):
    n='ZONES/global%s.pab.xen'%l; b=load(n); pak=load('ZONES/global%s.pak.xen'%l); e=struct.unpack('>8I',pak[352:384]); assert e[4]==0x0D53096F   # the ButtonsXenon font
    f=e[1]+352-len(pak); return pack(b[:f]+strip.new_font(b[f:f+e[2]])+b[f+e[2]:],n)
def tip(n):
    r='IMAGES/LOADINGSCREENS/load_tip_%s.img.xen'%n; b=load(r); raw=b[4096:4096+0x40000]; bl=untile(raw,1024,256); px=dxt5(bl); new=px.astype(float)
    g=(px[:,:,1].astype(int)-px[:,:,0]>40)&(px[:,:,3]>100); ys,xs=np.nonzero(g); cx,cy=(xs.min()+xs.max()+1)/2,(ys.min()+ys.max()+1)/2   # the green A
    big=n[2:] in ('','_f','_i'); q=34 if big else 31; s=38 if big else 35
    for k,x,y in [(3,cx,cy)]+[(k,x,y) for k,(x,y) in zip((19,22),STICK[n[2:]])]:
        w=q if k==3 else s; x0,y0=round(x-w/2),round(y-w/2); new[y0:y0+w,x0:x0+w]=glyphs.draw(k,w,w)
    ch=(np.abs(new-px).reshape(64,4,256,4,4).max((1,3,4))>0); bl=bl.copy(); bl[ch]=enc5(new)[ch]
    return pack(b[:4096]+retile(bl,raw)+b[4096+0x40000:],r)
def run(a): return zone(a[1]) if a[0]=='z' else tip(a[1])
if __name__=='__main__':
    J=[('z',l) for l in STICK]+[('t',n+l) for n in ('06','10') for l in STICK]
    with Pool(min(6,int(os.environ.get('JOBS') or 4))) as p: r=p.map(run,J,1)
    print('PS5 buttons:',sum(ok for _,ok in r),'of',len(r),'files'); left=[n for n,ok in r if not ok]
    if left: print('kept as on the disc (did not fit):',left)
