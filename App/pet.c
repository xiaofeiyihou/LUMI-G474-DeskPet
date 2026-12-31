#include "gfx.h"
#include "controls.h"
#include <math.h>
#include "shell_rom.h"

static void eye(int x,int y,int side,Expression action,bool blink) {
    Ink light=mix(accent,WHITE,90);
    glow(x,y,19,18,accent,64);
    glow(x,y,11,14,accent,80);
    if (action==HAPPY || action==FEED) {
        stroke(x-7,y+2,x-3,y-3,3.4f,accent);
        stroke(x-3,y-3,x+3,y-3,3.4f,light);
        stroke(x+3,y-3,x+7,y+2,3.4f,accent);
    } else if (action==SLEEPY || blink) {
        stroke(x-7,y,x-3,y+2,2.7f,accent);
        stroke(x-3,y+2,x+3,y+2,2.7f,accent);
        stroke(x+3,y+2,x+7,y,2.7f,accent);
    } else if (action==WOW) {
        disk(x,y,9,accent);disk(x,y,5,BLACK_INK);disk(x-2,y-3,2,WHITE);
    } else {
        stroke(x,y-5,x,y+5,10.5f,accent);
        stroke(x,y-5,x,y+2,7,light);
        disk(x-1.4f,y-5,2.3f,WHITE);
        px(x+5*side,y,WHITE,110);
    }
}
void bot(int x,int y,int look_x,int look_y,Expression state) {
    int bx=x-BOT_W/2,by=y;
    for(int j=off_y;j<end_y;j++) {
        int sy=j-by;
        if ((unsigned)sy>=BOT_H)continue;
        int shift=(sy<90)?0:((sy-90)*look_x)/24;
        for(int i=0;i<BOT_W;i++) {
            Ink c=shell[sy*BOT_W+i];
            if (!c) continue;
            if (desk.cfg.theme && (c>>11)<15 && ((c>>5)&63)>39 && (c&31)>22)
                c=mix(c,accent,206);
            px(bx+i-shift,j,c,255);
        }
    }
    int cx=x+look_x,cy=y+55+look_y;
    unsigned phase=desk.ms%4830U;
    bool blink=phase<125 || (phase>2980 && phase<3070);
    for(int s=-1;s<=1;s+=2) {
        eye(cx+s*23,cy,s,state,blink);
        int cheek=cx+31*s;
        glow(cheek,cy+11,11,5,RED_INK,100);
        for(int j=-1;j<=1;j++) stroke(cheek+j*3-0.5f,cy+12,cheek+j*3+0.5f,cy+10,1.45f,HEX(0xff93b5));
    }
    int my=cy+8;
    if (state==WOW) oval(cx,my,3.5f,4,2,accent);
    else if (state==FEED) {
        disk(cx,my,4.3f,accent);disk(cx,my-1,3,BLACK_INK);
        oval(cx,my+2,2.5f,1.3f,0,RED_INK);
    } else if (state==SLEEPY) stroke(cx-3,my,cx+3,my,1.7f,accent);
    else {
        for(int s=-1;s<=1;s+=2) {
            stroke(cx,my-1,cx+s*2.7f,my+1.5f,2.1f,accent);
            stroke(cx+s*2.7f,my+1.5f,cx+s*5.4f,my+1.5f,2.1f,accent);
            stroke(cx+s*5.4f,my+1.5f,cx+s*7.4f,my-1,2.1f,accent);
        }
    }
    glow(x-look_x/2,y+106,11,11,accent,54+(int)(42*sinf(desk.ms*0.0042f)));
    if (state==SLEEPY) {
        label(TITLE,x+60,y+11,CENTER,accent,"Z");
        label(SMALL,x+70,y-2,CENTER,CLOUD,"z");
    } else if (state==HAPPY || state==FEED) {
        for(int k=0;k<3;k++){
            unsigned t=(desk.ms+(unsigned)k*460U)%1500;
            int px0=x+(k==1?-65:62)+(int)(6*sinf(t*.005f+k));
            int py0=y+42-(int)(t/36);
            heart(px0,py0,k==2?3.2f:5.1f,k==2?WHITE:HEX(0xff84ad));
        }
    } else if(state==WOW) {
        label(NUM,x+65,y+17,CENTER,PEACH,"!");
    }
}
