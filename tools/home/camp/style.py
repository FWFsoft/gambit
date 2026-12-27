"""Capcom/anime paint kit: angular chips, pen hatching, dry brush, print grain."""
from ink import *
import math
def fbm(h,w,s,seed,o=4,ax=1.,ay=1.):   # s in px, stretched by ax, ay
    r=np.random.default_rng(seed); a=np.zeros((h,w),'f4'); k=1.
    for i in range(o):
        gx,gy=max(3,int(w/(s*ax)*2**i)+3),max(3,int(h/(s*ay)*2**i)+3); n=r.random((gy,gx)).astype('f4')
        sx,sy=s*ax/2**i,s*ay/2**i; yy=np.arange(h)/sy; xx=np.arange(w)/sx; q=nd.map_coordinates(n,np.meshgrid(np.minimum(yy,gy-1.01),np.minimum(xx,gx-1.01),indexing='ij'),order=1 if min(sx,sy)<3 else 3,mode='nearest'); a+=k*q; k*=.5
    return (a-a.mean())/a.std()
def chips(x,y,cw,ch,ang,seed,jit=.9):
    """cells of a stretched, slanted, jittered lattice: (random per cell, distance to the cell's edge)"""
    a=math.radians(ang); u=(x*math.cos(a)+y*math.sin(a))/cw; v=(-x*math.sin(a)+y*math.cos(a))/ch; iu,iv=np.floor(u).astype('i4'),np.floor(v).astype('i4')
    T=np.random.default_rng(seed).random((256,256,3)).astype('f4'); d1=np.full(u.shape,9.,'f4'); d2=d1.copy(); val=np.zeros_like(d1)
    for dv in(-1,0,1):
        for du in(-1,0,1):
            t=T[(iv+dv)&255,(iu+du)&255]; d=np.hypot(iu+du+.5+(t[...,0]-.5)*jit-u,iv+dv+.5+(t[...,1]-.5)*jit-v); n=d<d1; d2=np.where(n,d1,np.minimum(d2,d)); val=np.where(n,t[...,2],val); d1=np.where(n,d,d1)
    return val*2-1,d2-d1
def hatch(x,y,ang,per,wob):
    a=np.radians(ang); s=(-x*np.sin(a)+y*np.cos(a))/per+wob; return np.abs((s%1)-.5)*2,np.floor(s)      # 0 in the middle of a stroke
def brush(h,w,S,seed,ang=0):  # bristle streaks
    n=np.random.default_rng(seed).random((int(h/S/1.3)+200,int(w/S/1.3)+200)).astype('f4'); n=G(n,(.7,16))+.6*G(np.random.default_rng(seed+1).random(n.shape).astype('f4'),(1.6,34))*2
    if ang: n=nd.rotate(n,ang,reshape=False,mode='wrap',order=1)
    n=nd.zoom(n[90:-90,90:-90],1.3*S,order=1)[:h,:w]; return (n-n.mean())/n.std()
hexc=lambda s:np.array([int(s[i:i+2],16)/255 for i in(1,3,5)],'f4')
def mixm(c,col,m): return c*(1-m[...,None])+np.asarray(col,'f4')*m[...,None]
