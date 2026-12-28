"""PS5 button pictures for the game's button strip (font ButtonsXenon), each in the box the Xbox one had."""
import struct; import numpy as np; from PIL import Image,ImageDraw,ImageFont,ImageFilter
S=8
def boxes(f):
    """(x, y, w, h) of the 23 pictures. Records of 24 bytes from 0x2009c: u0 v0 u1 v1, w h, baseline, a colour."""
    o=[]
    for i in range(23):
        u0,v0,u1,v1,w,h=struct.unpack('>4f2H',f[0x2009c+i*24:0x2009c+i*24+20]); o.append((round(u0*4096),round(v0*53),w,h))
    return o
SF='/usr/share/fonts/truetype/open-sans/OpenSans-ExtraBold.ttf'
def font(px,i=8):
    return ImageFont.truetype(SF,px)
C={'tri':(64,226,160),'sq':(255,105,180),'o':(255,86,86),'x':(124,178,232)}
def disc(d,w,h,rim=(150,156,170),face=(24,26,34)):
    m=min(w,h); x0=(w-m)//2; y0=(h-m)//2; p=S//2
    d.ellipse((x0+p,y0+p,x0+m-p,y0+m-p),fill=rim+(255,)); q=p+int(S*1.6); d.ellipse((x0+q,y0+q,x0+m-q,y0+m-q),fill=face+(255,)); return x0+m/2,y0+m/2,m/2
def face(kind):
    def f(im,w,h):
        d=ImageDraw.Draw(im); cx,cy,r=disc(d,w,h); c=C[kind]+(255,); t=int(S*4.2); k=r*.52
        if kind=='o': d.ellipse((cx-k,cy-k,cx+k,cy+k),outline=c,width=t)
        if kind=='x':
            for s in (1,-1):
                d.line((cx-k,cy-k*s,cx+k,cy+k*s),fill=c,width=t)
        if kind=='sq': k*=.9; d.rectangle((cx-k,cy-k,cx+k,cy+k),outline=c,width=t)
        if kind=='tri':
            k*=1.12; P=[(cx,cy-k),(cx+k*.95,cy+k*.62),(cx-k*.95,cy+k*.62)]; d.line(P+[P[0],P[1]],fill=c,width=t,joint='curve')
    return f
def fit(d,txt,cx,cy,maxw,px,fill,i=8):
    ft=font(px,i)
    while d.textlength(txt,font=ft)>maxw: px-=1; ft=font(px,i)
    l,t,r,b=d.textbbox((cx,cy),txt,font=ft,anchor='mm'); d.text((cx,2*cy-(t+b)/2),txt,font=ft,fill=fill,anchor='mm')   # centred on the letters themselves
def pill(txt,trigger=False):
    def f(im,w,h):
        d=ImageDraw.Draw(im); p=S//2; hh=min(h,int(w*.86)) if w<h*1.4 else h; y=(h-hh)//2; rad=int(hh*(.30 if trigger else .42))
        cor=(True,True,False,False) if trigger else (True,)*4
        d.rounded_rectangle((p,y+p,w-p,y+hh-p),rad,fill=(150,156,170,255),corners=cor); q=p+int(S*1.6); d.rounded_rectangle((q,y+q,w-q,y+hh-q),rad-S,fill=(24,26,34,255),corners=cor)
        fit(d,txt,w/2,h/2,w*.78,int(h*.62),(240,242,248,255))
    return f
def stick(txt,press):
    def f(im,w,h):
        d=ImageDraw.Draw(im); cx,cy,r=disc(d,w,h); 
        d.ellipse((cx-r*.72,cy-r*.72,cx+r*.72,cy+r*.72),outline=(96,102,116,255),width=S)
        fit(d,txt,cx,cy+(r*.12 if press else 0),r*1.1,int(r*.95),(240,242,248,255))
        if press: d.polygon([(cx-r*.36,cy-r*.98),(cx+r*.36,cy-r*.98),(cx,cy-r*.5)],fill=(240,242,248,255))
    return f
def options(im,w,h):
    d=ImageDraw.Draw(im); fit(d,'OPTIONS',w/2,h*.17,w*.98,int(h*.32),(225,228,236,255)); ww=h*.36; y0=h*.36; y1=h*.97
    d.rounded_rectangle((w/2-ww/2,y0,w/2+ww/2,y1),int(ww/2),fill=(150,156,170,255)); q=int(S*1.5); d.rounded_rectangle((w/2-ww/2+q,y0+q,w/2+ww/2-q,y1-q),int(ww/2)-q,fill=(24,26,34,255))
    for k in (-1,0,1): yy=(y0+y1)/2+k*S*3.6; d.line((w/2-ww*.2,yy,w/2+ww*.2,yy),fill=(240,242,248,255),width=int(S*1.5))
def touch(im,w,h):
    d=ImageDraw.Draw(im); fit(d,'TOUCHPAD',w/2,h*.17,w*.98,int(h*.32),(225,228,236,255)); a=w*.16; y0=h*.38; y1=h*.95; P=lambda q:[(a+q,y0+q),(w-a-q,y0+q),(w-a-w*.07-q,y1-q),(a+w*.07+q,y1-q)]
    d.polygon(P(0),fill=(150,156,170,255)); d.polygon(P(int(S*1.6)),fill=(24,26,34,255)); d.ellipse((w/2-S*2.6,(y0+y1)/2-S*2.6,w/2+S*2.6,(y0+y1)/2+S*2.6),fill=(240,242,248,255))
def both(im,w,h):
    a=int(w*.42); 
    for t,x in (('L1',0),('R1',w-a)):
        g=Image.new('RGBA',(a,h)); pill(t)(g,a,h); im.alpha_composite(g,(x,0))
    fit(ImageDraw.Draw(im),'+',w/2,h*.48,w*.16,int(h*.7),(240,242,248,255))
# order of the strip: Y X B A, arrows (kept), START BACK, diagonal arrows (kept), LB RB LT RT LB+RB, sticks
G={0:face('tri'),1:face('sq'),2:face('o'),3:face('x'),8:options,9:touch,14:pill('L1'),15:pill('R1'),16:pill('L2',1),17:pill('R2',1),18:both,19:stick('L3',1),20:stick('L',0),21:stick('R',0),22:stick('R3',1)}
def draw(i,w,h):
    im=Image.new('RGBA',(w*S,h*S)); G[i](im,w*S,h*S); a=np.asarray(im,float); al=a[:,:,3:]/255; p=np.concatenate([a[:,:,:3]*al,a[:,:,3:]],2).reshape(h,S,w,S,4).mean((1,3))
    A=p[:,:,3:]; rgb=np.where(A>0,p[:,:,:3]/np.maximum(A/255,1e-6),0); return np.concatenate([rgb,A],2).clip(0,255)
