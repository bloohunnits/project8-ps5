#!/usr/bin/env python3
"""Packs the built app into a zip that can be shared: only the files on the list below, so nothing made from a disc, no mods and no music
can slip in. Usage: release.py <version> [unpacked disc folder, to check that none of its data is in the zip]. GPL-3.0-or-later."""
import hashlib,json,os,re,sys,zipfile
R=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); A=R+'/out/PPSA99808/'; V=sys.argv[1]; OUT=R+'/out/Project8-PS5-%s.zip'%V
APP=['eboot.bin','setup.bin','sce_module/libc.prx','sce_sys/param.json','sce_sys/icon0.png']+['kit/'+f for f in 'args.txt background.raw buttons.raw buttons.txt disc.sha256 font.raw game.ld game.map game_glue.o headers.pack manifest.toml version.txt'.split()]
MAYBE=['sce_sys/pic0.dds','sce_sys/pic1.dds']   # music (snd0.at9) is never packed: songs belong to others
TEXT=['LICENSE','NOTICE.md']+[os.path.relpath(d+'/'+f,R) for d,_,fs in sorted(os.walk(R+'/licenses')) for f in sorted(fs) if f.endswith('.txt')]
known=set(APP+MAYBE+['sce_sys/snd0.at9']); extra=[p for d,_,f in os.walk(A) for x in f for p in [os.path.relpath(d+'/'+x,A)] if p not in known and not p.startswith('mods/')]
if extra: sys.exit('not on the list, look at these first: %s'%extra)
files=[(f,A+f) for f in APP+[f for f in MAYBE if os.path.exists(A+f)]]+[('legal/'+f,R+'/'+f) for f in TEXT]
data={n:open(p,'rb').read() for n,p in files}
P=json.loads(data['sce_sys/param.json']); P['pubtools'].pop('loudnessSnd0',None); data['sce_sys/param.json']=json.dumps(P,indent=2).encode()
bad=[(n,m[0][:60]) for n,b in data.items() for m in re.finditer(rb'/Users/[A-Za-z]+|192\.168\.\d+\.\d+|[A-Za-z0-9._%+-]+@(?:gmail|icloud|outlook|yahoo)\.com|gh[pousr]_[A-Za-z0-9]{20,}',b)]
bad=[x for x in bad if not (b'@' in x[1] and (x[0]=='kit/headers.pack' or x[0].startswith('legal/licenses/third-party/')))]   # authors named in open source files
if bad: sys.exit('private details: %s'%bad[:10])
if len(sys.argv)>2:
    import numpy as np; need={}
    for d,_,fs in os.walk(sys.argv[2]):
        for x in fs:
            p=d+'/'+x; z=os.path.getsize(p)
            with open(p,'rb') as f:
                for k in range(1,6):
                    f.seek(z*k//6); b=f.read(32)
                    if len(b)==32 and len(set(b))>11: need[np.frombuffer(b[:8],'<u8')[0]]=(b,x)
    keys=np.array(sorted(need),dtype=np.uint64); hits=[]
    for n,b in data.items():
        for s in range(8):
            a=np.frombuffer(b,dtype='<u8',count=max(0,(len(b)-s)//8),offset=min(s,len(b))) if len(b)>s+8 else np.zeros(0,np.uint64)
            i=np.searchsorted(keys,a); i[i==len(keys)]=0
            for at in np.nonzero(keys[i]==a)[0]:
                w,x=need[a[at]]; o=int(at)*8+s
                if b[o:o+32]==w: hits.append((n,x,o))
    print('disc check: %d samples from the disc, %d found in the zip'%(len(keys),len(hits)))
    if hits: sys.exit('from the disc: %s'%hits[:10])
with zipfile.ZipFile(OUT,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
    for n in sorted(data): i=zipfile.ZipInfo('PPSA99808/'+n,(2026,12,28,0,0,0)); i.external_attr=0o644<<16; i.compress_type=zipfile.ZIP_DEFLATED; z.writestr(i,data[n])
with zipfile.ZipFile(OUT) as z: assert z.testzip() is None; [print('%10d %s'%(i.file_size,i.filename)) for i in z.infolist()]
print(OUT,os.path.getsize(OUT),hashlib.sha256(open(OUT,'rb').read()).hexdigest())
