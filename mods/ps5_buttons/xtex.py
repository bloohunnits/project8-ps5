import numpy as np
def tile_index(W,H,bpb):
    """Xbox 360 2D tiled block offsets (in blocks) for a W x H block surface."""
    x,y=np.meshgrid(np.arange(W),np.arange(H)); aw=(W+31)&~31; l=(bpb>>2)+((bpb>>1)>>(bpb>>2))
    macro=((x>>5)+(y>>5)*(aw>>5))<<(l+7)
    micro=(((x&7)+((y&6)<<2))<<l)
    off=macro+((micro&~15)<<1)+(micro&15)+((y&8)<<(3+l))+((y&1)<<4)
    return (((off&~511)<<3)+((off&448)<<2)+(off&63)+((y&16)<<7)+(((((y&8)>>2)+(x>>3))&3)<<6))>>l
def untile(raw,w,h,bpb=16):
    W,H=(w+3)//4,(h+3)//4; a=np.frombuffer(raw,dtype='>u2').astype('<u2').view(np.uint8).reshape(-1,bpb)
    return a[tile_index(W,H,bpb)]          # H,W,16 little endian blocks
def retile(blocks,raw,bpb=16):
    H,W=blocks.shape[:2]; a=np.frombuffer(raw,dtype='>u2').astype('<u2').view(np.uint8).reshape(-1,bpb).copy()
    a[tile_index(W,H,bpb)]=blocks
    return a.reshape(-1).view('<u2').astype('>u2').tobytes()
def dxt5(bl):
    H,W=bl.shape[:2]; b=bl.reshape(-1,16).astype(np.int64); n=len(b)
    a0,a1=b[:,0],b[:,1]; A=np.zeros((n,8)); A[:,0]=a0;A[:,1]=a1; g=a0>a1
    for i in range(1,7): A[:,i+1]=np.where(g,((7-i)*a0+i*a1)/7, ((5-i)*a0+i*a1)/5 if i<5 else (0 if i==5 else 255))
    bits=sum(b[:,2+i]<<(8*i) for i in range(6)); al=np.stack([A[np.arange(n),(bits>>(3*i))&7] for i in range(16)],1)
    c0=b[:,8]|b[:,9]<<8; c1=b[:,10]|b[:,11]<<8
    e=lambda c:np.stack([(c>>11)*255/31,((c>>5)&63)*255/63,(c&31)*255/31],1)
    p=np.stack([e(c0),e(c1),(2*e(c0)+e(c1))/3,(e(c0)+2*e(c1))/3],1); ci=sum(b[:,12+i]<<(8*i) for i in range(4))
    rgb=np.stack([p[np.arange(n),(ci>>(2*i))&3] for i in range(16)],1)
    px=np.concatenate([rgb,al[:,:,None]],2).reshape(H,W,4,4,4).transpose(0,2,1,3,4).reshape(H*4,W*4,4)
    return px.round().astype(np.uint8)
def enc5(px):
    """H x W x 4 -> DXT5 blocks (little endian)."""
    H,W=px.shape[0]//4,px.shape[1]//4; p=px.reshape(H,4,W,4,4).transpose(0,2,1,3,4).reshape(-1,16,4).astype(float); n=len(p); out=np.zeros((n,16),np.uint8)
    al=p[:,:,3]; a0=al.max(1).round(); a1=al.min(1).round(); lev=np.stack([a0,a1]+[((7-i)*a0+i*a1)/7 for i in range(1,7)],1)
    ix=np.abs(al[:,:,None]-lev[:,None,:]).argmin(2).astype(np.uint64); ix[a0<=a1]=0; bits=np.zeros(n,np.uint64)
    for i in range(16): bits|=ix[:,i]<<np.uint64(3*i)
    out[:,0]=a0; out[:,1]=a1
    for i in range(6): out[:,2+i]=(bits>>np.uint64(8*i))&np.uint64(255)
    wt=al+.01; mu=(p[:,:,:3]*wt[:,:,None]).sum(1)/wt.sum(1)[:,None]; c=(p[:,:,:3]-mu[:,None]); ax=np.linalg.eigh(np.einsum('nij,nik,ni->njk',c,c,wt))[1][:,:,2]
    t=np.einsum('nij,nj->ni',c,ax); vis=al>2; tn=np.where(vis,t,np.inf).min(1); tx=np.where(vis,t,-np.inf).max(1); z=~vis.any(1); tn[z]=0; tx[z]=0
    q=lambda e:((e[:,0]*31/255).round().astype(int)<<11)|((e[:,1]*63/255).round().astype(int)<<5)|(e[:,2]*31/255).round().astype(int)
    c0,c1=q((mu+ax*tx[:,None]).clip(0,255)),q((mu+ax*tn[:,None]).clip(0,255)); sw=c0<c1; c0,c1=np.where(sw,c1,c0),np.where(sw,c0,c1)
    e=lambda c:np.stack([(c>>11)*255/31,((c>>5)&63)*255/63,(c&31)*255/31],1); L=np.stack([e(c0),e(c1),(2*e(c0)+e(c1))/3,(e(c0)+2*e(c1))/3],1)
    ci=((p[:,:,None,:3]-L[:,None])**2).sum(3).argmin(2); w=sum(ci[:,i].astype(np.int64)<<(2*i) for i in range(16))
    out[:,8]=c0&255; out[:,9]=c0>>8; out[:,10]=c1&255; out[:,11]=c1>>8
    for i in range(4): out[:,12+i]=(w>>(8*i))&255
    return out.reshape(H,W,16)
def swap(bl): return bl.reshape(-1).view('<u2').astype('>u2').tobytes()
