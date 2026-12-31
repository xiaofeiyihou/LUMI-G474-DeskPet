/* XPT2046 on H3. Software SPI mode 0. Each channel read ends in power down
   (PD1:PD0 = 00), so PENIRQ is again active between samples. */
#include "main.h"

#define T_CLK(high) set_pin(GPIOC,2,high)
#define T_DIN(high) set_pin(GPIOC,3,high)
#define T_DOUT()    read_pin(GPIOD,13)
#define T_CS(high)  set_pin(GPIOD,12,high)
#define T_DOWN()    (!read_pin(GPIOD,3))

static uint16_t sample(uint8_t cmd) {
    T_CS(false);
    for(int i=0;i<8;i++) {
        T_DIN((cmd&0x80)!=0);cmd=(uint8_t)(cmd<<1);
        delay_us(1);T_CLK(true);delay_us(1);T_CLK(false);
    }
    T_DIN(false);delay_us(5);
    uint16_t v=0;
    for(int i=0;i<16;i++) {
        delay_us(1);T_CLK(true);delay_us(1);
        v=(uint16_t)((v<<1)|(T_DOUT()?1:0));
        T_CLK(false);
    }
    T_CS(true);
    return (v>>3)&4095u;
}
static int median(uint16_t *values) {
    for(int i=1;i<5;i++) {
        uint16_t v=values[i];
        int j=i;
        while(j>0 && values[j-1]>v) {values[j]=values[j-1];j--;}
        values[j]=v;
    }
    if (values[3]-values[1]>100 || values[2]<25 || values[2]>4070) return -1;
    return values[2];
}
void input_init(void) {
    T_CS(true);T_CLK(false);T_DIN(false);
    pin_init(GPIOD,GPIO_PIN_12,GPIO_MODE_OUTPUT_PP,GPIO_NOPULL,0);
    pin_init(GPIOC,GPIO_PIN_2|GPIO_PIN_3,GPIO_MODE_OUTPUT_PP,GPIO_NOPULL,0);
    pin_init(GPIOD,GPIO_PIN_3|GPIO_PIN_13,GPIO_MODE_INPUT,GPIO_PULLUP,0);
    pin_init(GPIOA,GPIO_PIN_2|GPIO_PIN_3,GPIO_MODE_INPUT,GPIO_PULLUP,0);
    (void)sample(0x90);
}
static void keys(void) {
    static struct {uint32_t begin; bool down,long_sent;} k[2];
    for (int i=0;i<2;i++) {
        bool low=!read_pin(GPIOA,(unsigned)i+2);
        if (low && !k[i].down) {
            k[i].down=true;k[i].long_sent=false;k[i].begin=desk.ms;
        } else if (!low && k[i].down) {
            if (elapsed(k[i].begin)>32 && !k[i].long_sent) desk_key(i+1,false);
            k[i].down=false;
        } else if (low && !k[i].long_sent && elapsed(k[i].begin)>1200) {
            k[i].long_sent=true;desk_key(i+1,true);
        }
    }
}
void input_poll(void) {
    static uint32_t tick;
    static int up;
    if (elapsed(tick)<11) return;
    tick=desk.ms;
    keys();
    if (!T_DOWN()) {
        if (up<2 && ++up==2) desk_raw(false,0,0);
        return;
    }
    uint16_t xs[5],ys[5];
    for (int i=0;i<5;i++) {
        xs[i]=sample(0xD0);ys[i]=sample(0x90);
    }
    delay_us(5);
    int x=median(xs),y=median(ys);
    if (T_DOWN() && x>=0 && y>=0) {up=0;desk_raw(true,x,y);}
}
