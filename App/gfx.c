#include "gfx.h"
#include "platform.h"
#include "controls.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

int sw,sh,off_y,end_y;
Ink accent,glint,tint;
Ink band[BAND*320];
static uint32_t signature[320/BAND];
static bool invalidate;
static inline int lo(int a,int b){return a<b?a:b;}
static inline int hi(int a,int b){return a>b?a:b;}
static inline float minf(float a,float b){return a<b?a:b;}
static inline float maxf(float a,float b){return a>b?a:b;}

void rect(int x,int y,int w,int h,Ink c) {
    int l=hi(0,x),r=lo(sw,x+w);
    if (l>=r) return;
    int top=hi(y,off_y),bottom=lo(y+h,end_y);
    for (int j=top;j<bottom;j++) {
        Ink *p=band+(j-off_y)*sw;
        for(int i=l;i<r;i++)p[i]=c;
    }
}
void pill(int x,int y,int w,int h,int radius,Ink c) {
    if(!visible(y,h)||w<=0||h<=0)return;
    int r=lo(radius,lo(h,w)/2);
    int top=hi(y,off_y),bottom=lo(y+h,end_y);
    for(int j=top;j<bottom;j++) {
        int dy=lo(j-y,y+h-1-j);
        if (dy>=r) {rect(x,j,w,1,c);continue;}
        float f=r-dy-0.5f;
        float dx=r-sqrtf((float)r*r-f*f);
        int edge=(int)dx;
        rect(x+edge+1,j,w-2*edge-2,1,c);
        int a=(int)((edge+1-dx)*255);
        px(x+edge,j,c,a);px(x+w-edge-1,j,c,a);
    }
}
void card(int x,int y,int w,int h,int r,Ink fill,Ink border) {
    pill(x,y,w,h,r,border);pill(x+1,y+1,w-2,h-2,r-1,fill);
}
void glow(int x,int y,int rx,int ry,Ink c,int a) {
    int top=hi(y-ry,off_y),bottom=lo(y+ry,end_y);
    if (bottom<=top || rx<=0 || ry<=0) return;
    float kx=1.0f/(rx*rx),ky=1.0f/(ry*ry);
    int left=hi(x-rx,0),right=lo(x+rx,sw);
    for(int j=top;j<bottom;j++) {
        float h=1.0f-(j-y)*(j-y)*ky;
        for(int i=left;i<right;i++){
            float k=h-(i-x)*(i-x)*kx;
            if(k>0) px(i,j,c,(int)(k*k*a));
        }
    }
}
void oval(float x,float y,float rx,float ry,float thickness,Ink c) {
    float pad=thickness*0.5f+1.0f;
    if (y+ry+pad<off_y||y-ry-pad>=end_y || rx<0.1f || ry<0.1f) return;
    int top=hi(off_y,(int)(y-ry-pad)),bottom=lo(end_y,(int)(y+ry+pad)+1);
    int left=hi(0,(int)(x-rx-pad)),right=lo(sw,(int)(x+rx+pad)+1);
    float ix=1.0f/(rx*rx),iy=1.0f/(ry*ry),m=minf(rx,ry);
    for(int j=top;j<bottom;j++) {
        float d=(j-y)*(j-y)*iy;
        for(int i=left;i<right;i++) {
            float len=sqrtf(d+(i-x)*(i-x)*ix);
            float fade=(thickness>0)?(thickness*0.5f+0.5f-fabsf(len-1)*m):(0.5f+(1-len)*m);
            if (fade>0) px(i,j,c,(int)(255*fade));
        }
    }
}
void disk(float x,float y,float r,Ink c) {oval(x,y,r,r,0,c);}
void stroke(float ax,float ay,float bx,float by,float width,Ink c) {
    float r=width*0.5f+0.5f;
    int top=hi(off_y,(int)(minf(ay,by)-r)),bottom=lo(end_y,(int)(maxf(ay,by)+r)+1);
    if(top>=bottom) return;
    int left=hi(0,(int)(minf(ax,bx)-r)),right=lo(sw,(int)(maxf(ax,bx)+r)+1);
    float vx=bx-ax,vy=by-ay;
    float inv=1/(vx*vx+vy*vy+0.00001f);
    for(int y=top;y<bottom;y++){
        for(int x=left;x<right;x++){
            float dx=x-ax,dy=y-ay;
            float t=minf(1,maxf(0,(dx*vx+dy*vy)*inv));
            dx-=t*vx;dy-=t*vy;
            float dsq=dx*dx+dy*dy;
            if(dsq<r*r) px(x,y,c,(int)((r-sqrtf(dsq))*255));
        }
    }
}
void tri(float ax,float ay,float bx,float by,float cx,float cy,Ink c) {
    int top=hi(off_y,(int)minf(ay,minf(by,cy))-1),bottom=lo(end_y,(int)maxf(ay,maxf(by,cy))+2);
    if (top>=bottom)return;
    int left=hi(0,(int)minf(ax,minf(bx,cx))-1),right=lo(sw,(int)maxf(ax,maxf(bx,cx))+2);
    float sign=((bx-ax)*(cy-ay)-(by-ay)*(cx-ax))>0?1:-1;
    float i1=sign/sqrtf((bx-ax)*(bx-ax)+(by-ay)*(by-ay)+0.00001f);
    float i2=sign/sqrtf((cx-bx)*(cx-bx)+(cy-by)*(cy-by)+0.00001f);
    float i3=sign/sqrtf((ax-cx)*(ax-cx)+(ay-cy)*(ay-cy)+0.00001f);
    for(int j=top;j<bottom;j++)for(int i=left;i<right;i++) {
        float d1=((bx-ax)*(j-ay)-(by-ay)*(i-ax))*i1;
        float d2=((cx-bx)*(j-by)-(cy-by)*(i-bx))*i2;
        float d3=((ax-cx)*(j-cy)-(ay-cy)*(i-cx))*i3;
        float d=minf(d1,minf(d2,d3));
        if (d> -0.5f) px(i,j,c,(int)((d+0.5f)*255));
    }
}
void arc(int x,int y,float r,int start,int stop,float width,Ink c) {
    if (!visible(y-(int)r-3,(int)(r*2)+7))return;
    float a=start*PI_F/180;
    float px0=x+r*sinf(a),py0=y-r*cosf(a);
    int step=r>60?5:10;
    for(int i=start;i<stop;i+=step) {
        a=lo(i+step,stop)*PI_F/180;
        float px1=x+r*sinf(a),py1=y-r*cosf(a);
        stroke(px0,py0,px1,py1,width,c);
        px0=px1;py0=py1;
    }
}
void spark(int x,int y,int r,Ink c) {
    if (!visible(y-r,2*r+1))return;
    tri(x,y-r,x-r*0.25f,y,x+r*0.25f,y,c);
    tri(x,y+r,x-r*0.25f,y,x+r*0.25f,y,c);
    tri(x-r,y,x,y-r*0.25f,x,y+r*0.25f,c);
    tri(x+r,y,x,y-r*0.25f,x,y+r*0.25f,c);
}
void heart(int x,int y,float r,Ink c) {
    if(!visible(y-(int)r-1,2*(int)r+3))return;
    disk(x-r*0.44f,y-r*0.30f,r*0.56f,c);
    disk(x+r*0.44f,y-r*0.30f,r*0.56f,c);
    tri(x-r*0.87f,y+r*0.05f,x+r*0.87f,y+r*0.05f,x,y+r,c);
    tri(x-r*0.85f,y,x+r*0.85f,y,x,y+r*0.65f,c);
}
void scene(void) {
    for (int y=off_y;y<end_y;y++) {
        int a=(y*255)/sh;
        Ink c=mix(HEX(0x071021),HEX(0x0e1c34),a);
        rect(0,y,sw,1,c);
    }
}
void redraw(void) {
    invalidate=true;desk.ui.dirty=true;
}
static uint32_t digest(int count) {
    uint32_t hash=2166136261U;
    for(int i=0;i<count;i+=2) {
        uint32_t pair=band[i]|((uint32_t)band[i+1]<<16);
        hash=(hash^pair)*16777619U;
    }
    return hash;
}
void render(void) {
    static const Ink themes[3][3]={
        {HEX(0x52f7dd),HEX(0x55bfff),HEX(0x143e4d)},
        {HEX(0xcda0ff),HEX(0xff83c7),HEX(0x30294f)},
        {HEX(0xffbf64),HEX(0xff766d),HEX(0x462e2b)}
    };
    sw=desk.ui.width;sh=desk.ui.height;
    const Ink *theme=themes[desk.cfg.theme];
    accent=theme[0];glint=theme[1];tint=theme[2];
    hits_clear();
    for(off_y=0;off_y<sh;off_y+=BAND) {
        end_y=lo(sh,off_y+BAND);
        scene();
        frame_ui();
        int idx=off_y/BAND;
        uint32_t key=digest((end_y-off_y)*sw);
        if (invalidate || key!=signature[idx]) {
            hw_flush(0,off_y,sw,end_y-off_y,band);
            signature[idx]=key;
        }
    }
    invalidate=false;
}
