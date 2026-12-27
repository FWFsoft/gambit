"""Paints the 3D camp the way the splash arts are inked: about a third solid
black, light cut into angular chips, pen hatching where light meets black,
warm ochre lights, steel-blue moonlight, worn paint, print grain, backlit glow.
bake.py calls paint() once for each picture the game needs."""
import math; from style import *
def smoothlight(E,ID,N,near,S):
    L=np.where(near,E@np.array([.45,.40,.15],'f4'),0)
    for rad in(6,3,5,2,4,1):
        for q in((rad,0),(0,rad),(rad,rad),(rad,-rad)):
            num=E.copy(); den=np.ones_like(L); l0=np.log(np.maximum(L,1e-3))
            for sg in(1,-1):
                sh=(int(q[0]*S)*sg,int(q[1]*S)*sg); rr=lambda a:np.roll(a,sh,(0,1)); k=(rr(ID)==ID)*((rr(N)*N).sum(2)>.94)*(np.abs(rr(l0)-l0)<.42); num+=rr(E)*k[...,None]; den+=k
            E=num/den[...,None]; L=np.where(near,E@np.array([.45,.40,.15],'f4'),0)
    return E,L
RW=[hexc(k) for k in('#060409','#3a2a2c','#80604a','#c99a5c','#ffce78','#fff0c0')]     # what cream turns to in firelight, read off the splash arts
RC=[hexc(k) for k in('#05060d','#161c2e','#2c384f','#4c5d78','#8296a6','#c4d2cc')]     # and in moonlight
CR=hexc('#ead9ba'); 
FLAME=(190,430,30)     # how far the flame's picture reaches from the fire: sideways, up, down
def flame(S,phase):
    """One drawing of the fire, straight colour and alpha. phase 0..1 goes round the loop."""
    y,x=np.mgrid[0:int((FLAME[1]+FLAME[2])*S),0:int(2*FLAME[0]*S)].astype('f4'); v=(FLAME[1]-y/S)/250; u=(x/S-FLAME[0])/78; hh,ww=u.shape
    rise=int(520*S)      # the noise climbs this far in one loop; two copies cross-fade so the end meets the start
    def noise(s_,seed,o,ax,ay,k=1.):
        n=fbm(hh+2*rise,ww,s_,seed,o,ax,ay); f=lambda p:n[int(p*rise*k):int(p*rise*k)+hh]; w=phase
        return (f(1+phase)*(1-w)+f(phase)*w)/math.sqrt((1-w)**2+w**2)
    n1=noise(62*S,71,3,.75,1.7,.7); n2=noise(24*S,72,3,.7,1.9); vv=np.clip(v,0,1.5); sway=.10*math.sin(2*math.pi*phase); uu=u+(.30*n1+.12*n2+sway)*vv**.8
    f=np.full(u.shape,-9.,'f4')
    for i,(c,wd,ht,ln) in enumerate(((0,.80,1.10,.10),(-.46,.44,.72,-.30),(.46,.46,.80,.26),(-.16,.42,.98,-.12),(.22,.40,.94,.22),(-.80,.24,.40,-.22),(.80,.24,.46,.2))):
        ht=ht*(1+.13*math.sin(2*math.pi*(phase*(1+i%2)+i*.37))); q=np.clip(v/ht,0,1); wv=wd*np.sqrt(np.clip(v*7+.25,0,1))*(1-q)**.8*(1+.2*np.sin(q*7)); f=np.maximum(f,np.where((v>-.05)&(v<ht),1-np.abs(uu-c-ln*q**1.4)/np.maximum(wv,1e-3),-9)*np.clip(1.15-.55*q,0,1))
    f=f+.10*n2*np.clip(vv*3,0,1); f[v<-.03]=-9
    # torn-off licks
    L2=noise(34*S,75,2,.55,1.5); tr=np.clip(1-np.abs(uu)/(.75*(1.55-v).clip(.05)),0,1)*sm(v,.72,.9)*(1-sm(v,1.25,1.5)); f=np.maximum(f,np.where(tr>0,(L2-1.75+tr*.55)*.9,-9))
    c=np.zeros((hh,ww,3),'f4')+hexc('#5e0f08')
    for t,k in((.07,'#c02a0a'),(.22,'#f0601a'),(.42,'#ffa62e'),(.60,'#ffdc78'),(.80,'#fffbe2')): c=mixm(c,hexc(k),sm(f,t,t+.02))
    return c,sm(f,0,.02)
def paint(d,J,b,gain,firemask):
    """d the render, J its marks, b the backdrop, gain the fire's strength (1 as
    rendered), firemask where the flame is on average (for its glow). Returns the
    whole picture, the backdrop as it is under it, and how much the camp covers."""
    h,w=d['Depth'].shape; S=h/1080
    Z=np.minimum(d['Depth'],400); N=d['Normal']; A=np.clip(d['Diffuse Color'],0,1); ID=np.rint(d['Object Index']); C=np.maximum(d['Combined'][...,:3]+(gain-1)*d['Combined_fire'][...,:3],0)
    near=Z<40; un=np.isin(ID,J['unlit']); gr=ID==J['ground']; nol=np.isin(ID,J['noline']); y,x=np.mgrid[0:h,0:w].astype('f4'); X,Y=x/S,y/S
    E,L=smoothlight(C/np.maximum(A,.02),ID,N,near,S)
    warm=sm(G(E[...,0],3*S)/np.maximum(G(E.sum(2),3*S),1e-4),.36,.47)
    LL=np.log(np.maximum(L*(1+.9*(1-warm))*np.where(gr,1+.7*warm,1),1e-4))
    # angular chips: each knocks the light up or down a little, so every edge of a tone breaks into planes
    gy=np.clip((Y-560)/520,.15,1)
    c1,_=chips(X,Y,120,30,-62,81); c2,_=chips(X,Y,44,14,-55,82); g1,_=chips((X-960)/gy,-2600/gy,260,150,-20,83); g2,_=chips((X-960)/gy,-2600/gy,90,60,25,84)
    br=brush(h,w,S,5,-14)
    chip=np.where(gr,g1*.17+g2*.07,c1*.30+c2*.13); t=LL+chip+.006*br
    vg=np.hypot((X-1240)/1150,(Y-640)/640); t=t-.75*np.clip(vg-.62,0,1)**1.2*2
    lv=[math.log(v) for v in(.095,.24,.56,1.0,1.75)]
    warmT=np.zeros((h,w,3),'f4')+RW[0]/CR; coolT=np.zeros((h,w,3),'f4')+RC[0]/CR
    for i,v in enumerate(lv):
        k=sm(t,v-.012,v+.012); warmT=mixm(warmT,RW[i+1]/CR,k); coolT=mixm(coolT,RC[i+1]/CR,k)
    T=warmT*warm[...,None]+coolT*(1-warm[...,None])
    P=A**(1/2.2)
    # wear: chipped, crisp little marks near edges and seams, on painted metal only
    r_=np.roll; ie=((ID!=r_(ID,1,0))|(ID!=r_(ID,1,1)))&near; Pg=P.mean(2); seam=(np.abs(Pg-r_(Pg,1,0))+np.abs(Pg-r_(Pg,1,1)))>.22
    dist=nd.distance_transform_edt(~(ie|(seam&~gr)))/S; pale=sm(Pg,.62,.74)*(~gr)*(~un)
    n3=fbm(h,w,9*S,91,3,1.3,.8); n4=fbm(h,w,70*S,92,2); m=(sm(n3+.55*n4-dist/11,1.65,1.72)*pale); m=np.maximum(m,sm(n3+.5*n4,3.1,3.17)*pale); P=mixm(P,hexc('#9a4a22'),m*.92); P=mixm(P,hexc('#4a2c22'),sm(n3+.55*n4-dist/11,2.1,2.17)*pale)
    run=fbm(h,w,30*S,93,2,.22,3.0); P=mixm(P,P*np.array([.80,.70,.58],'f4'),sm(run+.4*n4,1.35,1.42)*pale*.75)      # rain streaks
    # the ground: dry earth, marked with the pen in perspective
    gu,gv=(X-960)/gy,2600/gy; tex_=fbm(1024,1024,26,85,4); smp=lambda k,a:nd.map_coordinates(tex_,[(gv*k*a)%1023,(gu*k)%1023],order=1)
    fd=sm(gy,.22,.55); g3,g4=G(smp(.35,.5),.8*S)*fd,G(smp(.8,.55),.6*S)*fd-(1-fd)*3; P=np.where(gr[...,None],P*np.array([1.08,.93,.74],'f4')*(1+.10*np.clip(np.round(g3*1.3),-2,2)[...,None]*.6),P)
    c=np.where(un[...,None],P*np.where((P[...,2]>P[...,0])[...,None],np.array([.62,.92,.88],'f4'),np.array([1.04,.90,.72],'f4')),P*T); g=c.mean(2,keepdims=True); c=g+(c-g)*1.16
    # hatching: strokes that thicken as the light falls, then close into black
    base=np.array([58.,-38.,74.,20.])[(ID.astype(int)*7)%4]; base=np.where(gr,-7,base); lo,hi=lv[0]-.05,lv[1]+.42
    dens=np.clip((hi-(LL+chip*.5+.02*br))/(hi-lo),0,1); wob=.10*fbm(h,w,60*S,95,2); H=np.zeros((h,w),'f4')
    for a in np.unique(base):
        hs,hid=hatch(X,Y*(2.2 if a==-7 else 1),a,6.4 if a!=-7 else 9,wob); rn=np.random.default_rng(97).random(4096)[hid.astype(int)%4096]; H=np.where(base==a,sm(dens*1.05-.42*rn-hs*.62,.0,.07),H)
    H=H*(~un)*near*np.where(gr,.55,1)
    ink_=hexc('#050308'); H=np.maximum(H,gr*np.maximum(sm(g4+.45*g3,2.0,2.1),sm(.40-Pg,.0,.03))*.88); c=mixm(c,ink_,H); c=mixm(c,c*1.35+.02,gr*sm(np.roll(g4+.45*g3,int(-3*S),0),2.0,2.1)*(1-H))
    # pen line: a heavy contour that swells and thins, light broken lines inside
    lz=np.log(np.maximum(Z,.1)); lap=np.abs(r_(lz,1,0)+r_(lz,-1,0)-2*lz)+np.abs(r_(lz,1,1)+r_(lz,-1,1)-2*lz); grd=lambda a:np.hypot(r_(a,-1,0)-r_(a,1,0),r_(a,-1,1)-r_(a,1,1))
    zn=np.minimum(np.minimum(Z,r_(Z,1,0)),np.minimum(r_(Z,-1,0),np.minimum(r_(Z,1,1),r_(Z,-1,1)))); far=1-sm(zn,17,34); nn=nol&r_(nol,1,0)&r_(nol,1,1)
    dep=(lap>.05/S)*far*np.where(gr,0,1); jump=(np.maximum(np.abs(lz-r_(lz,1,0)),np.abs(lz-r_(lz,1,1)))>.045)*far; inner=np.maximum((ie&~nn)*far,dep); en=(sum(grd(N[...,i]) for i in range(3))>.75)*far*np.where(nol,0,1)
    sw=.5+.5*np.tanh(fbm(h,w,75*S,96,2)*.9); sw2=np.tanh(fbm(h,w,26*S,98,2))
    def pen(m,wd): dd=nd.distance_transform_edt(~(m>.5))/S; return sm(wd-dd,-.45,.45)
    ln=np.maximum(pen(jump,1.5+2.3*sw+.4*sw2),np.maximum(pen(inner,.75+1.25*sw+.35*sw2),pen(en,.35+.95*sw+.55*sw2))); bd=int(5*S); ln[:bd]=ln[-bd:]=0; ln[:,:bd]=ln[:,-bd:]=0; c=mixm(c,ink_,ln)
    # backdrop, print grain
    na=G(near.astype('f4'),.45*S); cover=1-(1-na)*(1-ln*(~near)); im=b*(1-na[...,None])+c*na[...,None]; im=np.where(near[...,None],im,mixm(b,ink_,ln))
    # a cold moon edge along the tops of things
    top=(jump>0)&near&(r_(Z,2,0)>Z*1.12); rim=pen(top,.9)*pen(top,3.)*near*np.where(gr,0,1); rim=r_(rim,int(2.6*S),0)*(X>6)*(X<1914)*(Y>6)*near*(1-warm*.75); im=mixm(im,hexc('#a9c4cf'),np.clip(rim*sm(sw,.3,.5),0,1)*.9)
    fx,fy,fz=J['fire']
    bul=np.zeros((h,w),'f4')
    for bx,by,bz in J['bulbs']:
        k=10.5/bz; q=int(16*S); yy,xx=int(by*S),int(bx*S); s=(slice(max(0,yy-q),yy+q),slice(max(0,xx-q),xx+q)); dd=np.hypot((X[s]-bx),(Y[s]-by)*.80)/k; im[s]=mixm(im[s],ink_,1-sm(dd,8.2,8.9)); im[s]=mixm(im[s],hexc('#ffb13c'),1-sm(dd,6.4,7.0)); im[s]=mixm(im[s],hexc('#fff6cf'),1-sm(np.hypot(X[s]-bx+1,(Y[s]-by-.5)*.8)/k,3.9,4.5)); bul[s]=np.maximum(bul[s],dd<6.5)
    # light shot through the cel: a hot core, a soft second pass, a red-orange fringe
    q4=lambda a:a[:h//4*4,:w//4*4].reshape(h//4,4,w//4,4).mean((1,3)); up=lambda a:np.pad(nd.zoom(a,4,order=1),((0,h-h//4*4),(0,w-w//4*4)),'edge')[...,None]; s4=S/4
    gb,gf=q4(bul),q4(firemask); scr=lambda a,b:1-(1-np.clip(a,0,1))*(1-np.clip(b,0,.85))
    im=scr(im,up(G(gb,7*s4)*1.5)*np.array([1.,.70,.34])); im=scr(im,up(G(gb,26*s4)*2.2)*np.array([.95,.34,.10])); im=scr(im,up(G(gf,16*s4)*.40*gain)*np.array([1.,.58,.22])); im=scr(im,up(G(gf,85*s4)*.62*gain)*np.array([.90,.27,.07]))
    r=np.random.default_rng(5); gs=1.25*S; gn=nd.zoom(r.standard_normal((int(h/gs)+2,int(w/gs)+2)).astype('f4'),gs,order=1)[:h,:w]; fib=brush(h,w,S,15,90)
    lum=im.mean(2,keepdims=True); grain=1+(.050*gn+.018*fib)[...,None]*np.clip(lum*5,0,1); im=im*grain; spk=sm(fbm(h,w,3.2*S,99,1),3.05,3.3)*near*.5; im=mixm(im,hexc('#ffe2a8'),spk*np.clip(lum[...,0]*3-.3,0,1))
    return np.clip(im,0,1),np.clip(b*grain,0,1),cover
