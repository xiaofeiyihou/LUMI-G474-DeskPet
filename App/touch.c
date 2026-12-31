#include "desk.h"
#include <math.h>
#include <stdlib.h>

/* Work in native portrait coordinates. With MV set the LCD column and row
   exchange roles. These two maps are inverses for all four rotations. */
Point map_point(int rot, int x,int y) {
    switch(rot&3) {
    case 1:return (Point){y,239-x};
    case 2:return (Point){239-x,319-y};
    case 3:return (Point){319-y,x};
    default:return (Point){x,y};
    }
}
Point native_point(int rot,int x,int y) {
    switch(rot&3) {
    case 1:return (Point){239-y,x};
    case 2:return (Point){239-x,319-y};
    case 3:return (Point){y,319-x};
    default:return (Point){x,y};
    }
}

Point target_point(int i) {
    static const Point targets[]={{23,27},{216,27},{216,292},{23,292},{120,160}};
    return targets[limit(i,0,4)];
}
static Point corrected(const float a[6],Point raw) {
    return (Point){(int)lroundf(a[0]*raw.x+a[1]*raw.y+a[2]),
                   (int)lroundf(a[3]*raw.x+a[4]*raw.y+a[5])};
}
static bool near(Point p,Point ref) {
    int dx=p.x-ref.x,dy=p.y-ref.y;
    return dx*dx+dy*dy<=14*14;
}
bool solve_touch(const Point p[4],float out[6]) {
    float ox=0,oy=0;
    for(int i=0;i<4;i++){ox+=p[i].x*0.25f;oy+=p[i].y*0.25f;}
    float hx=(p[1].x+p[2].x-p[0].x-p[3].x)*0.5f;
    float hy=(p[1].y+p[2].y-p[0].y-p[3].y)*0.5f;
    float vx=(p[2].x+p[3].x-p[0].x-p[1].x)*0.5f;
    float vy=(p[2].y+p[3].y-p[0].y-p[1].y)*0.5f;
    float det=hx*vy-hy*vx;
    if (fabsf(det)<1150000) return false;
    out[0]=193.0f*vy/det;
    out[1]=-193.0f*vx/det;
    out[2]=119.5f-out[0]*ox-out[1]*oy;
    out[3]=-265.0f*hy/det;
    out[4]=265.0f*hx/det;
    out[5]=159.5f-out[3]*ox-out[4]*oy;
    for(int i=0;i<4;i++) if (!near(corrected(out,p[i]),target_point(i))) return false;
    return true;
}

void desk_raw(bool down,int x,int y) {
    static bool latch, ignore;
    static Point start;
    static uint32_t since;
    Ui *u=&desk.ui;
    if (u->page==CAL_TOUCH) {
        if (!down) {latch=false;ignore=false;return;}
        if (ignore) return;
        if (!latch) {latch=true;since=desk.ms;start=(Point){x,y};return;}
        if (elapsed(since)<45) return;
        if (abs(x-start.x)>90 || abs(y-start.y)>90) {latch=false;return;}
        ignore=true;
        u->dirty=true;
        Point raw={(x+start.x)/2,(y+start.y)/2};
        if (u->cal_index<4) {
            u->cal_raw[u->cal_index++]=raw;
            return;
        }
        Config cfg=desk.cfg;
        if (solve_touch(u->cal_raw,cfg.touch) && near(corrected(cfg.touch,raw),target_point(4))) {
            cfg.touch_ok=1;
            if (save_config(&cfg)) {
                go(HOME);
                notice("触摸校准完成");
                return;
            }
            notice("保存失败，请重试");
        } else notice("点位偏差过大，请重试");
        u->cal_index=0;
        return;
    }
    if (!down) {latch=ignore=false;desk_point(false,0,0);return;}
    if (ignore) return;
    if (!desk.cfg.touch_ok) {
        go(CAL_TOUCH);
        ignore=true;
        return;
    }
    Point p=corrected(desk.cfg.touch,(Point){x,y});
    p=map_point(u->rot,limit(p.x,0,239),limit(p.y,0,319));
    desk_point(true,p.x,p.y);
}
