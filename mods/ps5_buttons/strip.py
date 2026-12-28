from xtex import *; import glyphs
def new_font(f):
    """The ButtonsXenon font with PS5 pictures. Same size, positions and table; blocks that did not change stay as they were."""
    raw=f[0x22000:0x22000+0x80000]; bl=np.frombuffer(raw,dtype='>u2').astype('<u2').view(np.uint8).reshape(32,1024,16).copy(); px=dxt5(bl); new=px.astype(float).copy()
    for i,(x,y,w,h) in enumerate(glyphs.boxes(f)):
        if i not in glyphs.G: continue
        new[0:53,x-1:x+w+1]=0; g=glyphs.draw(i,w,h); g[:,:,3]*=0.5; new[y:y+h,x:x+w]=g
    ch=(np.abs(new-px).reshape(32,4,1024,4,4).max((1,3,4))>0); e=enc5(new); bl[ch]=e[ch]
    return f[:0x22000]+swap(bl)+f[0x22000+0x80000:]
