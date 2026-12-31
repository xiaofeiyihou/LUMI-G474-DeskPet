/* ST-12 H3: FMC bank 1, 16-bit data, D/C on A16. The panel stays in native
 * portrait mode. Streaming each band in physical row order also handles a
 * quarter turn without allocating a second image or changing touch calibration. */
#include "main.h"
#include "fmc.h"
#include <stdio.h>

#define LCD_CMD  (*(volatile uint16_t*)0x60000000UL)
#define LCD_DATA (*(volatile uint16_t*)0x60020000UL)
#ifndef PANEL_FORCE
#define PANEL_FORCE 0  /* 0 = detect, 1 = ILI9341, 2 = ST7789V */
#endif
#ifndef PANEL_INVERT
#define PANEL_INVERT 0
#endif
#ifndef PANEL_SWAP_RB
#define PANEL_SWAP_RB 0
#endif

static bool ili,known;
static int rotation;
static void write_one(uint16_t cmd,uint16_t value) {
    LCD_CMD=cmd;LCD_DATA=value;
}
static uint32_t identify(uint16_t cmd) {
    LCD_CMD=cmd;
    __DSB();
    delay_us(30);
    (void)LCD_DATA;
    uint32_t id=0;
    for(unsigned i=0;i<3;i++) id=(id<<8)|(LCD_DATA&255);
    return id;
}
static void sequence(const uint8_t *s) {
    while (*s) {
        LCD_CMD=*s++;
        uint8_t count=*s++;
        while(count--) LCD_DATA=*s++;
    }
}
static void window(int x,int y,int w,int h) {
    int right=x+w-1,bot=y+h-1;
    LCD_CMD=0x2A;
    LCD_DATA=(uint16_t)(x>>8);LCD_DATA=(uint16_t)(x&255);
    LCD_DATA=(uint16_t)(right>>8);LCD_DATA=(uint16_t)(right&255);
    LCD_CMD=0x2B;
    LCD_DATA=(uint16_t)(y>>8);LCD_DATA=(uint16_t)(y&255);
    LCD_DATA=(uint16_t)(bot>>8);LCD_DATA=(uint16_t)(bot&255);
    LCD_CMD=0x2C;
}

void hw_light(bool on) {set_pin(GPIOF,9,on);}
void hw_rotate(int r) {rotation=r&3;}
const char *hw_panel(void) {return ili?"ILI9341":(known?"ST7789V":"ST7789V?");}

void panel_init(void) {
    static const uint8_t st[]={
        0xB2,5,12,12,0,0x33,0x33, 0xB7,1,0x35, 0xBB,1,0x19, 0xC0,1,0x2C,
        0xC2,1,1, 0xC3,1,0x12, 0xC4,1,0x20, 0xC6,1,15, 0xD0,2,0xA4,0xA1,
        0xE0,14,0xD0,4,13,17,19,43,63,84,76,24,13,11,31,35,
        0xE1,14,0xD0,4,12,17,19,44,63,68,81,47,31,31,32,35,0
    };
    static const uint8_t il[]={
        0xCF,3,0,0xC1,0x30, 0xED,4,0x64,3,0x12,0x81, 0xE8,3,0x85,0x10,0x7A,
        0xCB,5,0x39,0x2C,0,0x34,2, 0xF7,1,0x20, 0xEA,2,0,0, 0xC0,1,0x1B,
        0xC1,1,1, 0xC5,2,0x30,0x30, 0xC7,1,0xB7, 0xB1,2,0,0x1A,
        0xB6,2,10,0xA2, 0xF2,1,0, 0x26,1,1,
        0xE0,15,15,42,40,8,14,8,84,169,67,10,15,0,0,0,0,
        0xE1,15,0,21,23,7,17,6,43,86,60,5,16,15,63,63,15,0
    };
    hw_light(false);
    pin_init(GPIOF,GPIO_PIN_9,GPIO_MODE_OUTPUT_PP,GPIO_NOPULL,0);
    MX_FMC_Init();
    HAL_Delay(40);
    LCD_CMD=0x01;HAL_Delay(150);
    uint32_t a=identify(0xD3),b=identify(0x04);
    ili=(a&65535)==0x9341;
    known=ili || b==0x858552 || b==0x858585 || b==0x8552;
    if (PANEL_FORCE!=0) {ili=PANEL_FORCE==1;known=true;}
    char log[80];
    snprintf(log,sizeof log,"LCD %s D3=%06lX 04=%06lX",hw_panel(),(unsigned long)a,(unsigned long)b);
    hw_log(log);
    if (!ili) {LCD_CMD=0x11;HAL_Delay(125);}
    sequence(ili?il:st);
    write_one(0x36,(uint16_t)((ili?8:0)^(PANEL_SWAP_RB?8:0)));
    write_one(0x3A,0x55);
    LCD_CMD=PANEL_INVERT?0x21:0x20;
    if (ili) {LCD_CMD=0x11;HAL_Delay(125);}
    LCD_CMD=0x29;HAL_Delay(12);
    window(0,0,240,320);
    for(unsigned i=0;i<240*320;i++) LCD_DATA=0;
}
void hw_flush(int x,int y,int w,int h,const uint16_t *src) {
    switch (rotation) {
    case 0:
        window(x,y,w,h);
        for(int i=0;i<w*h;i++) LCD_DATA=src[i];
        break;
    case 1:
        window(240-y-h,x,h,w);
        for(int i=0;i<w;i++) for(int j=h-1;j>=0;j--) LCD_DATA=src[j*w+i];
        break;
    case 2:
        window(240-x-w,320-y-h,w,h);
        for(int i=w*h-1;i>=0;i--) LCD_DATA=src[i];
        break;
    default:
        window(y,320-x-w,h,w);
        for(int i=w-1;i>=0;i--) for(int j=0;j<h;j++) LCD_DATA=src[j*w+i];
        break;
    }
    __DSB();
}
