#!/usr/bin/env python3
"""Makes the ready-made app's pictures from three original ones: wheel.png and title.png (on a clear background) and sky.png. Nothing in them
comes from the game. Usage: release_art.py <folder with the three> <out folder> [bc7enc from richgel999/bc7enc_rdo]
Makes icon.png, cover.png, backdrop.png, home.png, logo.png, background.raw (the setup screen) and, with bc7enc, pic0.dds and pic1.dds. GPL-3.0-or-later."""
import os,struct,subprocess,sys
import numpy as np; from PIL import Image,ImageDraw,ImageFilter
P,O=sys.argv[1]+'/',sys.argv[2]+'/'; os.makedirs(O,exist_ok=True); L=Image.LANCZOS; RUST,STEEL,CREAM=(190,98,66),(70,113,143),(232,206,121)
def tight(n):
    t=Image.open(P+n).convert('RGBA'); a=np.asarray(t)[:,:,3]>40; r=np.where(a.sum(1)>8)[0]; c=np.where(a.sum(0)>8)[0]; return t.crop((c[0],r[0],c[-1]+1,r[-1]+1))
W,T,S=tight('wheel.png'),tight('title.png'),Image.open(P+'sky.png').convert('RGB')
def sky(w,h):
    s=max(w/S.width,h/S.height); i=S.resize((round(S.width*s),round(S.height*s)),L); x=(i.width-w)//2; return i.crop((x,0,x+w,h))
def stripes(d,w,y,h,cs):
    for c in cs: d.rectangle((0,y,w,y+h-1),fill=c); y+=h
def band(im,y,h,u): d=ImageDraw.Draw(im); d.rectangle((0,y,im.width,y+h-1),fill=(122,34,40)); stripes(d,im.width,y+h+u,u,(RUST,STEEL,CREAM))
def wheel(im,x,y,D):
    s=Image.new('L',im.size); r=D//2; o=D//28; ImageDraw.Draw(s).ellipse((x-r+o,y-r+o,x+r+o,y+r+o),fill=120); im.paste((20,10,20),(0,0),s.filter(ImageFilter.GaussianBlur(D//30)))
    w=W.resize((D,D),L); im.paste(w,(x-r,y-r),w)
high=lambda w: round(T.height*w/T.width)
def title(im,x,y,w): t=T.resize((w,high(w)),L); im.paste(t,(x,y),t)
b=sky(3840,2160); band(b,760,800,22); wheel(b,1000,1160,1300); b.save(O+'backdrop.png'); title(b,1830,1160-high(1700)//2,1700); b.save(O+'home.png')
c=sky(1200,1800); band(c,900,560,12); wheel(c,600,600,960); title(c,170,1130,860); c.resize((600,900),L).save(O+'cover.png')
i=sky(1024,1024); band(i,600,270,12); wheel(i,512,500,850); i.resize((512,512),L).save(O+'icon.png')
l=Image.new('RGBA',(1280,high(1240)+40)); l.paste(T.resize((1240,high(1240)),L),(20,20)); l.save(O+'logo.png')
# Setup screen: the app draws its turning wheel at (500, 345) and the progress text at the lower right, so both places stay plain
s=sky(1920,1080); d=ImageDraw.Draw(s); d.rectangle((0,690,1920,1080),fill=(86,24,29)); stripes(d,1920,660,10,((156,97,72),STEEL,CREAM)); title(s,110,752,700); open(O+'background.raw','wb').write(s.tobytes())
if len(sys.argv)>3:
    subprocess.run([sys.argv[3],'-q','-g',O+'home.png',O+'pic0.dds'],check=True,stdout=subprocess.DEVNULL); f=bytearray(open(O+'pic0.dds','rb').read())
    assert len(f)==148+960*540*16 and f[84:88]==b'DX10' and struct.unpack_from('<I',f,128)[0]==98
    # The header words the PS5's home screen wants: one picture size, straight alpha (from prepare-assets.sh in PS5_Vulkan)
    struct.pack_into('<I',f,8,struct.unpack_from('<I',f,8)[0]|0x20000); struct.pack_into('<II',f,24,1,1); struct.pack_into('<I',f,144,1)
    for n in ('pic0.dds','pic1.dds'): open(O+n,'wb').write(f)
