"""The night behind the camp, as a poster-colour painting: opaque, few values, brush edges."""
from style import *
import sys
from places import WORK
def paintback(W=3840):
    d=load(str(WORK/'horizon.exr')); Z=np.minimum(d['Depth'],400); 
    if W!=3840: Z=Z[::3840//W,::3840//W]
    h,w=Z.shape; S=h/1080; y,x=np.mgrid[0:h,0:w].astype('f4'); X,Y=x/S,y/S
    br=brush(h,w,S,3,-3); br2=brush(h,w,S,13,4)
    # sky: night blue, down to a rust haze; laid in broad flat strokes
    v=Y/560+  .020*br+.012*br2; st=[(0,'#070b18'),(.16,'#0b1428'),(.34,'#12223f'),(.52,'#1d3353'),(.68,'#34465c'),(.82,'#5d5553'),(.95,'#8a5b40'),(1.15,'#a8643a')]
    q=np.floor(v*13+.5)/13*.6+v*.4; c=np.dstack([np.interp(q,[a for a,_ in st],[hexc(k)[i] for _,k in st]) for i in range(3)]).astype('f4')
    r=np.random.default_rng(4)
    for _ in range(150):
        sx,sy=r.uniform(0,1920),r.uniform(0,330)**1.0; k=r.choice([.6,.9,1.5],p=[.6,.3,.1]); m=np.exp(-(((X[int(sy*S)-0:int(sy*S)+8,int(sx*S):int(sx*S)+8]-sx-1)**2+(Y[int(sy*S):int(sy*S)+8,int(sx*S):int(sx*S)+8]-sy-1)**2)/(k*k)))[...,None]; a=c[int(sy*S):int(sy*S)+8,int(sx*S):int(sx*S)+8]; a+=m[:a.shape[0],:a.shape[1]]*np.array([.8,.85,.8])*min(1,k)
    # clouds: big heaped shapes, a dark belly, a lit shoulder toward the moon
    MX,MY=563,222
    def heap(ox): 
        b=1-np.abs(fbm(h,w,230*S,21,5,1.7,.62)); s=.75*fbm(h,w,520*S,22,2,2.2,.55); return np.roll(b*.62+s,ox,(0,1))
    f=heap((0,0))+.10*br; prof=np.exp(-((Y-345)/95)**2)*.95+np.exp(-((Y-120)/60)**2)*.45-.45; F=f+prof
    dm=np.hypot(X-MX,Y-MY); ux,uy=(MX-X)/np.maximum(dm,1),(MY-Y)/np.maximum(dm,1)
    gy,gx=np.gradient(G(F,5*S)); lit=(-(gx*ux+gy*uy)*S*60)+.13*br2-.25*fbm(h,w,60*S,23,2)
    near=np.exp(-dm/430); warm=np.clip((Y-250)/230,0,1)
    body=np.array(hexc('#16233d'))*(1-warm[...,None])+np.array(hexc('#3b3440'))*warm[...,None]; mid=np.array(hexc('#2c4160'))*(1-warm[...,None])+np.array(hexc('#6e4d45'))*warm[...,None]; hi=np.array(hexc('#c9b48c'))*near[...,None]+(np.array(hexc('#5b7390'))*(1-warm[...,None])+np.array(hexc('#b5714a'))*warm[...,None])*(1-near[...,None])
    m=sm(F,.52,.56)[...,None]; c=c*(1-m)+body*m; m2=(sm(F,.60,.64)*sm(lit,.12,.18))[...,None]; c=c*(1-m2)+mid*m2; m3=(sm(F,.54,.58)*(1-sm(F,1.15,1.2))*sm(lit,.62,.70))[...,None]*(.35+.65*near[...,None]); c=c*(1-m3)+hi*m3
    # moon
    R=103; rr=np.hypot(X-MX,Y-MY)/R; mo=np.ones((h,w,3),'f4')*hexc('#f4e6bf'); n1=fbm(h,w,74*S,31,5); n2=fbm(h,w,22*S,32,3)
    mo=mixm(mo,hexc('#dcc391'),sm(n1+.10*br2,.15,.22)); mo=mixm(mo,hexc('#b79a72'),sm(n1+.2*n2+.10*br,.80,.88)); mo=mixm(mo,hexc('#fffbe6'),sm(n2-.6*n1,1.35,1.42)*.9)
    for cx,cy,k in((-42,58,15),(34,34,9),(-68,-14,7),(12,-74,8),(-20,18,6),(50,-22,6),(-8,80,6)):
        e=np.hypot(X-MX-cx,(Y-MY-cy)*1.05)/k*(1+.06*n2); mo=mixm(mo,hexc('#fff8dd'),(1-sm(e,1.25,1.32))*.9); mo=mixm(mo,hexc('#a88b66'),1-sm(e,.94,1.0)); e2=np.hypot(X-MX-cx-k*.34,(Y-MY-cy-k*.30)*1.05)/k; mo=mixm(mo,hexc('#e6d09c'),(1-sm(e,.94,1.0))*(1-sm(e2,.86,.92)))
    sh=((X-MX)*.80+(Y-MY)*.60)/R+.05*fbm(h,w,30*S,33,3)+.10*rr**2; hs,hid=hatch(X,Y,-52,5.2,.12*fbm(h,w,90*S,34,2))
    mo=mixm(mo,hexc('#8d7a6a'),sm(sh,.52,.535)); mo=mixm(mo,hexc('#1a2036'),np.maximum(sm(sh,.86,.875),(hs<np.clip((sh-.60)/.26,0,1)).astype('f4')*(sh>.60)))
    gl=np.exp(-np.maximum(rr-1,0)*1.6)[...,None]*(rr>1)[...,None]; c=c+gl*np.array([.20,.19,.15]); a=(1-sm(rr,.992,1.004))[...,None]*(~(m3[...,0]>2))[...,None]; c=c*(1-a)+mo*a
    # a bar of cloud across the moon's foot
    b=sm(fbm(h,w,150*S,41,4,2.6,.5)+.12*br-np.abs(Y-312)/26-np.abs(X-600)/420+1.0,.35,.40)[...,None]; bl=sm(np.roll(fbm(h,w,150*S,41,4,2.6,.5),int(7*S),0)+.12*br-np.abs(Y-320)/26-np.abs(X-600)/420+1.0,.35,.40)[...,None]; c=c*(1-b)+(np.array(hexc('#cdb88f'))*(1-bl)+np.array(hexc('#34415a'))*bl)*b
    # mountains: planes cut with a knife; moon side lit, the rest ink
    for lo,hi_,seed,tone,cw,ch in((58,100,51,('#0d1424','#1c2c47','#38506e','#7f8f98'),95,30),(40,58,61,('#05080f','#0d1626','#1f3148','#4d6070'),120,36)):
        mk=(Z>lo)&(Z<=hi_); 
        if not mk.any(): continue
        top=np.where(mk.any(0),mk.argmax(0),h).astype('f4'); sl=np.gradient(G(top,26*S)); up=(Y-top[None]/S)
        side=np.where(sl[None]<0,1.,-1.); V=np.zeros((h,w),'f4'); 
        for sg,an in((1,-58),(-1,58)):
            a1,_=chips(X,up,cw,ch,an,seed+(sg>0)); a2,_=chips(X,up,cw*.42,ch*.5,an-8*sg,seed+5); V=np.where(side==sg,a1*.75+a2*.45,V)
        val=V+.75*G((side).astype('f4'),10*S)-.35-up/300+.025*br
        p=np.ones((h,w,3),'f4')*hexc(tone[0])
        for t,cc in((-.30,tone[1]),(.28,tone[2]),(.88,tone[3])): p=mixm(p,hexc(cc),sm(val,t,t+.05))
        hz=np.clip(up/330-.18,0,1); hz=np.floor(hz*6+.2*br)/6; p=mixm(p,hexc("#43394a" if lo>50 else '#241f30'),np.clip(hz,0,1)*.8)
        rim=(up<2.6)&(up>=0)&(sl[None]<-.05); p=mixm(p,hexc('#b9b295'),rim*.8*(1. if lo>50 else .5)); c=np.where(mk[...,None],p,c)
    c=c*(1+.014*br[...,None]*np.where(Z>300,np.clip((rr-1)*20,0,1),.35)[...,None]); return np.clip(c,0,1)
if __name__=='__main__':
    c=paintback(); Image.fromarray((c*255).astype('u1')).save(WORK/'backdrop.png',compress_level=1)
