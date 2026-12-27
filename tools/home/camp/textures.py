"""Clean painted surfaces for the 3D camp: flat colour and pen lines, no noise."""
from places import WORK
import stage as st, numpy as np, math
from stage import *
CREAM,TAN,RUST='#ead9ba','#cdb28c','#a5602f'; RED,ORG,YEL='#c93a26','#ee7a2a','#f3bd4a'
def start(w,h,s=2): st.W,st.H,st.S=w,h,s; st.P.__init__()
def save(n,k=(38,22,40)):
    a=st.P.arr['A'].astype('f4'); l=st.P.arr['K'][...,3:].astype('f4')/255
    Image.fromarray((a[...,:3]*(1-l)+np.array(k)*l).astype('u1')).save(WORK/f'{n}.png',compress_level=1)
full=lambda w,h:[(-5,-5),(w+5,-5),(w+5,h+5),(-5,h+5)]
def side():
    start(2150,600); X=lambda x:x*250; Y=lambda z:(2.8-z)*250; p=lambda *a:[(X(x),Y(z)) for x,z in a]
    flat(full(2150,600),CREAM); r=np.random.default_rng(2)
    flat(p((-1,.86),(9,.86),(9,0),(-1,0)),TAN)
    for z,h,c in((1.60,.11,RED),(1.475,.075,ORG),(1.385,.045,YEL),(1.32,.028,RED)):
        flat(p((-1,z),(5.7,z),(6.15,z+.24),(9,z+.24),(9,z+.24-h),(6.17,z+.24-h),(5.72,z-h),(-1,z-h)),c)
        for q in(z,z-h): ink(p((-1,q),(5.7,q),(6.15,q+.24),(9,q+.24)),1.3,taper=False)
    flat(p((-1,2.60),(9,2.60),(9,2.53),(-1,2.53)),RED)
    ink(p((-1,2.48),(9,2.48)),2.6); ink(p((-1,.86),(9,.86)),3)
    for x in(1.32,2.72,4.42,5.35,6.95,7.85): ink(p((x,2.48),(x,.45)),2.6)
    for x in np.arange(1.5,8.4,.36): 
        for z in(2.435,.82): shape(ell(X(x),Y(z),2.4,2.4,12),'#a99f98',.5,1.1)
    for x,z,l in((2.0,1.68,.18),(3.35,1.68,.24),(6.45,1.70,.2),(7.5,1.68,.16),(1.9,.86,.13),(4.0,.86,.16),(7.2,.86,.12)):
        flat(smooth(p((x-.03,z),(x+.03,z),(x+.012,z-l*.45),(x+.004,z-l),(x-.012,z-l*.5)),True,6),RUST)
    for x,z in((1.72,1.12),(2.95,1.05),(4.25,2.05),(7.15,1.15),(8.1,2.2)):
        flat(p((x,z),(x+.05,z+.02),(x+.075,z-.015),(x+.04,z-.05),(x+.005,z-.035)),'#8d6a52')
    for a in(((4.52,2.18),(4.40,2.25),(4.52,2.27)),((4.50,1.80),(4.36,1.86),(4.51,1.90)),((5.30,1.52),(5.44,1.44),(5.30,1.42))): flat(smooth(p(*a),True,6),'#6b5a5c')
    # a life lived in it: tallies by the door, tape over a crack, hazard sill, a painted star
    for k in range(13):
        x=3.02+(k%5)*.045+(k//5)*.30; ink(p((x,1.27),(x+.008,1.13)),4.2,taper=False)
        if k%5==4: ink(p((x-.20,1.15),(x+.02,1.25)),4.2,taper=False)
    for a in(((1.62,2.30),(1.95,1.98)),((1.95,2.30),(1.62,1.98))): pass
    for k in range(7): flat(p((5.46+k*.11,.555),(5.51+k*.11,.555),(5.56+k*.11,.47),(5.51+k*.11,.47)),YEL if k%2==0 else '#2a2530')
    cx,cz=7.62,1.22; st_=[(cx+(.17 if i%2==0 else .07)*math.sin(i*math.pi/5),cz+(.17 if i%2==0 else .07)*math.cos(i*math.pi/5)) for i in range(10)]; flat(p(*st_),RED)
    for x,z,a in((3.98,2.33,.5),(6.05,1.05,-.4)):
        for s_ in(1,-1): d=.11; flat(p((x-d,z-s_*d*a-.02),(x+d,z+s_*d*a-.02),(x+d,z+s_*d*a+.02),(x-d,z-s_*d*a+.02)),'#8f8a86')
    save('side')
def glass(n,w,h,lit):
    start(w,h); flat(full(w,h),'#20254c')
    if lit:
        flat(full(w,h),'#f0962f'); flat([(-5,h*.56),(w+5,h*.48),(w+5,h+5),(-5,h+5)],'#cf6a20')
        c=min(w*.24,60); flat([(-5,-5),(c,-5),(c*.6,h*.6),(c*.8,h+5),(-5,h+5)],'#a8432a'); flat([(w+5,-5),(w-c,-5),(w-c*.6,h*.6),(w-c*.8,h+5),(w+5,h+5)],'#a8432a')
        for k in(.3,.6): ink([(c*k,0),(c*k*.6,h*.6),(c*k*.8,h)],1.5); ink([(w-c*k,0),(w-c*k*.6,h*.6),(w-c*k*.8,h)],1.5)
        ink([(c,0),(c*.6,h*.6),(c*.8,h)],2.2); ink([(w-c,0),(w-c*.6,h*.6),(w-c*.8,h)],2.2)
    else:
        flat([(-5,h*.62),(w+5,h*.42),(w+5,h+5),(-5,h+5)],'#2e3164')
        for a,b in((.16,.16),(.44,.05)): flat([(w*a+h*.5,-2),(w*(a+b)+h*.5,-2),(w*(a+b)-h*.1,h+2),(w*a-h*.1,h+2)],'#5a62a6')
    save(n)
def bark():
    start(1000,800); flat(full(1000,800),'#8a5636'); r=np.random.default_rng(4)
    for i in range(26):
        x,y=r.uniform(0,1000),r.uniform(10,790); flat(dab(x,y,r.uniform(160,380),r.uniform(12,26),r),['#9a6440','#7a4a2e'][i%2])
    for i in range(130):
        x,y=r.uniform(-50,960),r.uniform(6,794); l=r.uniform(50,230); ink(smooth([(x,y),(x+l*.35,y+r.normal(0,4)),(x+l*.7,y+r.normal(0,4)),(x+l,y+r.normal(0,3))],False,6),r.uniform(2,4.2))
    for x,y in((300,150),(690,330),(200,560),(620,690),(860,90)):
        flat(ell(x,y,34,24),'#6d402a')
        for k in(1,.6,.28): ink(ell(x,y,34*k,24*k,30),2.6,True)
    save('bark')
def cut():
    start(400,400); flat(full(400,400),'#dcae74'); r=np.random.default_rng(4); flat(ell(200,200,300,300),'#7a4a2e'); flat(ell(200,200,172,172,60),'#dcae74'); flat(ell(200,200,60,60,40),'#c8925a')
    for k in(172,142,112,84,56,30,10): ink(smooth(ell(203,202,k,k,14)+r.normal(0,k*.02,(14,2)),True,8),4,True)
    for a in(.4,2.3,4.3): ink([(200+math.cos(a)*20,200+math.sin(a)*20),(200+math.cos(a+.1)*90,200+math.sin(a+.1)*90),(200+math.cos(a)*150,200+math.sin(a)*150)],5)
    save('cut')
def dirt():
    n=1800; start(n,n); r=np.random.default_rng(8); flat(full(n,n),'#80675d')      # 18 m square, seen from the front
    for i in range(330):
        x,y=r.uniform(0,n),r.uniform(0,n); c=['#8f7466','#735b54','#89706a','#7a6058'][r.integers(4)]
        flat(dab(x,y,r.uniform(50,190),r.uniform(9,26),r),c)
    for i in range(170):
        x,y=r.uniform(0,n),r.uniform(0,n); s=r.uniform(1.5,4.5); shape(smooth(ell(x,y,s*1.3,s*1.8,7),True,3),'#6a5650',.5,1)
    for i in range(26):
        x,y=r.uniform(0,n),r.uniform(0,n); p=[(x,y)]; s=r.choice([-1,1])
        for k in range(6): p.append((p[-1][0]+s*r.uniform(8,26),p[-1][1]+r.uniform(-22,22)))
        ink(p,2.4); ink([p[2],(p[2][0]+s*20,p[2][1]+24),(p[2][0]+s*34,p[2][1]+30)],1.6)
    save('dirt')
side(); bark(); cut(); dirt()
for n,w,h,l in(('gA',280,150,1),('gB',130,150,0),('gC',95,115,0),('gD',330,150,1),('gE',95,140,1),('gF',170,150,0),('gW',470,180,0),('gS',170,150,0)): glass(n,w,h,l)
