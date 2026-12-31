/* Bosch BMP180 and BMP280 pressure compensation. Inputs are the complete
 * factory calibration bytes read from the chip, not nominal coefficients.
 * Outputs are Pa and tenths of a degree Celsius. */
#ifndef LUMI_BAROMETER_H
#define LUMI_BAROMETER_H
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
static inline uint16_t bmp_be(const uint8_t *p) {
    return (uint16_t)((p[0]<<8)|p[1]);
}
static inline uint16_t bmp_le(const uint8_t *p) {
    return (uint16_t)((p[1]<<8)|p[0]);
}
static inline bool bmp180_calc(const uint8_t *c,int ut,int up,unsigned oss,int *pa,int *t10) {
    if (oss>3 || ut<=0 || ut>=65535 || up<=0 || up>=((65536<<oss)-1)) return false;
    int64_t ac1=(int16_t)bmp_be(c),ac2=(int16_t)bmp_be(c+2),ac3=(int16_t)bmp_be(c+4);
    int64_t ac4=bmp_be(c+6),ac5=bmp_be(c+8),ac6=bmp_be(c+10);
    int64_t b1=(int16_t)bmp_be(c+12),b2=(int16_t)bmp_be(c+14);
    int64_t mc=(int16_t)bmp_be(c+18),md=(int16_t)bmp_be(c+20);
    if (!ac4 || !ac5 || ac4==65535 || ac5==65535) return false;
    int64_t x1=((ut-ac6)*ac5)>>15;
    if (x1+md==0) return false;
    int64_t b5=x1+mc*2048/(x1+md);
    int64_t t=(b5+8)>>4;
    if (t< -400 || t>850) return false;
    int64_t b6=b5-4000, square=(b6*b6)>>12;
    int64_t x3=((b2*square)>>11)+((ac2*b6)>>11);
    int64_t b3=(((ac1*4+x3)*(1<<oss))+2)>>2;
    x3=(((ac3*b6)>>13)+((b1*square)>>16)+2)>>2;
    int64_t b4=(ac4*(x3+32768))>>15;
    if (b4<=0 || up<=b3) return false;
    int64_t b7=(up-b3)*(50000>>oss);
    int64_t p=b7<2147483648LL ? b7*2/b4 : (b7/b4)*2;
    if (p<20000 || p>120000) return false;
    x1=((p>>8)*(p>>8)*3038)>>16;
    p+=(x1+((-7357*p)>>16)+3791)>>4;
    if (p<30000 || p>110000) return false;
    *pa=(int)p;*t10=(int)t;
    return true;
}
static inline bool bmp280_calc(const uint8_t *c,int ut,int up,int *pa,int *t10) {
    if (ut<=0 || ut>=0xfffff || up<=0 || up>=0xfffff || ut==0x80000 || up==0x80000) return false;
    double t1=bmp_le(c),t2=(int16_t)bmp_le(c+2),t3=(int16_t)bmp_le(c+4);
    double p1=bmp_le(c+6);
    if (!t1 || !p1 || p1==65535 || t1==65535) return false;
    double k[10]={0};
    for (int i=2;i<=9;i++) k[i]=(int16_t)bmp_le(c+4+2*i);
    double d=ut/131072.0-t1/8192.0;
    double tf=d*(8.0*t2+d*t3);
    double v=tf/2.0-64000.0;
    double offset=(v*v*k[6]/32768.0+v*k[5]*2.0)/4.0+k[4]*65536.0;
    double divisor=(1.0+(k[3]*v*v/524288.0+k[2]*v)/(524288.0*32768.0))*p1;
    if (divisor<1.0) return false;
    double p=(1048576.0-up-offset/4096.0)*6250.0/divisor;
    p+=(k[9]*p*p/2147483648.0+k[8]*p/32768.0+k[7])/16.0;
    if (!(p>=30000 && p<=110000 && tf>=-204800 && tf<=435200)) return false;
    *pa=(int)lround(p);*t10=(int)lround(tf/512.0);
    return true;
}
#endif
