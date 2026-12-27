"""The camp in 3D: clean models with flat painted textures.

    scene.py <width> <samples> <name> [noseats]    writes WORK/<name>.exr, .json

noseats leaves out the cooler, logs and crate (a hero's art brings its own
seat). Light comes in three groups, so the fire can be turned up and down
afterwards: night (moon and fill), fire, bulbs (string lights and cab)."""
import sys
from places import WORK
import rig as rc,bpy,bmesh,math,json,random
import numpy as np
from mathutils import Vector,Matrix
from bpy_extras.object_utils import world_to_camera_view
size,samples,out=int(sys.argv[1]),int(sys.argv[2]),sys.argv[3]; seats='noseats' not in sys.argv
bpy.ops.wm.read_factory_settings(use_empty=True); vl=bpy.context.view_layer
for g in("night","fire","bulbs"): vl.lightgroups.add(name=g)
rc.sky(); cam=rc.camera(); cam.data.dof.use_dof=False
R=random.Random(5); lin=lambda h:tuple((int(h[i:i+2],16)/255)**2.2 for i in(1,3,5))
MATS={}
def mat(c,tex=None,emit=0):
    k=(c,tex)
    if k in MATS: return MATS[k]
    m=bpy.data.materials.new(tex or c); m.use_nodes=True; nt=m.node_tree; b=next(n for n in nt.nodes if n.type=='BSDF_PRINCIPLED')
    b.inputs['Roughness'].default_value=1; b.inputs['Specular IOR Level'].default_value=0
    if tex:
        t=nt.nodes.new('ShaderNodeTexImage'); t.image=bpy.data.images.load(str(WORK/f'{tex}.png')); t.extension='REPEAT' if tex in('bark','dirt') else 'EXTEND'; nt.links.new(t.outputs[0],b.inputs['Base Color'])
    else: b.inputs['Base Color'].default_value=(*lin(c),1)
    if emit: b.inputs['Emission Color'].default_value=(*lin(c),1); b.inputs['Emission Strength'].default_value=emit
    MATS[k]=m; return m
UNLIT=[]; NOLINE=[]; RING=[]
def mesh(name,vs,fs,m,M=None,uv=None,smooth=False,mats=None,bevel=0,unlit=False):
    me=bpy.data.meshes.new(name); me.from_pydata([tuple(v) for v in vs],[],fs); me.materials.append(m)
    for a in mats or []: me.materials.append(a[0])
    bm=bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(me); bm.free()
    for p in me.polygons:
        p.use_smooth=smooth and len(p.vertices)==4
        for i,a in enumerate(mats or []):
            if a[1](p): p.material_index=i+1
    if uv:
        L=me.uv_layers.new()
        for p in me.polygons:
            for li in p.loop_indices: L.data[li].uv=uv(me.vertices[me.loops[li].vertex_index].co,p)
    o=bpy.data.objects.new(name,me); bpy.context.scene.collection.objects.link(o)
    if M is not None: o.matrix_world=M
    if bevel: b=o.modifiers.new('b','BEVEL'); b.width=bevel; b.segments=3; b.limit_method='ANGLE'; 
    if unlit: UNLIT.append(o)
    return o
def prism(name,pts,y0,y1,m,M,uv=None,**k):   # a side profile (x,z), pulled along y
    n=len(pts); vs=[(x,y0,z) for x,z in pts]+[(x,y1,z) for x,z in pts]
    fs=[tuple(range(n)),tuple(range(2*n-1,n-1,-1))]+[(i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n)]
    return mesh(name,vs,fs,m,M,uv,**k)
def box(x,y,z,w,d,h,c,M,bevel=.012,**k): return prism('box',[(x,z),(x+w,z),(x+w,z+h),(x,z+h)],y,y+d,c if not isinstance(c,str) else mat(c),M,bevel=bevel,**k)
def rrect(x,z,w,h,r,n=6):
    o=[]
    for cx,cz,a in((x+w-r,z+r,-90),(x+w-r,z+h-r,0),(x+r,z+h-r,90),(x+r,z+r,180)):
        for i in range(n): t=math.radians(a+90*i/(n-1)); o.append((cx+r*math.cos(t),cz+r*math.sin(t)))
    return o
def plate(x,z,w,h,r,d,c,M,y=0,tex=None,unlit=False):
    uv=(lambda v,p:((v.x-x)/w,(v.z-z)/h)) if tex else None
    return prism('plate',rrect(x,z,w,h,r),y-d,y+.01,mat(c,tex),M,uv,unlit=unlit)
def tube(pts,r,c,M=None,n=10):
    cu=bpy.data.curves.new('tube','CURVE'); cu.dimensions='3D'; cu.bevel_depth=r; cu.bevel_resolution=3; s=cu.splines.new('POLY'); s.points.add(len(pts)-1)
    for k,p in enumerate(pts): s.points[k].co=(*p,1)
    cu.use_fill_caps=True; o=bpy.data.objects.new('tube',cu); bpy.context.scene.collection.objects.link(o); cu.materials.append(mat(c)); 
    if M is not None: o.matrix_world=M
    return o
def curve(p,n=9):
    p=[Vector(a) for a in p]; o=[]; g=lambda i:p[min(max(i,0),len(p)-1)]
    for i in range(len(p)-1):
        a,b,c,d=g(i-1),g(i),g(i+1),g(i+2)
        for k in range(n): t=k/n; o.append(.5*(2*b+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t**3))
    return o+[p[-1]]
def lathe(prof,c,M,n=40,**k):   # profile (r, along x)
    vs=[(x,r*math.cos(2*math.pi*i/n),r*math.sin(2*math.pi*i/n)) for r,x in prof for i in range(n)]; q=len(prof)
    fs=[(j*n+i,j*n+(i+1)%n,(j+1)*n+(i+1)%n,(j+1)*n+i) for j in range(q-1) for i in range(n)]+[tuple(range(n)),tuple(range((q-1)*n,q*n))]
    return mesh('lathe',vs,fs,mat(c),M,smooth=True,**k)
def disc(x,y,z,r,d,c,M,n=36): return prism('disc',[(x+r*math.cos(2*math.pi*i/n),z+r*math.sin(2*math.pi*i/n)) for i in range(n)],y-d,y,mat(c),M,bevel=.01)
CREAM,TAN,STEEL,DARK='#ead9ba','#cdb28c','#77747f','#3a3742'; RED,ORG='#c93a26','#ee7a2a'
# ---------------------------------------------------------------- ground
CR=[(-3.6,-1.2,.62),(-1.5,-3.6,.55),(4.0,-3.3,.5),(1.0,-4.0,.3),(-5.2,1.6,.8),(-4.9,-3.0,.4),(5.4,-1.6,.45),(-7.5,5.5,1.3),(-2.6,.9,.28)]
def gz(x,y):
    z=rc.ground_height(x,y)
    for cx,cy,r in CR:
        d=math.hypot(x-cx,y-cy)/r
        if d<1.7: z+=r*(-.46*max(0,1-d*d)**.6+.15*math.exp(-((d-1.08)/.17)**2))
    return z
def grid(xs,ys,name):
    vs=[(x,y,gz(x,y)) for y in ys for x in xs]; n=len(xs)
    o=mesh(name,vs,[(j*n+i,j*n+i+1,(j+1)*n+i+1,(j+1)*n+i) for j in range(len(ys)-1) for i in range(n-1)],mat('#80675d','dirt'),uv=lambda v,p:(v.x/18+.5,v.y/18+.5),smooth=True); NOLINE.append(o)
xs=np.concatenate([np.linspace(-45,-9,40)[:-1],np.linspace(-9,9,300)[:-1],np.linspace(9,50,44)]); ys=np.concatenate([np.linspace(-9,8,280)[:-1],8+(62*np.linspace(0,1,70)**1.8)])
grid(xs,ys,'ground')
rc.ridge(62,4.0,9.0,(.02,.024,.05),3); rc.ridge(48,1.5,6.0,(.01,.012,.028),11)
def rock(x,y,w,d,h,c,seed,sink=.12):   # a cut stone: the hull of a few points
    r=random.Random(seed); bm=bmesh.new()
    for i in range(16):
        a=r.uniform(0,6.283); e=r.uniform(0,1)**.6; f=math.sqrt(max(0,1-(e*.92)**2)); bm.verts.new((w/2*f*math.cos(a),d/2*f*math.sin(a),h*e))
    for i in range(7): a=i/7*6.283+r.uniform(-.2,.2); bm.verts.new((w/2*math.cos(a),d/2*math.sin(a),-h*sink))
    bmesh.ops.convex_hull(bm,input=bm.verts); bmesh.ops.dissolve_limit(bm,angle_limit=.30,verts=bm.verts,edges=bm.edges)
    me=bpy.data.meshes.new('rock'); bm.to_mesh(me); bm.free(); me.materials.append(mat(c)); o=bpy.data.objects.new('rock',me); bpy.context.scene.collection.objects.link(o); o.location=(x,y,gz(x,y)); return o
FX,FY=1.55,0
for x,y,w,h,s in((-6.4,3.2,1.5,1.3,1),(-5.4,2.7,.6,.5,2),(-8.8,8.5,2.2,.9,3),(-6.6,9.5,1.2,.6,4),(-4.2,6.5,1.5,.9,5),(-2.9,-2.2,.34,.24,6),(-1.5,-2.3,.30,.22,7),(-1.75,-4.25,.2,.13,8),(2.35,-4.3,.2,.13,9),(5.0,-3.6,.5,.34,10),(-5.0,-1.0,.3,.2,11),(-9.5,14,3,1.5,12),(-13,11,2,1.6,13),(6.6,.9,.7,.5,14)): rock(x,y,w,w*.8,h,'#75706c',s)
# ---------------------------------------------------------------- the RV
A=math.radians(15); RV=Matrix.Translation((2.1,4.15,0))@Matrix.Rotation(A,4,'Z')@Matrix.Translation((-4.2,0,0)); W=2.45
def arch(cx,r,n=22): return [(cx-r*math.cos(math.pi*i/n),.50+(r)*math.sin(math.pi*i/n)) for i in range(n+1)]
prof=[(0,.52)]+arch(1.02,.60)+arch(7.35,.60)+[(8.6,.52),(8.6,2.62),(8.5,2.75),(.92,2.75),(.78,2.66),(.18,1.62),(0,1.45)]
suv=lambda v,p:(v.x/8.6,(v.z-.4)/2.4)
prism('body',prof,0,W,mat(CREAM),RV,suv,mats=[(mat('x','side'),lambda p:abs(p.normal.y)>.9)],bevel=.035)
front=Matrix.Rotation(0,4,'Z')
# windscreen on the slope, grille, lights, bumper
sl=math.atan2(1.04,.60); FM=RV@Matrix.Translation((.18,0,1.62))@Matrix.Rotation(-math.pi/2,4,'Z')@Matrix.Rotation(sl-math.pi/2,4,'X')   # x across (toward -y), z up the slope
plate(-W+.16,.12,W-.32,.92,.08,.03,TAN,FM); plate(-W+.22,.18,W-.44,.80,.06,.045,'x',FM,tex='gW',unlit=True); box(-W/2-.02,-.06,.18,.04,.03,.80,DARK,FM)
NM=RV@Matrix.Rotation(-math.pi/2,4,'Z'); plate(-W+.62,.86,W-1.24,.40,.05,.03,DARK,NM)
for k in range(4): box(-W+.66,-.05,.90+k*.09,W-1.32,.03,.035,STEEL,NM)
for x in(-.40,-W+.40):
    disc(x,-.0,1.06,.17,.05,STEEL,NM); o=disc(x,-.045,1.06,.125,.03,'#ffe2a0',NM); UNLIT.append(o)
box(-W-.06,-.17,.46,W+.12,.18,.26,STEEL,NM,.03); plate(-W+.05,1.40,W-.1,.05,.02,.02,RED,NM)
box(-.10,-.05,.46,.62,.06,.24,STEEL,RV,.02)
# cap over the cab
prism('cap',[(.30,2.70),(.42,3.02),(1.35,3.10),(1.55,2.74)],.12,W-.12,mat(CREAM),RV,bevel=.04); prism('capw',[(.36,2.78),(.44,2.96),(.47,2.96),(.39,2.78)],.4,W-.4,mat(DARK),RV)
# side cab window (follows the slope)
prism('cabf',[(.42,1.66),(1.16,1.66),(1.16,2.40),(.84,2.40)],-.025,.01,mat(TAN),RV,bevel=.012); prism('cabg',[(.53,1.73),(1.09,1.73),(1.09,2.33),(.87,2.33)],-.04,.01,mat('x','gS'),RV,lambda v,p:((v.x-.5)/.6,(v.z-1.73)/.6),unlit=True)
box(.60,-.043,1.73,.03,.01,.45,DARK,RV,0); tube([(.40,0,2.0),(.33,-.20,1.98)],.018,DARK,RV); box(.24,-.30,1.74,.10,.16,.38,DARK,RV,.03); plate(1.02,1.18,.17,.055,.025,.03,DARK,RV)
def win(x,z,w,h,t,split=False):
    plate(x-.05,z-.05,w+.1,h+.1,.10,.035,TAN,RV); plate(x,z,w,h,.07,.047,'x',RV,tex=t,unlit=True)
    if split: box(x+w/2-.02,-.06,z,.04,.03,h,TAN,RV,.004)
win(1.46,1.74,.52,.60,'gB'); win(2.02+.08,1.74,.52,.60,'gA'); win(2.90,1.84,.38,.46,'gC'); win(3.46,1.74,.82,.60,'gD',True)
win(6.20,1.84,.36,.44,'gC'); win(6.68,1.84,.0+.36,.44,'gC'); win(7.98-.98,1.80,.70,.54,'gF',True)
# patch, second patch, the cables that come out of it
prism('patch',[(4.50,2.42),(5.24,2.44),(5.42,2.18),(5.38,1.18),(4.92,1.06),(4.52,1.20)],-.05,.01,mat('#7d7884'),RV,bevel=.012)
prism('patch2',[(4.74,2.10),(5.33,2.14),(5.30,1.52),(4.79,1.46)],-.08,.01,mat('#a4603a'),RV,bevel=.01)
for x,z in((4.57,2.36),(4.90,2.37),(5.20,2.38),(5.36,1.26),(4.92,1.13),(4.58,1.25),(4.57,1.8)): disc(x,-.045,z,.022,.018,'#b0a69e',RV,10)
for x,z in((4.80,2.05),(5.05,2.07),(5.28,2.08),(5.25,1.57),(5.02,1.54),(4.84,1.52)): disc(x,-.075,z,.022,.018,'#c9a58a',RV,10)
for k,(c,r) in enumerate(((DARK,.05),(ORG,.032),(RED,.036))): tube(curve([(4.86+k*.10,-.03,1.20),(4.86+k*.10,-.13,1.04),(4.72+k*.11,-.16,.82),(4.60+k*.12,-.12,.60),(4.60+k*.12,.10,.44)]),r,c,RV)
# door
plate(5.56,.56,.56,1.86,.06,.035,'#d8c39d',RV); plate(5.66,1.72,.36,.58,.07,.05,TAN,RV); plate(5.70,1.76,.28,.50,.05,.06,'x',RV,tex='gE',unlit=True); plate(5.61,1.22,.055,.17,.02,.07,DARK,RV)
plate(5.56,1.49,.56,.11,.01,.038,RED,RV); plate(5.56,1.40,.56,.075,.01,.038,ORG,RV)
box(5.50,-.26,.42,.68,.28,.06,STEEL,RV); box(5.55,-.22,.26,.58,.24,.05,STEEL,RV)
def vent(x,z,w,h,n,c=STEEL):
    plate(x,z,w,h,.03,.03,c,RV)
    for i in range(n): box(x+.05,-.055,z+h*(i+.45)/n-.01,w-.1,.03,h/n*.42,DARK,RV,.004)
vent(1.78,1.02,.38,.24,3); vent(3.02,.98,.46,.28,4); vent(6.42,1.02,.36,.24,3); vent(7.98,1.0,.40,.26,3); plate(3.66,.98,.66,.27,.04,.02,'#d8c39d',RV); plate(3.94,1.03,.11,.035,.01,.03,DARK,RV)
for x,w,c in((1.86,.78,TAN),(2.80,.80,STEEL),(4.46-.0,.0,TAN),(6.30-.10,.42,STEEL)):
    if w: plate(x,.55,w,.26,.03,.022,c,RV); plate(x+.06,.68,.10,.035,.01,.032,DARK,RV)
vent(3.74,.55,.62,.26,3,'#5d5967')
# ladder
for x in(8.18,8.44): tube([(x,-.08,.72),(x,-.08,2.80)],.018,STEEL,RV)
for k in range(9): tube([(8.18,-.08,.85+k*.22),(8.44,-.08,.85+k*.22)],.014,STEEL,RV)
# wheels with fenders
for cx in(1.02,7.35):
    pts=[(cx+r*math.cos(t),.50+r*math.sin(t)) for r,ts in((.70,np.linspace(math.pi,0,24)),(.59,np.linspace(0,math.pi,24))) for t in ts]; prism('fender',pts,-.07,.02,mat('#b99a72'),RV,bevel=.01)
    for y in(.02,W-.36):
        M=RV@Matrix.Translation((cx,y+.17,.50))@Matrix.Rotation(-math.pi/2,4,'Z')     # local x -> -y, out of the side
        lathe([(.44,-.17),(.50,-.10),(.50,.12),(.46,.19),(.32,.19)],DARK,M); lathe([(.31,.10),(.31,.195),(.27,.20),(.245,.13)],'#99959c',M,bevel=0); lathe([(.12,.10),(.12,.20),(.09,.22)],'#99959c',M)
        if y<1:
            for k in range(8): a=k*math.pi/4; disc(cx+.175*math.cos(a),y-.0+.03,.50+.175*math.sin(a),.026,.03,'#c8c2bd',RV,8)
            for k in range(26):
                a=k*2*math.pi/26; T=RV@Matrix.Translation((cx,y+.0,.50))@Matrix.Rotation(a,4,'Y'); box(.445,.0,-.035,.075,.33,.07,'#2b2833',T,.01)
box(.4,.5,.40,7.9,1.6,.22,'#2b2733',RV,0); tube([(2.0,.15,.44),(6.7,.15,.40)],.05,DARK,RV)
# roof: rack, load, antenna, engines
for y in(.10,W-.10):
    for z in(2.92,3.06): tube([(1.7,y,z),(8.45,y,z)],.020,STEEL,RV)
    for k in range(9): x=1.7+k*6.75/8; tube([(x,y,2.72),(x,y,3.06)],.018,STEEL,RV)
def load(x,w,h,d,c,k=0,y=.25,yaw=0):
    M=RV@Matrix.Translation((x+w/2,y+d/2,2.80))@Matrix.Rotation(math.radians(yaw),4,'Z')@Matrix.Translation((-w/2,-d/2,0)); box(0,0,0,w,d,h,c,M,.02)
    if k==1:
        for i in range(int(w/.09)-1): box(.07+i*.09,-.012,.07,.035,.03,h-.14,DARK,M,0)
    if k==2: disc(w/2,-.0,h/2,h*.36,.02,DARK,M); [box(w/2-h*.33,-.03,h/2-.01+dz,h*.66,.015,.02,STEEL,M,0) for dz in(-.07,0,.07)]
    if k==3:
        for q in(.22,.72): box(w*q,-.012,-.005,.07,d+.024,h+.017,'#4f3a34',M,.004)
    if k==4: tube([(w*.5,-.02,h*.2),(w*.5,-.02,h*.8)],.02,DARK,M)
load(1.85,.50,.30,.7,STEEL,2,yaw=4); load(2.48,.66,.40,.8,'#8c6a48',3,yaw=-5); load(3.28,.86,.26,.9,CREAM,1); load(4.26,.40,.40,.6,'#5c6f63',3,yaw=8); load(4.80,.84,.30,.8,STEEL,1); load(5.76,.60,.26,.7,'#8a4636',3,yaw=-6); load(6.50,.88,.32,.9,CREAM,1); load(7.52,.50,.44,.7,'#6b6777',2,yaw=5)
for x,y,l,c in((2.2,1.5,2.6,'#5c6f63'),(5.1,1.5,2.4,'#8c6a48')): M=RV@Matrix.Translation((x,y,3.02)); lathe([(.05,0),(.22,.02),(.22,l),(.05,l+.02)],c,M)
tube([(1.62,.5,3.0),(1.60,.5,3.62),(1.52,.5,3.95)],.012,DARK,RV); o=disc(1.52,.52,3.96,.035,.05,'#ff5a3c',RV,12); UNLIT.append(o)
for y,z in((.62,2.42),(1.75,2.42),(.62,1.28),(1.75,1.28)):
    M=RV@Matrix.Translation((8.55,y,z))@Matrix.Rotation(math.radians(-9),4,'Y')
    lathe([(.42,0),(.46,.08),(.46,.42),(.36,.50),(.36,.80),(.40,.84),(.40,.96),(.30,1.02),(.34,1.20),(.50,1.62),(.56,1.95),(.50,1.95),(.30,1.3)],'#6d6a78',M); lathe([(.475,.18),(.475,.30)],'#f3bd4a',M)
    for r,x in((.47,.44),(.42,.90),(.50,1.55)): lathe([(r,x),(r+.03,x+.01),(r+.03,x+.05),(r,x+.06)],DARK,M)
tube(curve([(8.5,.05,2.55),(8.9,-.1,2.3),(9.0,-.05,1.9),(9.5,.1,1.75)]),.05,RED,RV); tube(curve([(8.5,.02,1.9),(8.85,-.12,1.7),(8.95,-.05,1.1),(9.4,.2,.9)]),.055,DARK,RV); tube(curve([(8.55,.1,.95),(8.9,.0,.75),(9.3,.1,1.0),(9.9,.3,.9)]),.045,RED,RV)
# what a crew piles up: dish, spare wheel, tarp roll, solar panel
M=RV@Matrix.Translation((3.75,1.2,3.25))@Matrix.Rotation(math.radians(-52),4,'Z')@Matrix.Rotation(math.radians(-38),4,'Y'); lathe([(.02,.0),(.22,.05),(.40,.17),(.42,.17),(.22,.02),(.02,-.03)],'#b9b4ae',M); tube([(0,0,0),(.42,0,0)],.014,DARK,M); tube([(3.75,1.2,2.8),(3.75,1.2,3.25)],.03,STEEL,RV)
M=RV@Matrix.Translation((7.0,.55,3.36))@Matrix.Rotation(math.radians(-78),4,'Z')@Matrix.Rotation(math.radians(-8),4,'Y'); lathe([(.24,-.10),(.40,-.11),(.43,-.05),(.43,.05),(.40,.11),(.24,.10)],DARK,M); [lathe([(.23,.095*q),(.23,.112*q),(.19,.118*q),(.17,.104*q)],'#99959c',M) for q in(1,-1)]; [lathe([(.075,.10*q),(.075,.125*q),(.05,.13*q)],DARK,M) for q in(1,-1)]
M=RV@Matrix.Translation((5.2,.35,3.10)); lathe([(.05,0),(.15,.02),(.16,.5),(.15,1.15),(.05,1.17)],'#7c5a3a',M); [lathe([(.165,q),(.165,q+.06)],DARK,M) for q in(.25,.85)]
# awning: striped cloth, scalloped edge, poles
x0,x1,yo,zi,zo=2.15,6.75,-1.30,2.60,2.24; n=10
for i in range(n):
    c=ORG if i%2==0 else '#f0dfbf'; a,b=x0+(x1-x0)*i/n,x0+(x1-x0)*(i+1)/n; vs=[];fs=[];m=9
    for j in range(m+1):
        v=j/m; vs+=[(a,yo*v,zi+(zo-zi)*v-.13*math.sin(math.pi*v)),(b,yo*v,zi+(zo-zi)*v-.13*math.sin(math.pi*v))]
        if j: fs.append((2*j-2,2*j-1,2*j+1,2*j))
    mesh('cloth',vs,fs,mat(c),RV,smooth=True)
    q=12; vs=[(a+(b-a)*k/q,yo-.012,zo) for k in range(q+1)]+[(a+(b-a)*k/q,yo-.03,zo-.10-.12*math.sin(math.pi*k/q)**.8) for k in range(q+1)]; mesh('val',vs,[(k,k+1,q+2+k,q+1+k) for k in range(q)],mat(c),RV)
tube([(x0-.05,yo,zo),(x1+.05,yo,zo)],.024,'#8b7466',RV)
for x in(x0+.04,x1-.04): p=RV@Vector((x,yo,0)); tube([(x,yo,gz(p.x,p.y)-.02),(x,yo,zo)],.034,'#77675f',RV).visible_shadow=False; disc(x,yo+.09,gz(p.x,p.y)+.0,.0001,.001,DARK,RV,6)
PP=Vector((-3.25,2.7,0)); PP.z=gz(PP.x,PP.y); tube([PP,(PP.x,PP.y,3.05)],.040,'#77675f'); tube([(PP.x,PP.y,2.85),(-4.25,1.0,gz(-4.25,1.0))],.007,DARK); box(PP.x-.08,PP.y-.08,3.03,.16,.16,.05,DARK,Matrix(),.01)
B=[]
def string(a,b,sag,n,skip=0):
    a,b=Vector(a),Vector(b); f=lambda u:a.lerp(b,u)-Vector((0,0,sag*4*u*(1-u))); tube([f(i/40) for i in range(41)],.009,'#241d28')
    for i in range(skip,n): p=f((i+.5)/n); box(p.x-.018,p.y-.018,p.z-.055,.036,.036,.05,DARK,Matrix(),0); B.append(p-Vector((0,0,.10)))
S0=(PP.x,PP.y,3.02); string(S0,RV@Vector((x0,yo,zo+.03)),.26,9); string(S0,RV@Vector((1.75,.1,3.06)),.30,7,1); string(RV@Vector((x0,yo-.04,zo-.03)),RV@Vector((x1,yo-.04,zo-.03)),.17,13)
# ---------------------------------------------------------------- round the fire
for i in range(6):
    a=i/6*2*math.pi; foot=Vector((FX+.33*math.cos(a),FY+.33*math.sin(a),.03)); tip=Vector((FX-.05*math.cos(a),FY-.05*math.sin(a),.44)); d=tip-foot
    M=Matrix.Translation(foot)@d.to_track_quat('X','Z').to_matrix().to_4x4(); lathe([(.062,0),(.062,.1),(.055,d.length)],'#6d4028',M,14); lathe([(.056,-.004),(.056,.004)],'#dcae74',M,14)
NOLINE.append(rock(FX,FY,.95,.95,.03,'#4a3a40',77))
for i in range(12):
    a=i/12*2*math.pi+.1; r=.60+R.uniform(-.02,.03); w=R.uniform(.25,.32); RING.append(rock(FX+r*math.cos(a),FY+r*math.sin(a),w,w*.85,R.uniform(.17,.23),'#85807a',100+i))
def toward(x,y,cheat=0): return math.degrees(math.atan2(FY-y,FX-x))+90+cheat      # yaw that turns the front (-y) to the fire
def seat(x,y,yaw): return Matrix.Translation((x,y,gz(x,y)))@Matrix.Rotation(math.radians(yaw),4,'Z')
def logseat(x,y,L,r,yaw):
    rr=random.Random(int(L*100)); M=seat(x,y,yaw)@Matrix.Translation((-L/2,0,r*.90)); n,m=30,32; vs=[]
    for i in range(n+1):
        for k in range(m): a=2*math.pi*k/m; q=r*(1+.035*math.sin(a*3+i*.25)+.025*math.sin(a*7+1.7)); vs.append((i/n*L,q*math.cos(a),q*math.sin(a)))
    fs=[(i*m+k,i*m+(k+1)%m,(i+1)*m+(k+1)%m,(i+1)*m+k) for i in range(n) for k in range(m)]+[tuple(range(m))[::-1],tuple(n*m+k for k in range(m))]
    def uv(v,p):
        if abs(p.normal.x)>.9: return (.5+v.y/r*.46,.5+v.z/r*.46)
        a=math.atan2(v.z,v.y)/(2*math.pi)%1; c=math.atan2(p.center.z,p.center.y)/(2*math.pi)%1
        if a-c>.5: a-=1
        if c-a>.5: a+=1
        return (v.x/2.0,a)
    mesh('log',vs,fs,mat('x','bark'),M,uv,smooth=True,mats=[(mat('x','cut'),lambda p:abs(p.normal.x)>.9)])
SP=dict(Winger=(-.70,.16),Defender=(.42,1.85),Striker=(2.72,1.85),Playmaker=(3.76,.16))
if seats: x,y=SP['Defender']; logseat(x,y,1.75,.25,toward(x,y,-3)); x,y=SP['Striker']; logseat(x,y,1.55,.245,toward(x,y,3))
if seats:
    x,y=SP['Winger']; M=seat(x,y,toward(x,y,-32)); w,d,h=.86,.46,.46                      # cooler
    box(-w/2,-d/2,.03,w,d,h-.15,CREAM,M,.03); box(-w/2-.02,-d/2-.02,h-.13,w+.04,d+.04,.12,CREAM,M,.03); box(-w/2+.06,-d/2+.05,h-.02,w-.12,d-.1,.025,'#d8c39d',M,.01); box(-w/2-.008,-d/2-.008,.13,w+.016,d+.016,.075,'#d2502c',M,.004)
    for k in(-.25,.17): box(k,-d/2-.045,h-.22,.09,.04,.17,DARK,M,.01); box(k+.02,-d/2-.055,h-.20,.05,.02,.05,STEEL,M,.004)
    for s in(-1,1): box(s*(w/2+.03)-.02,-.13,.24,.04,.26,.045,DARK,M,.01); [box(s*w/2-(.09 if s>0 else 0),q,0,.09,.09,.06,DARK,M,.01) for q in(-d/2,d/2-.09)]
    box(-.11,-d/2-.012,.045,.20,.02,.07,STEEL,M,.006)
if seats:
    x,y=SP['Playmaker']; M=seat(x,y,toward(x,y,14)); s=.50; h=.46                             # crate
    box(-s/2,-s/2,0,s,s,h,'#e0862e',M,.012)
    for a in(-1,1):
        for b in(-1,1):
            box(a*(s/2-.04)-.055,b*(s/2-.04)-.055,-.01,.11,.11,h+.02,STEEL,M,.012)
    for z in(-.005,h-.085): 
        for t in range(4): box(-s/2,-s/2-.02,z,s,.04,.09,STEEL,M@Matrix.Rotation(t*math.pi/2,4,'Z'),.01)
    for t in range(4): T=M@Matrix.Rotation(t*math.pi/2,4,'Z'); box(-.075,-s/2-.02,.19,.15,.04,.09,DARK,T,.01); box(-.15,-s/2-.006,.12,.30,.01,.02,'#a85a1e',T,0)
# clutter in the wings, clear of the four spots
def drum(x,y,c,h=.80,r=.27,tilt=0):
    M=Matrix.Translation((x,y,gz(x,y)))@Matrix.Rotation(-math.pi/2,4,'Y'); lathe([(r*.93,0),(r,.01),(r,h*.32),(r*1.05,h*.34),(r,h*.36),(r,h*.64),(r*1.05,h*.66),(r,h*.68),(r,h-.01),(r*.92,h),(r*.92,h-.03)],c,M)
def can(x,y,yaw,c,h=.42):
    M=seat(x,y,yaw); prism('jerry',[(-.16,0),(.16,0),(.16,h*.80),(.09,h),(-.13,h),(-.16,h*.92)],-.07,.07,mat(c),M,bevel=.02); tube([(-.09,0,h),(-.08,0,h+.05),(.03,0,h+.05),(.04,0,h)],.013,DARK,M); box(.085,-.03,h*.86,.06,.06,.07,DARK,M,.01); [prism('rib',[(-.11,.07+q),(-.09,.05+q),(.11,h*.66+q),(.09,h*.68+q)],-.078,-.06,mat(c),M) for q in(0,)]; prism('rib',[(.11,.07),(.09,.05),(-.11,h*.66),(-.09,h*.68)],-.078,-.06,mat(c),M)
def crate2(x,y,z,w,d,h,yaw,c):
    M=Matrix.Translation((x,y,gz(x,y)+z))@Matrix.Rotation(math.radians(yaw),4,'Z'); box(-w/2,-d/2,0,w,d,h,c,M,.01)
    for k in(.02,h/2-.03,h-.08): box(-w/2-.012,-d/2-.012,k,w+.024,d+.024,.055,'#6b4c30',M,.004)
    for q in(-w/2-.018,w/2-.045): box(q,-d/2-.018,-.0,.063,.03,h,'#6b4c30',M,.004)
crate2(5.75,2.35,0,.85,.6,.5,-14,'#94683e'); crate2(5.65,2.4,.5,.55,.45,.36,9,'#7d5a3a'); drum(6.55,2.0,'#8a3a28'); drum(7.05,2.6,'#4d6266'); can(5.05,2.35,-28,'#5f6b4a'); can(4.72,2.62,8,'#8a3a28')
can(-1.62,1.55,24,'#5f6b4a'); can(-1.95,1.75,-10,'#a4502c'); M=seat(-2.35,1.95,-68); lathe([(.24,-.10),(.40,-.11),(.43,-.05),(.43,.05),(.40,.11),(.24,.10)],DARK,M@Matrix.Translation((0,0,.41))@Matrix.Rotation(math.radians(-14),4,'Y')); [lathe([(.23,.095*q),(.23,.112*q),(.19,.118*q),(.17,.104*q)],'#99959c',M@Matrix.Translation((0,0,.41))@Matrix.Rotation(math.radians(-14),4,'Y')) for q in(1,-1)]; [lathe([(.075,.10*q),(.075,.125*q),(.05,.13*q)],DARK,M@Matrix.Translation((0,0,.41))@Matrix.Rotation(math.radians(-14),4,'Y')) for q in(1,-1)]
for x,y,c in((1.62,-1.42,'#b8412c'),(1.80,-1.60,'#9aa0a0')): lathe([(.033,0),(.036,.01),(.036,.12),(.030,.13)],c,Matrix.Translation((x,y,gz(x,y)))@Matrix.Rotation(-math.pi/2,4,'Y'),16)
lathe([(.036,0),(.036,.13)],'#9aa0a0',Matrix.Translation((1.36,-1.62,gz(1.36,-1.62)+.036))@Matrix.Rotation(.7,4,'Z'),16)
# a cloth over the lights' wire
CL=RV@Vector((1.05,.0,2.55))
# ---------------------------------------------------------------- light
for i,(z,w) in enumerate([(.32,95),(.62,120),(.95,75)]): rc.lamp(f'fire{i}','POINT',(FX,FY,z),(1,.52,.22),w,.10,group='fire')
for o in bpy.data.objects: 
    if o.name.startswith('lathe') and (o.matrix_world.translation.xy-Vector((FX,FY))).length<.6: o.visible_shadow=False
rc.lamp('moon','SUN',(-20,-6,22),(.46,.62,1.),2.6,.02,aim=(1.5,2,.5)); rc.lamp('fill','AREA',(-3.5,-9,5.5),(.40,.46,.85),110,6,aim=(1.4,.8,.9))
for k in range(5): p=RV@Vector((x0+.45+k*.92,-.95,2.02)); rc.lamp(f'bulb{k}','POINT',p,(1,.64,.32),17,.12,group='bulbs')
rc.lamp('cab','POINT',(-2.7,1.7,2.4),(1,.64,.32),10,.2,group='bulbs')
sc=bpy.context.scene; rc.settings(size,size*9//16,samples); sc.cycles.max_bounces=3; vl.update()
obs=[o for o in bpy.data.objects if o.type in('MESH','CURVE')]
for i,o in enumerate(obs): o.pass_index=i+1
q=lambda p:(lambda t:(t.x*1920,(1-t.y)*1080,t.z))(world_to_camera_view(sc,cam,Vector(p)))
json.dump(dict(ring=[o.pass_index for o in RING],unlit=[o.pass_index for o in UNLIT],noline=[o.pass_index for o in NOLINE],ground=next(o.pass_index for o in obs if o.name=='ground'),bulbs=[q(p) for p in B],fire=q((FX,FY,0)),fire1=q((FX,FY,1)),spots={k:[q((x,y,gz(x,y)+z)) for z in(0,1)] for k,(x,y) in SP.items()}),open(WORK/f'{out}.json','w'))
rc.multilayer(str(WORK/f'{out}.exr'))
