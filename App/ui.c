#include "widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void area(int x,int y,int w,int h,Action a,int arg) {
    if (!off_y) hit(x,y,w,h,a,arg);
}
static bool pressed(int x,int y,int w,int h) {
    Ui *u=&desk.ui;
    return u->down&&!u->dragged&&u->press.x>=x&&u->press.x<x+w&&u->press.y>=y&&u->press.y<y+h;
}
void button(int x,int y,int w,int h,const char *s,Action a,int arg,bool primary) {
    area(x,y,w,h,a,arg);
    if (!visible(y,h))return;
    Ink fill=primary?accent:HEX(0x152a45);
    if (pressed(x,y,w,h)) fill=mix(fill,WHITE,55);
    card(x,y,w,h,8,fill,primary?accent:HEX(0x294765));
    Face f=text_width(BODY,s)>w-6?SMALL:BODY;
    label(f,x+w/2,y+(h+1)/2,CENTER,primary?BLACK_INK:WHITE,s);
}
void time_string(char s[6]) {
    if (!desk.clock_valid) {strcpy(s,"--:--");return;}
    int hh=desk.clock.hour,mm=desk.clock.minute;
    s[0]=(char)(hh/10+'0');s[1]=(char)(hh%10+'0');s[2]=':';
    s[3]=(char)(mm/10+'0');s[4]=(char)(mm%10+'0');s[5]=0;
}
void number10(char *buf,size_t size,int v) {
    snprintf(buf,size,"%s%d.%d",v<0?"-":"",abs(v)/10,abs(v)%10);
}
void wifi_icon(int x,int y,int strength,Ink c) {
    if (!visible(y-10,20))return;
    for(int i=0;i<3;i++)
        arc(x,y+6,5.0f+i*4,-46,46,1.75f,i<strength?c:mix(BASE,c,85));
    disk(x,y+5.8f,1.55f,c);
    if (!strength) stroke(x-6,y-7,x+6,y+6,1.5f,c);
}
static void mini_cat(int x,int y,Ink c) {
    stroke(x-8,y-1,x-7,y-8,1.8f,c);stroke(x-7,y-8,x-3,y-5,1.8f,c);
    stroke(x-3,y-5,x+3,y-5,1.8f,c);stroke(x+3,y-5,x+7,y-8,1.8f,c);
    stroke(x+7,y-8,x+8,y,1.8f,c);
    stroke(x-8,y-1,x-8,y+3,1.8f,c);stroke(x+8,y,x+8,y+3,1.8f,c);
    stroke(x-8,y+3,x-5,y+6,1.8f,c);stroke(x+8,y+3,x+5,y+6,1.8f,c);
    stroke(x-5,y+6,x+5,y+6,1.8f,c);
    stroke(x-3,y,x-3,y+1.5f,1.9f,c);stroke(x+3,y,x+3,y+1.5f,1.9f,c);
}
static void symbol(int x,int y,Page p,Ink c) {
    switch(p) {
    case HOME:mini_cat(x,y,c);break;
    case COMPASS:
        oval(x,y,8.6f,8.6f,1.6f,c);
        tri(x+4.8f,y-5,x+1.5f,y+1.5f,x-1.5f,y-1.5f,c);
        tri(x-4.8f,y+5,x+1.5f,y+1.5f,x-1.5f,y-1.5f,c);
        break;
    case LEVEL:
        oval(x,y,7.7f,7.7f,1.6f,c);disk(x,y,2.35f,c);
        for(int d=-1;d<=1;d+=2){
            stroke(x+d*10,y,x+d*6,y,1.5f,c);stroke(x,y+d*10,x,y+d*6,1.5f,c);
        }break;
    case WIFI:wifi_icon(x,y,3,c);break;
    case SYSTEM:
        for(int i=-1;i<=1;i++) {
            int xx=x+(i?3:-3);
            stroke(x-8,y+i*6,x+8,y+i*6,1.45f,c);
            disk(xx,y+i*6,2.7f,c);disk(xx,y+i*6,1.15f,BASE);
        }break;
    default:break;
    }
}
static void nav(Page current) {
    static const char *const titles[]={"伙伴","罗盘","水平","网络","设置"};
    int y=sh-NAV_H,w=sw/5;
    for(int i=0;i<5;i++) area(w*i,y,w,NAV_H,A_PAGE,i);
    if (!visible(y,NAV_H))return;
    rect(0,y,sw,NAV_H,HEX(0x091426));rect(0,y,sw,1,SLATE);
    for(int i=0;i<5;i++){
        int x=w*i+w/2;
        bool selected=current==(Page)i;
        Ink c=selected?accent:HEX(0x889fbd);
        if(selected) {
            glow(x,y+3,w,40,accent,34);
            pill(x-11,y,22,2,1,accent);
        }
        symbol(x,y+15,(Page)i,c);
        label(SMALL,x,y+33,CENTER,c,titles[i]);
    }
}
void heading(const char *title,bool back) {
    if(back)area(0,0,44,39,A_BACK,0);
    if (!visible(0,40)) return;
    if(back) {
        stroke(23,11,16,18,2,accent);
        stroke(16,18,23,25,2,accent);
    } else symbol(21,18,desk.ui.page,accent);
    label(TITLE,39,18,LEFT,WHITE,title);
    char buf[6];time_string(buf);
    label(BODY,sw-36,18,RIGHT,CLOUD,buf);
    wifi_icon(sw-19,18,desk.net.online||desk.net.status==N_AP?3:0,desk.net.online||desk.net.status==N_AP?accent:MUTED);
    rect(12,36,sw-24,1,SLATE);
}
static void notification(void) {
    const char *s=desk.ui.notice;
    if(!*s)return;
    int width=text_width(BODY,s)+20;
    int y=sh-(is_main(desk.ui.page)?NAV_H+40:82);
    if (desk.ui.page==KEYBOARD)y=30;
    if (!visible(y,34))return;
    int w=limit(width,96,sw-10);
    int x=(sw-w)/2;
    card(x,y,w,34,10,HEX(0x163c50),accent);
    label(width>w?SMALL:BODY,sw/2,y+17,CENTER,WHITE,s);
}
void frame_ui(void) {
    Page page=desk.ui.page;
    switch(page) {
    case HOME:case WEATHER:dashboard(page);break;
    case COMPASS:case LEVEL:case CAL_MAG:case ALTIMETER:instruments(page);break;
    default:panels(page);break;
    }
    if (is_main(page)) nav(page);
    notification();
}
