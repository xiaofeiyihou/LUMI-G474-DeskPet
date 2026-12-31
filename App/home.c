#include "widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const days[]={"星期日","星期一","星期二","星期三","星期四","星期五","星期六"};
static void brand(void) {
    area(0,0,sw-85,30,A_PAGE,SYSTEM);
    area(sw-83,0,50,30,A_FEED,0);
    area(sw-33,0,33,30,A_PAGE,WIFI);
    if (!visible(0,32))return;
    int x=20,y=16;
    tri(x-9,y,x,y-8,x,y-3,accent);tri(x-9,y,x,y+8,x,y+3,accent);
    tri(x+9,y,x,y-8,x,y-3,glint);tri(x+9,y,x,y+8,x,y+3,glint);
    disk(x,y,1.5f,WHITE);
    crop_text(TITLE,35,16,sw-126,WHITE,desk.cfg.name);
    heart(sw-69,16,5.7f,HEX(0xff81ac));
    char s[8];snprintf(s,sizeof s,"%d",desk.ui.affinity);
    label(SMALL,sw-59,16,LEFT,CLOUD,s);
    rect(sw-34,11,1,11,SLATE);
    wifi_icon(sw-18,16,desk.net.online?3:0,desk.net.online?accent:MUTED);
}

static void clock_face(int cx,int cy,bool compact) {
    Date *d=&desk.clock;
    char time[6],date[52],sec[8];
    time_string(time);
    if (desk.clock_valid) {
        snprintf(sec,sizeof sec,"%02d",d->second);
        snprintf(date,sizeof date,"%02d月%02d日   %s",d->month,d->day,days[weekday(d)]);
    } else {
        strcpy(sec,"--");strcpy(date,"点击校时  ·  北京时间");
    }
    int width=text_width(HERO,time);
    int x=cx-(width+(compact?0:34))/2;
    label(HERO,x,cy,LEFT,WHITE,time);
    if (!compact) {
        label(NUM,x+width+6,cy+10,LEFT,accent,sec);
        pill(x+width+6,cy-14,27,3,1,tint);
        if (desk.clock_valid) pill(x+width+6,cy-14,d->second*27/59,3,1,accent);
    }
    label(BODY,cx,cy+33,CENTER,CLOUD,date);
}
static void orbit(int x,int y) {
    float t=(desk.ms%90000)*0.001f;
    int rise=(int)lroundf(2.55f*sinf(t*2.3f));
    Expression state=expression();
    if (state==HAPPY) rise-=(int)(2+2*sinf(t*12));
    if (state==SLEEPY) rise+=2;
    int look_x=0,look_y=0;
    if (desk.motion.imu) {
        look_x=limit((int)(desk.motion.roll/8),-4,4);
        look_y=limit((int)(-desk.motion.pitch/20),-3,3);
    }
    if (desk.ui.down && (desk.ui.press.y>=y) && abs(desk.ui.press.x-x)<78) {
        look_x=limit((desk.ui.last.x-x)/10,-5,5);
        look_y=limit((desk.ui.last.y-y-55)/12,-4,4);
    }
    if (!visible(y-10,154))return;
    glow(x,y+61,wide()?83:121,76,glint,43);
    glow(x-31,y+61,72,66,accent,23);
    int floor=y+123;
    glow(x,floor,72,9,accent,52);
    oval(x,floor,55,6.6f,1,HEX(0x26658a));
    oval(x,floor,46,4.0f,0.7f,mix(tint,accent,128));
    for(int i=0;i<2;i++) {
        float a=t*1.9f+i*PI_F;
        disk(x+55*cosf(a),floor+6.6f*sinf(a),1.45f,accent);
    }
    if (!wide()) {
        oval(x,y+66,101,22,0.75f,HEX(0x203e62));
        for(int k=0;k<6;k++){
            float a=t*.34f+k*1.0472f;
            disk(x+101*cosf(a),y+66+22*sinf(a),k&1?1.35f:2.25f,k&1?MUTED:glint);
        }
        for(int i=0;i<17;i++) {
            int dx=(i&1?1:-1)*(62+((i*23)%49)),dy=(i*53)%125;
            px(x+dx,y+dy,MUTED,210);
        }
        spark(x-80,y+31,5,accent);spark(x+85,y+96,4,WHITE);
        spark(x+78,y+10,3,glint);spark(x-67,y+109,3,WHITE);
    } else {
        spark(x-61,y+11,4,glint);spark(x+57,y+118,3,accent);
    }
    bot(x,y+rise,look_x,look_y,state);
}

void weather_icon(int x,int y,int code,bool day) {
    if(!visible(y-16,34))return;
    if (code<0) {
        oval(x,y,9,9,1.6f,MUTED);stroke(x,y-5,x,y,1.5f,CLOUD);
        stroke(x,y,x+4,y+2,1.5f,CLOUD);return;
    }
    if (code<=2) {
        int sx=x+(code?4:0),sy=y-(code?4:0);
        if (day) {
            glow(sx,sy,14,14,PEACH,67);
            disk(sx,sy,5.5f,PEACH);
            for(int i=0;i<8;i++) {
                float a=i*PI_F/4;
                stroke(sx+cosf(a)*8,sy+sinf(a)*8,sx+cosf(a)*10,sy+sinf(a)*10,1.4f,PEACH);
            }
        } else {
            disk(sx,sy,8.3f,PEACH);disk(sx+3,sy-3,7,HEX(0x132944));
            spark(sx+5,sy-3,3,WHITE);
        }
        if(!code)return;
    }
    int cy=y+(code<3?4:-2);
    disk(x-6,cy+1,4.3f,CLOUD);disk(x-1,cy-1,6.4f,WHITE);
    disk(x+6,cy+1,4.5f,CLOUD);pill(x-9,cy,18,6,3,CLOUD);
    if (code>=95) {
        tri(x,cy+3,x+5,cy+3,x-3,cy+10,PEACH);
        tri(x+3,cy+7,x-2,cy+7,x-2,cy+15,PEACH);
    } else if ((code>=71 && code<=77)||code==85||code==86) {
        for(int i=-1;i<=1;i++)spark(x+i*6,cy+10+(i==0?2:0),2,WHITE);
    } else if(code>=51) {
        for(int i=-1;i<=1;i++)stroke(x+i*6,cy+8,x+i*6-2,cy+12,2,glint);
    } else if(code>=45) {
        pill(x-8,cy+8,16,1,0,CLOUD);pill(x-6,cy+11,12,1,0,CLOUD);
    }
}

static const char *weather_state(void) {
    if(!desk.net.online) return desk.weather.valid?"离线缓存":"连接网络查看";
    switch(desk.net.wx) {
    case W_BUSY:return "正在更新";
    case W_CONN:return "连接失败";
    case W_FORMAT:return "数据异常";
    case W_OLD:return "数据已过期";
    default:return desk.weather.valid?weather_text(desk.weather.code):"等待更新";
    }
}
static void weather_strip(int x,int y,int w,int h) {
    area(x,y,w,h,A_PAGE,WEATHER);
    if(!visible(y,h))return;
    Weather *v=&desk.weather;
    char val[12];
    if (v->valid)snprintf(val,sizeof val,"%d°",(int)lroundf(v->temp10/10.0f));
    else strcpy(val,"--°");
    int cy=y+h/2;
    card(x,y,w,h,12,HEX(0x11253e),HEX(0x234362));
    Ink status=v->valid && desk.net.wx!=W_OK?PEACH:CLOUD;
    if (wide()) {
        weather_icon(x+19,cy,v->valid?v->code:-1,v->day);
        label(SMALL,x+36,cy-9,LEFT,WHITE,"北京·大兴");
        label(SMALL,x+36,cy+10,LEFT,status,weather_state());
        int tw=text_width(SMALL,weather_state()),city=text_width(SMALL,"北京·大兴");
        int room=w-44-(tw>city?tw:city);
        label(text_width(NUM,val)>room?TITLE:NUM,x+w-8,cy,RIGHT,accent,val);
    }else{
        weather_icon(x+21,cy,v->valid?v->code:-1,v->day);
        label(BODY,x+41,cy-8,LEFT,WHITE,"北京·大兴");
        label(SMALL,x+41,cy+8,LEFT,status,weather_state());
        label(NUM,x+w-25,cy,RIGHT,accent,val);
        stroke(x+w-15,cy-4,x+w-11,cy,1.5f,MUTED);stroke(x+w-11,cy,x+w-15,cy+4,1.5f,MUTED);
    }
}
static void main_screen(void) {
    brand();
    if(!wide()) {
        area(10,30,220,65,A_PAGE,CLOCK_EDIT);
        area(18,96,204,132,A_PET,0);
        if (visible(26,74))clock_face(120,53,false);
        orbit(120,96);
        weather_strip(12,231,216,39);
    } else {
        area(4,34,155,86,A_PAGE,CLOCK_EDIT);
        area(160,31,160,158,A_PET,0);
        if(visible(33,91))clock_face(84,67,true);
        orbit(237,43);
        weather_strip(10,132,151,50);
    }
}
static void details(void) {
    heading("北京 · 大兴",true);
    Weather *w=&desk.weather;
    char temp[20],num[16],meta[64];
    int mid=sw/2;
    int y=wide()?68:91;
    if(w->valid) {
        number10(num,sizeof num,w->temp10);
        snprintf(temp,sizeof temp,"%s°",num);
        snprintf(meta,sizeof meta,"数据时间 %02d:%02d    %d 分钟前获取",w->at.hour,w->at.minute,weather_age());
    } else {
        strcpy(temp,"--°");strcpy(meta,"数据来自 Open-Meteo");
    }
    glow(mid,y,110,42,glint,24);
    int tw=text_width(HERO,temp),tx=mid-tw/2;
    weather_icon(tx-17,y,w->valid?w->code:-1,w->day);
    label(HERO,tx+5,y,LEFT,WHITE,temp);
    int by=wide()?102:136;
    const char *what=w->valid?weather_text(w->code):"当前天气";
    if (w->valid && desk.net.wx==W_OK && desk.net.online) {
        label(TITLE,mid,by,CENTER,accent,what);
    } else {
        char state[64];
        snprintf(state,sizeof state,"%s  ·  %s",what,weather_state());
        label(BODY,mid,by,CENTER,PEACH,state);
    }
    int ry=wide()?132:178;
    for(int i=0;i<2;i++){
        int x=12+i*(mid-7),ww=mid-17;
        card(x,ry-17,ww,35,9,BASE,SLATE);
        char s[36];
        if (!i) {
            if (w->valid) snprintf(s,sizeof s,"湿度  %d%%",w->humidity);
            else strcpy(s,"湿度  --");
        } else {
            if(w->valid) {number10(num,sizeof num,w->wind10);snprintf(s,sizeof s,"风速 %s m/s",num);}
            else strcpy(s,"风速  --");
        }
        label(SMALL,x+ww/2,ry,CENTER,WHITE,s);
    }
    label(SMALL,mid,wide()?164:215,CENTER,CLOUD,meta);
    if(w->valid)label(SMALL,mid,wide()?181:236,CENTER,MUTED,"Open-Meteo  ·  北京时间");
    if (!wide())label(SMALL,mid,253,CENTER,MUTED,"温度 °C  /  相对湿度  /  10 米风速");
    button(12,sh-46,mid-17,35,"无线网络",A_PAGE,WIFI,false);
    button(mid+5,sh-46,mid-17,35,"刷新天气",A_WEATHER,0,true);
}
void dashboard(Page p) {
    if (p==HOME) main_screen();else details();
}
