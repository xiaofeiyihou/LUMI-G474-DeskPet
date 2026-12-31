#ifndef LUMI_WIDGETS_H
#define LUMI_WIDGETS_H
#include "gfx.h"
#include "controls.h"
#define NAV_H 44
void area(int x,int y,int w,int h,Action a,int arg);
void button(int x,int y,int w,int h,const char *label_text,Action a,int arg,bool primary);
void heading(const char *title,bool back);
void wifi_icon(int x,int y,int strength,Ink c);
void weather_icon(int x,int y,int code,bool day);
void dashboard(Page p);
void instruments(Page p);
void panels(Page p);
void number10(char *buf,size_t size,int v);
void time_string(char s[6]);
#endif
