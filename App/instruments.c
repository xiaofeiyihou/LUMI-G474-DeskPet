#include "widgets.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

static void bearing_dial(int x,int y,int r) {
    Motion *m=&desk.motion;
    if (!visible(y-r-2,2*r+5))return;
    disk(x,y,r,HEX(0x0b1d34));
    glow(x,y,r,r,glint,22);
    oval(x,y,r,r,1,HEX(0x2c466b));
    oval(x,y,r-14,r-14,1.05f,tint);
    oval(x,y,r-34,r-34,.9f,SLATE);
    for(int i=0;i<72;i++){
        float a=i*PI_F/36;
        int h=(i%9==0?9:(i%3?3:6));
        Ink c=(i%18==0?accent:(i%3?HEX(0x41607d):CLOUD));
        stroke(x+(r-4)*sinf(a),y-(r-4)*cosf(a),x+(r-4-h)*sinf(a),y-(r-4-h)*cosf(a),i%9==0?2:1,c);
    }
    int d=r-23;
    label(TITLE,x,y-d,CENTER,RED_INK,"N");label(BODY,x,y+d,CENTER,CLOUD,"S");
    label(BODY,x-d,y,CENTER,CLOUD,"W");label(BODY,x+d,y,CENTER,CLOUD,"E");
    stroke(x-r+32,y,x+r-32,y,1,SLATE);stroke(x,y-r+32,x,y+r-32,1,SLATE);
    if (!m->heading) {
        label(TITLE,x,y,CENTER,MUTED,"--");return;
    }
    /* Fixed rose; the bright pointer shows the bearing of the display's top edge. */
    float a=m->azimuth*PI_F/180.0f,u=sinf(a),v=-cosf(a);
    for(int i=-1;i<=1;i+=2) {
        float tx=x+i*(r-32)*u,ty=y+i*(r-32)*v;
        Ink tip=i==1?RED_INK:glint;
        glow((int)tx,(int)ty,14,14,tip,66);
        tri(tx,ty,x-10*v,y+10*u,x+i*4*u,y+i*4*v,tip);
        tri(tx,ty,x+10*v,y-10*u,x+i*4*u,y+i*4*v,mix(tip,BLACK_INK,80));
    }
    disk(x,y,8,BASE);oval(x,y,7,7,1.5f,accent);disk(x,y,2.8f,WHITE);
    disk(x+u*(r-8),y+v*(r-8),3.5f,RED_INK);
}
static void compass(void) {
    Motion *m=&desk.motion;
    static const char *const wind[]={"北","东北","东","东南","南","西南","西","西北"};
    heading("电子罗盘",false);
    bearing_dial(wide()?82:120,wide()?116:122,wide()?72:78);
    int degree=(int)lroundf(m->azimuth)%360;
    const char *direction=m->heading?wind[((degree*2+45)/90)%8]:"--";
    const char *hint= !m->mag?mag_status():(!m->heading?"请放平并远离磁铁":
        (!m->imu?"平面模式 · 请放平":(!desk.cfg.mag_ok?"首次使用请校准":(desk.cfg.declination10?"已应用方位修正":"磁北参考"))));
    char s[24];
    if (m->heading)snprintf(s,sizeof s,"%03d°",degree);
    else snprintf(s,sizeof s,"---°");
    if (wide()) {
        label(NUM,235,70,CENTER,WHITE,s);
        label(TITLE,235,100,CENTER,accent,direction);
        label(SMALL,235,123,CENTER,CLOUD,hint);
        button(169,144,136,36,m->mag?"磁场校准":"传感器诊断",m->mag?A_MAG:A_PAGE,SENSOR_TEST,true);
    } else {
        label(NUM,19,227,LEFT,WHITE,s);label(TITLE,112,227,CENTER,accent,direction);
        button(145,209,82,36,m->mag?"校准":"诊断",m->mag?A_MAG:A_PAGE,SENSOR_TEST,true);
        label(SMALL,120,259,CENTER,CLOUD,hint);
    }
}
static void bubble(int x,int y,int r,Ink main) {
    if(!visible(y-r-2,2*r+5))return;
    Motion *m=&desk.motion;
    disk(x,y,r,HEX(0x0b1e34));
    glow(x,y,r,r,main,26);
    oval(x,y,r,r,1.3f,HEX(0x345274));
    for (int i=1;i<=3;i++)
        oval(x,y,r*i/4.0f,r*i/4.0f,1,i==1?mix(tint,main,120):HEX(0x254661));
    stroke(x-r+5,y,x+r-5,y,1,HEX(0x38607c));
    stroke(x,y-r+5,x,y+r-5,1,HEX(0x38607c));
    for(int i=0;i<36;i++) {
        float a=i*PI_F/18;
        float u=cosf(a),v=sinf(a);
        int len=i%9==0?10:4;
        stroke(x+(r-3)*u,y+(r-3)*v,x+(r-len-3)*u,y+(r-len-3)*v,i%9==0?2:1,i%9?MUTED:main);
    }
    if(!m->imu){label(TITLE,x,y,CENTER,MUTED,"--");return;}
    float height=sqrtf(m->roll*m->roll+m->pitch*m->pitch);
    float scale=(r-16)/(height>12?height:12.0f);
    int bx=x+(int)lroundf(m->roll*scale),by=y-(int)lroundf(m->pitch*scale);
    glow(bx,by,24,24,main,90);
    disk(bx,by,11,mix(tint,main,80));
    oval(bx,by,10.5f,10.5f,1.8f,main);
    disk(bx,by,7.8f,main);
    disk(bx-2.6f,by-3,2.6f,WHITE);
    oval(x,y,14,14,1.15f,WHITE);
}
static void level(void) {
    Motion *m=&desk.motion;
    heading("水平仪",false);
    bool flat=m->imu && fabsf(m->roll)<0.35f && fabsf(m->pitch)<0.35f && m->up.z>0.9f;
    Ink light=flat?HEX(0x7bffaf):accent;
    bubble(wide()?77:120,wide()?116:99,wide()?67:56,light);
    const char *hint=!m->imu?"未检测到 MPU6050":(flat?"已水平":(m->up.z<0?"请将屏幕朝上":"倾斜角度"));
    int cx=wide()?234:120;
    for(int i=0;i<2;i++) {
        char val[16],buf[28];
        int v=(int)lroundf((i?m->pitch:m->roll)*10);
        number10(val,sizeof val,v);
        snprintf(buf,sizeof buf,"%c   %s%s°",i?'Y':'X',(v>0 && m->imu)?"+":"",m->imu?val:"--");
        label(TITLE,wide()?cx:60+120*i,wide()?52+i*23:170,CENTER,light,buf);
    }
    label(SMALL,cx,wide()?95:188,CENTER,flat?light:CLOUD,hint);
    Barometer *b=&desk.baro;
    char alt[40],press[24];
    if (b->valid) {
        snprintf(alt,sizeof alt,"海拔约 %d m",b->altitude_m);
        snprintf(press,sizeof press,"%d.%d hPa",b->filtered_pa/100,b->filtered_pa/10%10);
    } else {
        snprintf(alt,sizeof alt,"海拔  --");
        snprintf(press,sizeof press,"%s",b->addr?"等待采样":"检测气压计");
    }
    int ax=wide()?157:12,ay=wide()?106:201,aw=wide()?153:216,ah=wide()?43:32;
    area(ax,ay,aw,ah,A_PAGE,b->valid?ALTIMETER:SENSOR_TEST);
    card(ax,ay,aw,ah,9,tint,mix(tint,accent,90));
    if (wide()) {
        label(BODY,cx,119,CENTER,WHITE,alt);label(SMALL,cx,138,CENTER,accent,press);
        button(157,155,74,34,"调平",A_ZERO,0,true);
        button(237,155,73,34,"复位",A_CLEAR_ZERO,0,false);
    } else {
        label(BODY,21,217,LEFT,WHITE,alt);label(SMALL,210,217,RIGHT,accent,press);
        button(12,239,104,32,"设为水平",A_ZERO,0,true);
        button(124,239,104,32,"恢复基准",A_CLEAR_ZERO,0,false);
    }
    int x=ax+aw-7,y=ay+ah/2;
    stroke(x-3,y-3,x,y,1.3f,accent);stroke(x,y,x-3,y+3,1.3f,accent);
}
static void altimeter(void) {
    heading("气压测高",true);
    int mid=sw/2;
    Barometer *b=&desk.baro;
    char buf[84],p[18];
    const char *source=desk.cfg.qnh_pa?"手动校准":(b->reference_pa==101325?"标准气压":"大兴天气");
    if (b->valid) snprintf(buf,sizeof buf,"%d m",b->altitude_m);
    else snprintf(buf,sizeof buf,"-- m");
    int top=wide()?59:79;
    glow(mid,top,100,32,glint,28);
    label(NUM,mid,top,CENTER,accent,buf);
    if (b->valid) snprintf(buf,sizeof buf,"%s   %d.%d hPa   ·   估算海拔",baro_name(),b->filtered_pa/100,b->filtered_pa/10%10);
    else snprintf(buf,sizeof buf,"暂无气压读数");
    label(SMALL,mid,top+(wide()?23:32),CENTER,CLOUD,buf);
    snprintf(p,sizeof p,"%d.%02d",b->reference_pa/100,b->reference_pa%100);
    snprintf(buf,sizeof buf,"%s  ·  海平面 %s hPa",source,p);
    label(SMALL,mid,wide()?101:136,CENTER,MUTED,buf);
    int y=wide()?123:169;
    snprintf(buf,sizeof buf,"当地已知海拔   %d m",desk.ui.target_m);
    label(BODY,mid,y,CENTER,WHITE,buf);
    int space=(sw-16)/4;
    static const char *const labels[]={"-10","-1","+1","+10"};
    static const int steps[]={-10,-1,1,10};
    for (int i=0;i<4;i++) button(10+i*space,wide()?139:190,space-4,37,labels[i],A_ALT_ADJUST,steps[i],false);
    if (!wide()) label(SMALL,mid,249,CENTER,MUTED,"气压随天气变化，读数仅供参考");
    button(10,sh-46,mid-14,36,"自动基准",A_ALT_AUTO,0,false);
    button(mid+4,sh-46,mid-14,36,"按此校准",A_ALT_SET,0,true);
}
static void calibration(void) {
    Motion *m=&desk.motion;
    heading("磁场校准",true);
    int y=wide()?54:65;
    label(BODY,sw/2,y,CENTER,WHITE,"远离金属，绕三个轴缓慢转动");
    label(SMALL,sw/2,y+21,CENTER,MUTED,"让三个方向的进度条都变亮");
    int cy=wide()?101:125;
    for(int i=0;i<3;i++) {
        int delta=m->samples?m->hi[i]-m->lo[i]:0;
        int y0=cy+i*(wide()?23:33);
        char s[16];snprintf(s,sizeof s,"%c",'X'+i);
        label(TITLE,23,y0,CENTER,CLOUD,s);
        int w=sw-100;
        pill(43,y0-4,w,8,4,SLATE);
        pill(43,y0-4,limit(delta*w/1300,0,w),8,4,delta>=400?accent:PEACH);
        snprintf(s,sizeof s,"%d",delta);label(SMALL,sw-13,y0,RIGHT,CLOUD,s);
    }
    char s[56];
    snprintf(s,sizeof s,"剩余 %d 秒   ·   已采样 %u 次",limit(30-(int)(elapsed(m->cal_start)/1000),0,30),m->samples);
    label(SMALL,sw/2,wide()?174:238,CENTER,accent,s);
    button(12,sh-47,sw/2-16,36,"取消",A_BACK,0,false);
    button(sw/2+4,sh-47,sw/2-16,36,"完成校准",A_MAG_END,0,true);
}
void instruments(Page p) {
    if (p==COMPASS) compass();
    else if (p==LEVEL)level();
    else if (p==ALTIMETER)altimeter();
    else calibration();
}
