#include "gfx.h"
#include <string.h>

typedef struct {
    uint32_t offset;
    uint16_t code;
    int8_t advance,left,top,width,height;
} Glyph;
#include "font_data.h"

typedef struct {const Glyph *g;const uint8_t *pix;int count;} Alphabet;
#define ALPHABET(i) {metrics##i,pixels##i,(int)COUNT(metrics##i)}
static const Alphabet faces[]={
    ALPHABET(0),ALPHABET(1),ALPHABET(2),ALPHABET(3),ALPHABET(4)
};

static unsigned decode(const char **s) {
    const unsigned char *p=(const unsigned char*)*s;
    unsigned c=*p++;
    if(c<128) {*s=(const char*)p;return c;}
    unsigned need=c>=0xF0?3:(c>=0xE0?2:(c>=0xC2?1:0));
    if (!need || c>=0xF5) {*s=(const char*)p;return '?';}
    c&=127U>>(1+need);
    while (need--) {
        if ((*p&0xC0)!=0x80) {*s=(const char*)p;return '?';}
        c=(c<<6)|(*p++&63);
    }
    *s=(const char*)p;
    return c>65535 || c<128?'?':c;
}
static const Glyph *lookup(const Alphabet *a,unsigned code) {
    int l=0,r=a->count-1;
    while(l<=r) {
        int i=(l+r)>>1;
        if(a->g[i].code==code)return a->g+i;
        if(a->g[i].code<code)l=i+1;
        else r=i-1;
    }
    return NULL;
}
static int cjk_index(unsigned code) {
    int l=0,r=(int)COUNT(cjk_codes)-1;
    while(l<=r) {
        int i=(l+r)>>1;
        if(cjk_codes[i]==code)return i;
        if(cjk_codes[i]<code)l=i+1;
        else r=i-1;
    }
    return -1;
}
static void cjk_draw(int x,int y,int index,Ink c) {
    const uint8_t *p=cjk_ink+index*22;
    for(int j=0;j<13;j++) {
        if (!visible(y+j-6,1))continue;
        for(int i=0;i<13;i++) {
            int k=j*13+i;
            if (p[k>>3]&(128>>(k&7))) px(x+i,y+j-6,c,255);
        }
    }
}
static int glyph(Face f,unsigned code,int x,int y,Ink c,bool draw) {
    const Alphabet *a=&faces[f];
    const Glyph *g=lookup(a,code);
    if (!g) {
        int i=cjk_index(code);
        if (i>=0) {if(draw)cjk_draw(x,y,i,c);return 14;}
        a=&faces[BODY];g=lookup(a,'?');
        if (!g)return 7;
    }
    int h=g->height,w=g->width;
    if (!draw || !w || !visible(y+g->top,h))return g->advance;
    const uint8_t *d=a->pix+g->offset;
    for(int j=0;j<h;j++) {
        int yy=y+j+g->top;
        if(yy<off_y || yy>=end_y) continue;
        for(int i=0;i<w;i++) {
            int k=j*w+i;
            int alpha=(k&1)?(d[k>>1]&15):(d[k>>1]>>4);
            if(alpha)px(x+i+g->left,yy,c,alpha*17);
        }
    }
    return g->advance;
}
int text_width(Face f,const char *s) {
    int width=0;
    while(*s) width+=glyph(f,decode(&s),0,0,0,false);
    return width;
}
void label(Face f,int x,int y,Align align,Ink c,const char *s) {
    int pad=f==HERO?30:(f==NUM?18:13);
    if(!visible(y-pad,pad*2+1))return;
    if(align!=LEFT)x-=text_width(f,s)/(align==CENTER?2:1);
    while(*s && x<sw) x+=glyph(f,decode(&s),x,y,c,true);
}
void crop_text(Face f,int x,int y,int max_w,Ink c,const char *s) {
    if (!visible(y-13,27)) return;
    int width=text_width(f,s);
    if(width<=max_w){label(f,x,y,LEFT,c,s);return;}
    int stop=x+max_w-text_width(f,"...");
    while(*s) {
        unsigned ch=decode(&s);
        int advance=glyph(f,ch,0,0,0,false);
        if(x+advance>stop)break;
        glyph(f,ch,x,y,c,true);x+=advance;
    }
    label(f,x,y,LEFT,c,"...");
}
