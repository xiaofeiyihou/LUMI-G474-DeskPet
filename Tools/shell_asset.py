"""Parametric model of LUMI's ceramic shell. Generate RGB565 ROM data only.
The firmware draws all lights, gaze, face expressions, and effects in real time."""
from pathlib import Path
import numpy as np
from math import sin,cos

W,H,S=152,128,4
Y,X=np.mgrid[:H*S,:W*S].astype(np.float32)
Y=(Y+.5)/S
X=(X+.5)/S-W/2
base=np.array([9,22,45],np.float32)
rgb=np.broadcast_to(base,(*X.shape,3)).copy()
alpha=np.zeros_like(X,dtype=bool)
def col(h):
    return np.array([(h>>16)&255,(h>>8)&255,h&255],np.float32)
def c(a):
    return np.clip(a,0,1)
def mix(a,b,k):
    return np.asarray(a)+(np.asarray(b)-a)*c(k)[...,None]
def put(d,color,opacity=1):
    on=d<=0
    if np.isscalar(color):color=col(color)
    if np.ndim(color)>1:color=color[on]
    if not np.isscalar(opacity):opacity=opacity[on,None]
    rgb[on]=rgb[on]+(color-rgb[on])*opacity
    alpha[on]=True
def ellipse(x,y,a,b,n=2,angle=0):
    u=(X-x)*cos(angle)+(Y-y)*sin(angle)
    v=(Y-y)*cos(angle)-(X-x)*sin(angle)
    return ((np.abs(u/a)**n + np.abs(v/b)**n)**(1/n)-1)*min(a,b)
def capsule(x0,y0,x1,y1,r):
    dx=x1-x0;dy=y1-y0
    t=c(((X-x0)*dx+(Y-y0)*dy)/(dx*dx+dy*dy))
    return np.hypot(X-x0-t*dx,Y-y0-t*dy)-r
def tri(a,b,d,r=0):
    cross=lambda p,q:(q[0]-p[0])*(Y-p[1])-(q[1]-p[1])*(X-p[0])
    sign=np.sign((b[0]-a[0])*(d[1]-a[1])-(b[1]-a[1])*(d[0]-a[0]))
    inside=(cross(a,b)*sign>=0)&(cross(b,d)*sign>=0)&(cross(d,a)*sign>=0)
    dist=np.minimum.reduce([capsule(*p,*q,0) for p,q in [(a,b),(b,d),(d,a)]])
    return np.where(inside,-dist,dist)-r
def porcelain(d,x,y,w,h,shade=1,edge=3):
    u=(X-x)/w;v=(Y-y)/h
    ny,nx=np.gradient(d)
    length=np.maximum(.001,np.hypot(nx,ny))
    nx/=length;ny/=length
    bevel=np.exp(np.minimum(0,d/edge))
    t=c((.73+.20*u+.44*v)*.91 + .27*bevel)
    lit=mix(col(0xffffff),col(0xbed6ff),t**1.6)
    lit=mix(lit,col(0x6084c8),.83*c(.13+.27*u+.71*v+.34*bevel))
    lit=mix(lit,col(0xf9fcff),.8*np.exp(-((u+.28)**2*1.6+(v+.43)**2)*3.3))
    lit=mix(lit,col(0x203a72),bevel*.55)
    lit=mix(lit,col(0x64eeff),bevel*c(.3+nx*.54-ny*.68))
    lit=mix(lit,col(0xc7abff),bevel*c(-nx*.65+ny*.4))
    lit=mix(lit,col(0xffffff),np.exp(-((d+1.9)/.7)**2)*c(-ny*.72-nx*.35))
    put(d-0.75,0x233961)
    put(d,lit*shade)
def shine(d,x,y,a,b,amount=1):
    put(d,0xffffff,np.exp(-((X-x)**2/a**2+(Y-y)**2/b**2))*amount)
def ring(x,y,r,width,color):
    put(abs(ellipse(x,y,r,r))-width*.5,color)
# Curved charging tail and its ceramic tip.
tail=np.hypot((X-42)*1.02,(Y-93)*1.16)-23
tail=np.maximum(abs(tail)-5,np.maximum(34-X,90-Y))
porcelain(tail,42,94,24,24,.83)
put(ellipse(64,91,6,4),0x132e51)
porcelain(ellipse(65,85,7.5,10,2.35,.28),65,85,8,12)
put(ellipse(65,84,3.7,6,2,.28),0x145c7f)
put(ellipse(65,83,2.3,4.5,2,.28),0x54fafa)
# Legs, compact torso and articulated paws.
for s in (-1,1):
    put(ellipse(s*18,114,10.3,10.6),0x192d5e)
    porcelain(ellipse(s*20,120,13,7.2,2.35,-s*.16),s*20,120,13,7,.96,2.0)
porcelain(ellipse(0,96,28,24,2.1),0,96,28,25)
put(ellipse(0,91,27.5,11),0x0c254e,.3)
put(ellipse(0,88,30,10),0x1a3260)
put(ellipse(0,93,21.5,5),0x2bd3ee)
put(ellipse(0,91,22,5),0x0c2046)
for s in (-1,1):
    put(ellipse(s*26,97,13,13),0x172c55)
    porcelain(ellipse(s*31,99,10.5,17.5,2.15,s*.39),s*31,99,11,17,.95,2.6)
    put(capsule(s*35,103,s*38,98,.85),0x5280bb)
    put(capsule(s*35,103,s*38,98,.4),0x82ffff)
ring(0,106,7,.9,0x6594c5)
put(ellipse(0,106,6.4,6.4),0x102e58)
put(ellipse(0,106,4,4,1.2),0x47f7fb)
put(ellipse(-.7,105,2,2,1.2),0xe0fffd)
# Paired ears, inner glass strips, and acoustic pods.
for s in (-1,1):
    ear=tri((s*48,6),(s*51,37),(s*19,24),5.4)
    porcelain(ear,s*40,18,19,18,1,2.6)
    put(tri((s*47,10),(s*49,31),(s*30,24),2.4),0x345085)
    put(tri((s*46.8,11.5),(s*48,29),(s*32,23),1.4),mix(col(0x94feff),col(0x477fc7),(Y-10)/17))
    put(capsule(s*47,13,s*47.7,22,.78),0xc8ffff)
    put(ellipse(s*58,55,10,19,2.6),0x1d3566)
    porcelain(ellipse(s*61,55,7.8,15.3,2.45),s*61,55,8,15,.9,2)
    put(ellipse(s*65,56,2.7,10.7,2.6),0x183c66)
    put(capsule(s*65.4,49,s*65.4,62,1.15),0x53f3fa)
# Smooth superellipsoid shell. Recessed visor with a reflected upper arc.
head=ellipse(0,52,60,39,2.63)
porcelain(head,0,52,60,39,1,4.3)
shine(head,-21,20,32,13,.94)
for s in (-1,1):
    put(capsule(s*45,22.9,s*40,31,.45),0x83a9d0,.7)
    put(capsule(s*50,29,s*46,34,.42),0x82a6ca,.6)
    put(capsule(s*54,38,s*49,40,.62),0x668fc1,.6)
    for i in range(3):
        put(ellipse(s*(52+i*1.35),73-i*2,0.75,0.72),0x4b6396)
visor=ellipse(0,56,51.4,27.7,2.72)
put(visor-2.4,0x4b70a0,.65)
put(visor-1.7,mix(col(0x0a1f44),col(0x9bf9ff),c((Y-64)/25)))
put(visor-1.0,0x132950)
glass=mix(col(0x1e4069),col(0x050d20),(Y-23)/34)
glass=mix(glass,col(0x0e2f52),(.25+X/170)*c((Y-57)/24))
glass=mix(glass,col(0x36719e),.27*np.exp(np.minimum(0,visor*1.0)))
put(visor,glass)
shine(visor,-30,33,21,6,.12)
put(np.maximum(abs(ellipse(-6,61,48,30,2.65))-.6,np.maximum(visor+2,Y-37)),0x99c9ef,.44)
put(np.maximum(abs(visor+2)-.33,np.maximum(65-Y,abs(X)-42)),0x3c88a9,.65)
put(ellipse(0,21,5.4,3.4,1),0x3b6399)
put(ellipse(0,21,3.9,2.25,1),0x44dfec)
put(ellipse(-.5,20.6,2.4,1.2,1),0xf0ffff)
# RGB565 is the LCD's native format. Transparent samples use 0, never used by the shell.
p=np.clip(rgb.reshape(H,S,W,S,3).mean((1,3)),0,255).astype(np.uint16)
packed=((p[:,:,0]&248)<<8)|((p[:,:,1]&252)<<3)|(p[:,:,2]>>3)
packed[~alpha.reshape(H,S,W,S).any((1,3))]=0
with (Path(__file__).resolve().parents[1]/'App/shell_rom.h').open('w',encoding='ascii') as f:
    print('/* Original LUMI model. Generated by Tools/shell_asset.py. */',file=f)
    print(f'#define BOT_W {W}\n#define BOT_H {H}\nstatic const uint16_t shell[{W*H}]={{',file=f)
    for row in packed:
        print(','.join(map(str,row))+',',file=f)
    print('};',file=f)
print('Ceramic shell:',W,H,packed.nbytes,'bytes')
