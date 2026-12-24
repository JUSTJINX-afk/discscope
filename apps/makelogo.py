"""Draws the DiscScope logo: a CD with a sound wave through it, in 3D, the way a 1990s console would.
Low resolution, whole-pixel corners and 15-bit color with a 4x4 dither."""
import numpy as np, math, colorsys, os, sys
from PIL import Image
import shapely
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src')); import makefont
SH=makefont.shapes(); D=np.array([[-4,0,-3,1],[2,-2,3,-1],[-3,1,-4,0],[3,-1,2,-2]])
def rot(ax,ay,az):
    cx,sx,cy,sy,cz,sz=[f(v) for v in map(math.radians,(ax,ay,az)) for f in (math.cos,math.sin)]
    return np.array([[cz,-sz,0],[sz,cz,0],[0,0,1]])@np.array([[cy,0,sy],[0,1,0],[-sy,0,cy]])@np.array([[1,0,0],[0,cx,-sx],[0,sx,cx]])
L=np.array([-.45,.65,.65]); L/=np.linalg.norm(L)
class Scene:
    def __init__(s,w,h): s.w,s.h=w,h; s.c=np.zeros((h,w,3)); s.z=np.full((h,w),1e9)
    def tri(s,P,C,add=False,bias=0):      # P screen x,y,z ; C colours
        (x0,y0,_),(x1,y1,_),(x2,y2,_)=P; a=(x1-x0)*(y2-y0)-(y1-y0)*(x2-x0)
        if abs(a)<1e-6: return
        l,r=max(0,int(min(x0,x1,x2))),min(s.w-1,int(max(x0,x1,x2))+1); t,b=max(0,int(min(y0,y1,y2))),min(s.h-1,int(max(y0,y1,y2))+1)
        if l>r or t>b: return
        Y,X=np.mgrid[t:b+1,l:r+1]+.5; u=((x1-X)*(y2-Y)-(y1-Y)*(x2-X))/a; v=((x2-X)*(y0-Y)-(y2-Y)*(x0-X))/a; w=1-u-v
        z=u*P[0][2]+v*P[1][2]+w*P[2][2]-bias; m=(u>=-1e-6)&(v>=-1e-6)&(w>=-1e-6)&(z<s.z[t:b+1,l:r+1]); c=u[...,None]*C[0]+v[...,None]*C[1]+w[...,None]*C[2]
        q=s.c[t:b+1,l:r+1]
        if add: q[m]+=c[m]
        else: q[m]=c[m]; s.z[t:b+1,l:r+1][m]=z[m]
    def out(s):
        d=np.tile(D,(s.h//4+1,s.w//4+1))[:s.h,:s.w,None]; return Image.fromarray((np.clip(s.c+d,0,255).astype(int)&0xf8).astype('uint8'))
class Cam:
    def __init__(s,cx,cy,f=300,dist=5): s.cx,s.cy,s.f,s.d=cx,cy,f,dist
    def p(s,v): k=s.f/(s.d-v[2]); return (round(s.cx+v[0]*k),round(s.cy-v[1]*k),s.d-v[2])      # whole pixels, like the console
def lit(n,c,amb=.28): d=max(0,float(n@L)); return np.array(c,float)*(amb+.85*d)+255*max(0,d)**14*.55
rgb=lambda h,s=1,v=1:np.array(colorsys.hsv_to_rgb(h%1,s,v))*255
def disc(S,C,M,o,R=1,hole=.2,th=.14,n=20,spin=0,face=None):
    o=np.array(o,float); a=[2*math.pi*i/n for i in range(n+1)]; pt=lambda r,t,z:C.p(M@np.array([r*math.cos(t),r*math.sin(t),z])+o); N=M@np.array([0,0,1.])
    def col(r,t):
        g=.30+.7*abs(math.cos(t+spin))**3; q=((t+spin)/math.pi)%1; m=max(0,1-abs(q-.5)*3.2)**.6; b=rgb(.98-(q-.19)*1.35+r*.12,.95,1); g=.62+.38*abs(math.cos(t+spin))**2; base=np.array([205,212,245.]); return ((base*(1-m)+b*m)*g).clip(0,255) if face is None else face(r,t)
    for i in range(n):
        A,B=a[i],a[i+1]
        for r0,r1,k in ((hole,hole+.17,.45),(hole+.17,R*.6,1),(R*.6,R,1)):
            q=[(r0,A),(r1,A),(r1,B),(r0,B)]; c=[col(*x)*k for x in q]; p=[pt(*x,th/2) for x in q]; S.tri((p[0],p[1],p[2]),(c[0],c[1],c[2])); S.tri((p[0],p[2],p[3]),(c[0],c[2],c[3]))
        for r,sg in ((R,1),(hole,-1)):
            c=[lit(M@np.array([math.cos(t)*sg,math.sin(t)*sg,0]),(150,150,215)) for t in (A,B)]; p=[pt(r,A,th/2),pt(r,A,-th/2),pt(r,B,-th/2),pt(r,B,th/2)]; S.tri((p[0],p[1],p[2]),(c[0],c[0],c[1])); S.tri((p[0],p[2],p[3]),(c[0],c[1],c[1]))
CHROME=[(0,(20,20,90)),(.30,(120,150,255)),(.50,(245,250,255)),(.53,(60,25,90)),(.75,(230,80,200)),(1,(255,225,150))]
def grad(st,t):
    for (a,p),(b,q) in zip(st,st[1:]):
        if t<=b: k=(t-a)/(b-a); return np.array(p)*(1-k)+np.array(q)*k
    return np.array(st[-1][1],float)
def word(S,C,M,o,text,size,depth,st,side,gap=.06):
    o=np.array(o,float); k=size/700; xs=[]; x=0
    for ch in text: g=SH[ch]; b=g.bounds; xs.append(x-b[0]*k); x+=(b[2]-b[0])*k+gap*size
    W=x-gap*size
    for ch,x0 in zip(text,xs):
        g=SH[ch].simplify(9); ps=list(getattr(g,'geoms',[g]))
        for z in np.linspace(-depth/2,depth/2,16):        # the sides
            for q in ps:
                for ring in (q.exterior,*q.interiors):
                    e=list(ring.coords); sg=1 if ring.is_ccw else -1
                    for (ax,ay),(bx,by) in zip(e,e[1:]):
                        n=np.array([(by-ay),-(bx-ax),0.])*(1 if ring.is_ccw else -1)*(1 if ring is q.exterior or ring.equals(q.exterior) else -1); l=np.linalg.norm(n); 
                        if l<1e-6: continue
                        c=lit(M@(n/l),side,.2); p=[C.p(M@np.array([X*k+x0-W/2,Y*k-size/2,z+dz])+o) for X,Y,dz in ((ax,ay,0),(bx,by,0),(bx,by,-depth/15),(ax,ay,-depth/15))]; S.tri((p[0],p[1],p[2]),(c,c,c)); S.tri((p[0],p[2],p[3]),(c,c,c))
        tr=shapely.constrained_delaunay_triangles(g)
        # split each triangle into bands so the metal shine follows the height
        for t in getattr(tr,'geoms',tr):
            for i in range(24):
                y0,y1=-20+i*740/24,-20+(i+1)*740/24; cut=t.intersection(shapely.box(-2000,y0,3000,y1))
                if cut.is_empty or cut.geom_type!='Polygon': continue
                e=list(cut.exterior.coords)[:-1]; p=[C.p(M@np.array([X*k+x0-W/2,Y*k-size/2,depth/2])+o) for X,Y in e]; c=[grad(st,min(1,max(0,Y/700))) for X,Y in e]
                for j in range(1,len(e)-1): S.tri((p[0],p[j],p[j+1]),(c[0],c[j],c[j+1]),bias=.01)
def sky(S,a=(10,8,60),b=(70,60,190),cy=.42):
    Y,X=np.mgrid[0:S.h,0:S.w]; l=np.clip(1-np.hypot((X-S.w/2)/(S.w*.62),(Y-S.h*cy)/(S.h*.75)),0,1)[...,None]; S.c=np.array([2,2,14.])*(1-l)+np.array(b,float)*l**1.3+np.array(a)*l*(1-l)
def rays(S,C,o,n=14,r=6,c=(60,20,110)):
    for i in range(n):
        a=2*math.pi*i/n; p=[C.p(np.array(o)+np.array([math.cos(a+k)*q,math.sin(a+k)*q,-3])) for k,q in ((0,0),(-.09,r),(.09,r))]; S.tri(p,(np.array(c,float),np.zeros(3),np.zeros(3)),add=True)

# The sound wave. Its rough, blocky edges are on purpose.
def trace(S,C,M,o,x0,x1,amp,c,n=22,w=.085,dep=.16):
    o=np.array(o,float); f=lambda x:amp*math.exp(-(x/.62)**2)*(math.cos(x*8.5)+.25*math.sin(x*4)); xs=np.linspace(x0,x1,n)
    for a,b in zip(xs,xs[1:]):
        ya,yb=f(a),f(b); t=np.array([0,w*math.hypot(1,min(2.2,abs((yb-ya)/(b-a)))),0])
        for z0,z1,k in ((dep,dep,1),):
            q=[np.array([a,ya,z0])+t,np.array([a,ya,z0])-t,np.array([b,yb,z1])-t,np.array([b,yb,z1])+t]; p=[C.p(M@v+o) for v in q]; cc=[np.array(c,float),np.array(c)*.55,np.array(c)*.55,np.array(c,float)]; S.tri((p[0],p[1],p[2]),cc[:3]); S.tri((p[0],p[2],p[3]),(cc[0],cc[2],cc[3]))
            e=[v-np.array([0,0,dep*.9]) for v in q]; pe=[C.p(M@v+o) for v in e]
            for i,j in ((0,3),(1,2)): S.tri((p[i],p[j],pe[j]),(np.array(c)*.3,)*3); S.tri((p[i],pe[j],pe[i]),(np.array(c)*.3,)*3)
def mark(S,C):
    M=rot(-10,-30,0); disc(S,C,M,(0,0,0),1.0,.2,.2,24,1.1); trace(S,C,M,(0,0,0),-1.35,1.35,.55,(120,255,90),dep=.34)
def icon(n=128):
    S=Scene(n,n); sky(S); C=Cam(n/2,n/2,n*1.5); rays(S,C,(0,0,0),c=(50,20,95)); mark(S,C); return S.out()
def picture():
    S=Scene(320,240); sky(S); C=Cam(160,240*.36,240*1.18); rays(S,C,(0,0,0),c=(50,20,95)); mark(S,C); word(S,Cam(160,240*.79,320*.80),rot(14,0,0),(0,0,0),'DISCSCOPE',.72,.34,CHROME,(70,60,200)); return S.out()
