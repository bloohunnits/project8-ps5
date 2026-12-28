"""Usage: make_kit.py <compiler's -### line> <folder of .d files> <out>: args.txt, the options that compile the game's code, and headers.pack, every header it reads. GPL-3.0-or-later."""
import glob,os,shlex,sys
line,deps,out=sys.argv[1:]; a=shlex.split(open(line).read()); a=a[a.index('-cc1')+1:]; o=[]; i=0
while i<len(a):
    x=a[i]
    if x in ('-o','-x','-main-file-name'): i+=2; continue
    if x!='/gen/X.cpp' and not x.startswith(('-fdebug-compilation-dir','-fcoverage-compilation-dir')): o.append(x)
    i+=1
open(out+'/args.txt','w').write('\n'.join(o)+'\n'); s=set()
for f in glob.glob(deps+'/*.d'):
    for w in open(f).read().replace('\\\n',' ').split()[1:]: s.add(os.path.normpath(w))
s=sorted(x for x in s if not x.startswith('/gen/'))      # never the converted code itself
with open(out+'/headers.pack','wb') as p:
    for x in s: d=open(x,'rb').read(); p.write(('%s %d\n'%(x,len(d))).encode()+d+b'\0')
print(len(s),'headers')
