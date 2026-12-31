#ifndef LUMI_GFX_H
#define LUMI_GFX_H
#include "desk.h"

typedef uint16_t Ink;
#define RGB(r,g,b) ((Ink)((((r)&248)<<8)|(((g)&252)<<3)|((b)>>3)))
#define HEX(c) RGB(((c)>>16)&255,((c)>>8)&255,(c)&255)
#define WHITE HEX(0xeff8ff)
#define CLOUD HEX(0xadc5de)
#define MUTED HEX(0x809bb9)
#define SLATE HEX(0x1b324f)
#define BASE HEX(0x081426)
#define BLACK_INK HEX(0x040c1b)
#define RED_INK HEX(0xff637f)
#define PEACH HEX(0xffc272)
#define BAND 16
#define PI_F 3.14159265f
typedef enum {SMALL,BODY,TITLE,NUM,HERO} Face;
typedef enum {LEFT,CENTER,RIGHT} Align;
extern int off_y,end_y,sw,sh;
extern Ink accent,glint,tint;
extern Ink band[BAND*320];
static inline bool visible(int y,int h){return y<end_y && y+h>off_y;}
static inline Ink mix(Ink from,Ink to,int level) {
    if (level<=0) return from;
    if (level>=248) return to;
    uint32_t a=(from|((uint32_t)from<<16))&0x07e0f81fU;
    uint32_t b=(to|((uint32_t)to<<16))&0x07e0f81fU;
    uint32_t t=(a+(((b-a)*(uint32_t)((level+4)>>3))>>5))&0x07e0f81fU;
    return (Ink)(t|(t>>16));
}
static inline void px(int x,int y,Ink c,int a) {
    if ((unsigned)x>=(unsigned)sw || y<off_y || y>=end_y || a<=0) return;
    Ink *p=band+(y-off_y)*sw+x;
    *p=mix(*p,c,a);
}
void rect(int x,int y,int w,int h,Ink c);
void pill(int x,int y,int w,int h,int radius,Ink c);
void card(int x,int y,int w,int h,int r,Ink fill,Ink border);
void glow(int x,int y,int rx,int ry,Ink c,int a);
void oval(float x,float y,float rx,float ry,float thickness,Ink c);
void disk(float x,float y,float r,Ink c);
void stroke(float ax,float ay,float bx,float by,float width,Ink c);
void tri(float x1,float y1,float x2,float y2,float x3,float y3,Ink c);
void arc(int x,int y,float r,int start,int stop,float width,Ink c);
void spark(int x,int y,int r,Ink c);
void heart(int x,int y,float r,Ink c);
void scene(void);
void label(Face font,int x,int y,Align align,Ink c,const char *s);
void crop_text(Face font,int x,int y,int max_w,Ink c,const char *s);
int text_width(Face font,const char *s);
void bot(int x,int y,int look_x,int look_y,Expression state);
void frame_ui(void);

#endif
