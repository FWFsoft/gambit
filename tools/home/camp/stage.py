"""The camp's foreground, drawn: every object is a set of flat shapes with a
plane tone and an ink contour. The firelight and the string lights are worked
out over the whole picture and cut into hard cel tones, so they agree."""
import numpy as np, skia, math, sys
from PIL import Image
from scipy import ndimage as nd
W,H,S=1920,1080,2
G=nd.gaussian_filter
R=np.random.default_rng(3)
def surf():
    s=skia.Surface(np.zeros((H*S,W*S,4),'u1')); return s
class Pad:
    def __init__(p):
        p.arr={k:np.zeros((H*S,W*S,4),'u1') for k in 'AFKX'}   # colour, plane tone, ink, unlit colour
        p.s={k:skia.Surface(v) for k,v in p.arr.items()}; p.c={k:s.getCanvas() for k,s in p.s.items()}
        for c in p.c.values(): c.scale(S,S)
P=Pad()
rgb=lambda h:tuple(int(h[i:i+2],16) for i in(1,3,5))
def col(c,a=255):
    if isinstance(c,str): c=rgb(c)
    return skia.Color(int(c[0]),int(c[1]),int(c[2]),int(a))
def smooth(p,closed=True,n=10):
    p=np.asarray(p,float); N=len(p); o=[]
    rng=range(N if closed else N-1)
    g=(lambda i:p[i%N]) if closed else (lambda i:p[min(max(i,0),N-1)])
    for i in rng:
        a,b,c,d=g(i-1),g(i),g(i+1),g(i+2)
        for t in np.linspace(0,1,n,endpoint=False):
            o.append(.5*((2*b)+(-a+c)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t**3))
    if not closed: o.append(p[-1])
    return np.array(o)
def path(p,closed=True):
    if isinstance(p,skia.Path): return p
    q=skia.Path(); q.moveTo(*map(float,p[0]))
    for a in p[1:]: q.lineTo(float(a[0]),float(a[1]))
    if closed: q.close()
    return q
def resample(p,closed,step=2.2):
    p=np.asarray(p,float)
    if closed: p=np.vstack([p,p[:1]])
    d=np.r_[0,np.cumsum(np.hypot(*np.diff(p,axis=0).T))]
    if d[-1]<1e-3: return p,d
    s=np.linspace(0,d[-1],max(13,int(d[-1]/step)))
    return np.c_[np.interp(s,d,p[:,0]),np.interp(s,d,p[:,1])],s
CLIP=[]
def clipped(c):
    for q in CLIP: c.clipPath(q,skia.ClipOp.kIntersect,True)
def ink(p,w=2.6,closed=False,taper=True,a=255,wob=.35):
    """A pen line: thicker on the side away from the light, thin at the ends."""
    q,s=resample(p,closed); n=len(q)
    if n<3: return
    t=np.gradient(q,axis=0); t/=np.maximum(np.hypot(*t.T),1e-6)[:,None]
    if closed:
        ar=np.sum(q[:-1,0]*q[1:,1]-q[1:,0]*q[:-1,1]); nx,ny=(t[:,1],-t[:,0]) if ar>0 else (-t[:,1],t[:,0])
        wd=w*(.78+.42*np.clip(ny*.9+nx*.15,-.6,1))
    else:
        wd=np.full(n,w)
        if taper: u=np.linspace(0,1,n); wd=w*np.clip(np.minimum(u,1-u)*7,0,1)**.6*(.72+.38*np.sin(np.pi*u))
    ph=R.random()*9; wd=np.maximum(wd*(1+.13*np.sin(s/31+ph)+.08*np.sin(s/13+ph*2)),.35)
    q=q+np.c_[np.sin(s/47+ph),np.cos(s/39+ph*1.7)]*wob
    if closed: q[-1]=q[0]; wd[-1]=wd[0]
    pt=skia.Paint(AntiAlias=True,Color=skia.Color(255,255,255,a)); g=skia.Path(); g.setFillType(skia.PathFillType.kWinding)
    m=np.c_[-t[:,1],t[:,0]]*wd[:,None]/2; A,B=q+m,q-m
    for i in range(0,n-1,12):       # short strips that share their ends, merged into one fill
        j=min(i+13,n); strip=np.vstack([A[i:j],B[i:j][::-1]]); nx=np.roll(strip,-1,0); ar=np.sum(strip[:,0]*nx[:,1]-nx[:,0]*strip[:,1])
        g.addPoly([skia.Point(float(x),float(y)) for x,y in (strip if ar>0 else strip[::-1])],True)
    turn=np.r_[0,np.abs(np.sum(t[1:]*t[:-1],1)-1)]; joints=set(np.where(turn>.02)[0])|{0,n-1}|set(range(12,n-1,12))
    o=skia.Path(); o.setFillType(skia.PathFillType.kWinding)
    for i in joints: o.addCircle(float(q[i,0]),float(q[i,1]),float(wd[i]/2))
    c=P.c['K']; c.save(); clipped(c); c.drawPath(g,pt); c.drawPath(o,pt); c.restore()
def hatch(x,y,dx,dy,n,l,ang=60,w=2.0,grow=.5):
    """pen feathering: n strokes from (x,y) stepping (dx,dy), each l long"""
    a=math.radians(ang)
    for i in range(n):
        k=l*(1-grow*i/max(1,n-1))*R.uniform(.8,1.1); X,Y=x+dx*i,y+dy*i
        ink([(X,Y),(X+math.cos(a)*k*.5+.6,Y+math.sin(a)*k*.5),(X+math.cos(a)*k,Y+math.sin(a)*k)],w,taper=True)
def shape(p,c,f=.5,w=2.6,closed=True,x=None):
    """c colour, f plane tone 0..1 (.5 plain), w ink, x = unlit colour alpha"""
    q=path(p)
    for k,v in(("A",col(c)),('F',col((f*255,)*3))):
        cv=P.c[k]; cv.save(); clipped(cv); cv.drawPath(q,skia.Paint(AntiAlias=True,Color=v)); cv.restore()
    for k in 'KX':
        cv=P.c[k]; cv.save(); clipped(cv); cv.drawPath(q,skia.Paint(AntiAlias=True,BlendMode=skia.BlendMode.kDstOut,Color=skia.ColorBLACK)); cv.restore()
    if x is not None: glowpaint(p,c,x)
    if w: ink(p,w,True)
def tone(p,f,mode='set'):
    """change the plane tone inside a shape, keep colour and lines"""
    cv=P.c['F']; cv.save(); clipped(cv)
    cv.drawPath(path(p),skia.Paint(AntiAlias=True,Color=col((f*255,)*3),BlendMode=skia.BlendMode.kMultiply if mode=='mul' else skia.BlendMode.kSrcOver)); cv.restore()
def flat(p,c,f=None):
    cv=P.c['A']; cv.save(); clipped(cv); cv.drawPath(path(p),skia.Paint(AntiAlias=True,Color=col(c))); cv.restore()
    if f is not None: tone(p,f)
def glowpaint(p,c,a=255):
    cv=P.c['X']; cv.save(); clipped(cv); cv.drawPath(path(p),skia.Paint(AntiAlias=True,Color=col(c,a))); cv.restore()
def rim(p,c='#8f8fd6',w=1.8,a=235):
    q,s=resample(p,False); n=len(q); u=np.linspace(0,1,n); wd=w*np.clip(np.minimum(u,1-u)*6,0.15,1)
    cv=P.c['X']; cv.save(); clipped(cv); pt=skia.Paint(AntiAlias=True,Style=skia.Paint.kStroke_Style,StrokeCap=skia.Paint.kRound_Cap,Color=col(c,a))
    for i in range(n-1): pt.setStrokeWidth(float(wd[i])); cv.drawLine(*map(float,(*q[i],*q[i+1])),pt)
    cv.restore()
class within:
    def __init__(s,p): s.p=path(p)
    def __enter__(s): CLIP.append(s.p)
    def __exit__(s,*a): CLIP.pop()
def ell(cx,cy,rx,ry,n=48,a0=0,a1=2*math.pi):
    t=np.linspace(a0,a1,n,endpoint=abs(a1-a0)<6.28); return np.c_[cx+rx*np.cos(t),cy+ry*np.sin(t)]
def rr(x,y,w,h,r=6,n=5):
    r=min(r,w/2,h/2); o=[]
    for cx,cy,a in((x+w-r,y+r,-90),(x+w-r,y+h-r,0),(x+r,y+h-r,90),(x+r,y+r,180)):
        for t in np.linspace(a,a+90,n): o.append((cx+r*math.cos(math.radians(t)),cy+r*math.sin(math.radians(t))))
    return np.array(o)
def homog(src,dst):
    A=[];b=[]
    for (u,v),(x,y) in zip(src,dst): A+= [[u,v,1,0,0,0,-u*x,-v*x],[0,0,0,u,v,1,-u*y,-v*y]]; b+=[x,y]
    h=np.append(np.linalg.solve(np.array(A,float),np.array(b,float)),1).reshape(3,3)
    def f(p):
        p=np.atleast_2d(np.asarray(p,float)); q=np.c_[p,np.ones(len(p))]@h.T; return q[:,:2]/q[:,2:]
    return f
def dense(p,n=24):  # points along straight edges so a smooth edge stays put
    return p
def dab(cx,cy,l,h,rng):  # one stroke of a flat brush, lying on the ground
    t=np.linspace(0,1,9); e=np.sin(np.pi*t)**.55
    top=np.c_[cx-l/2+l*t,cy-h/2*e+rng.normal(0,h*.07,9)]; bot=np.c_[cx-l/2+l*t,cy+h/2*e*rng.uniform(.5,1)+rng.normal(0,h*.07,9)]
    return smooth(np.vstack([top,bot[::-1]]),True,5)
