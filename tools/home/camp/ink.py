"""The hand-drawn shader: contour lines from depth, normals and object ids,
paint in flat tones, shadows as solid ink with hatched edges."""
import numpy as np, OpenEXR
from scipy import ndimage as nd
from PIL import Image
G=nd.gaussian_filter
def load(p):
    d={}
    for q in OpenEXR.File(p).parts:
        n=q.header.get('name').split('.')[-1]; v=[c.pixels.astype('f4') for c in q.channels.values()]
        d[n]=v[0] if len(v)==1 else np.dstack(v)
    return d
def noise(h,w,s,seed):
    r=np.random.default_rng(seed).random((int(h/s)+3,int(w/s)+3)).astype('f4')
    n=nd.zoom(r,(s,s),order=3)[:h,:w]; return (n-n.mean())/n.std()
def warp(a,amp,scale,seed):
    h,w=a.shape[:2]; y,x=np.mgrid[0:h,0:w].astype('f4')
    c=[y+noise(h,w,scale,seed)*amp,x+noise(h,w,scale,seed+1)*amp]
    if a.ndim==2: return nd.map_coordinates(a,c,order=1,mode='nearest')
    return np.dstack([nd.map_coordinates(a[...,i],c,order=1,mode='nearest') for i in range(a.shape[2])])
def film(x):  # the renderer's exposure and a soft shoulder
    x=np.maximum(x,0)*1.75; x=x/(1+x*.42); return np.clip(x,0,1)**(1/2.2)
def kuw(a,r):
    k=r+1; l=a.mean(2); m=nd.uniform_filter(a,(k,k,1)); v=nd.uniform_filter(l*l,k)-nd.uniform_filter(l,k)**2
    s=max(1,r//2); W=0;O=0
    for dy in(-s,0,s):
        for dx in(-s,0,s):
            if dx or dy:
                w=1/(1e-4+np.roll(np.maximum(v,0),(dy,dx),(0,1)))**3; O=O+np.roll(m,(dy,dx),(0,1))*w[...,None]; W=W+w
    return O/W[...,None]
sm=lambda x,a,b:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
