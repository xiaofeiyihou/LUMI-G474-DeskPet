/* External GY-87, H1-39 PB6/SCL and H1-40 PB7/SDA. Addresses are seven-bit.
 * Probe the primary bus and the MPU6050 bypass before trying its auxiliary
 * master. Never run the two masters on the same bus at the same time. */
#include "main.h"
#include "barometer.h"
#include <stdio.h>
#include <string.h>
#include <limits.h>
#define SCL(v) set_pin(GPIOB,6,v)
#define SDA(v) set_pin(GPIOB,7,v)
#define CLK()  read_pin(GPIOB,6)
#define DATA() read_pin(GPIOB,7)
#define S (desk.sensor)
#define B (desk.baro)

static uint32_t read_ms,probe_ms,valid_ms,report_ms;
static unsigned imu_fail,mag_fail;
static bool configured;
static struct {
    uint8_t c[24],phase,fail;
    uint32_t at;
    int ut;
} bmp;
static void half(void) {delay_us(S.slow?11:5);}
static bool high(void) {
    SCL(true);
    for (int i=0;i<160;i++) {if (CLK()) return true;delay_us(1);}
    return false;
}
static bool start(void) {
    SDA(true);half();
    if (!high()) return false;
    half();if (!DATA()) return false;
    SDA(false);half();SCL(false);delay_us(1);
    return true;
}
static void stop(void) {
    SCL(false);delay_us(1);SDA(false);half();(void)high();half();SDA(true);half();
}
static bool recover(void) {
    SDA(true);half();
    for (int i=0;i<9 && !DATA();i++) {SCL(false);half();(void)high();half();}
    stop();
    S.bus=(uint8_t)((CLK()?2:0)|(DATA()?1:0));
    return S.bus==3;
}
static bool send8(uint8_t v) {
    for (int i=0;i<8;i++) {
        SDA((v&128)!=0);v=(uint8_t)(v<<1);half();
        if (!high()) return false;
        half();SCL(false);delay_us(1);
    }
    SDA(true);half();
    if (!high()) return false;
    half();bool ack=!DATA();
    SCL(false);delay_us(1);
    return ack;
}
static bool read8(uint8_t *p,bool last) {
    SDA(true);
    uint8_t v=0;
    for (int i=0;i<8;i++) {
        half();if (!high()) return false;
        half();v=(uint8_t)((v<<1)|(DATA()?1:0));SCL(false);delay_us(1);
    }
    SDA(last);half();
    if (!high()) return false;
    half();SCL(false);delay_us(1);SDA(true);
    *p=v;return true;
}
static bool ping(uint8_t addr) {
    bool ok=start() && send8((uint8_t)(addr<<1));
    stop();return ok;
}
static bool write_reg(uint8_t addr,uint8_t reg,uint8_t val) {
    bool ok=start() && send8((uint8_t)(addr<<1)) && send8(reg) && send8(val);
    stop();return ok;
}
static bool read_reg(uint8_t addr,uint8_t reg,uint8_t *p,int count) {
    bool ok=start() && send8((uint8_t)(addr<<1)) && send8(reg) &&
        start() && send8((uint8_t)((addr<<1)|1));
    for (int i=0;i<count && ok;i++) ok=read8(p+i,i==count-1);
    stop();return ok;
}
static void scan(void) {
    /* Address + STOP only, no data payload. Do not touch reserved addresses. */
    S.count=0;
    for (uint8_t a=8;a<=0x77;a++) {
        if (ping(a) && S.count<COUNT(S.found)) S.found[S.count++]=a;
        if (!CLK() || !DATA()) {recover();break;}
    }
}
static bool reg_mpu(uint8_t reg,uint8_t v) {return write_reg(S.mpu,reg,v);}
static bool get_mpu(uint8_t reg,uint8_t *v) {return read_reg(S.mpu,reg,v,1);}
static void init_imu(void) {
    uint8_t id=0;
    for (uint8_t a=0x68;a<=0x69;a++) {
        if (!read_reg(a,0x75,&id,1) || (id&0xfe)!=0x68) continue;
        S.mpu=a;
        if (!reg_mpu(0x6B,1)) {S.mpu=0;continue;}
        HAL_Delay(32);
        if (reg_mpu(0x6C,0) && reg_mpu(0x1A,3) && reg_mpu(0x19,9) &&
            reg_mpu(0x1B,8) && reg_mpu(0x1C,8)) {
            imu_fail=0;
            return;
        }
        S.mpu=0;
    }
}
static bool bypass(void) {
    S.via_aux=false;
    if (!S.mpu) return false;
    /* Disable master first. Allow the analog switch to settle, then verify
       both registers. Repeat this on rescans, even if the IMU is still alive. */
    for (int i=0;i<2;i++) {
        if (!reg_mpu(0x6A,0)) continue;
        HAL_Delay(3);
        if (!reg_mpu(0x37,2)) continue;
        HAL_Delay(10);
        if (get_mpu(0x6A,&S.user_ctrl) && get_mpu(0x37,&S.int_cfg) &&
            !(S.user_ctrl&0x20) && (S.int_cfg&2)) return true;
    }
    return false;
}
static bool enable_aux(void) {
    /* SLV4 for single-register setup, SLV0 for coherent data bursts. */
    if (!S.mpu || !reg_mpu(0x37,0) || !get_mpu(0x37,&S.int_cfg) || (S.int_cfg&2)) return false;
    if (!reg_mpu(0x6A,0) || !reg_mpu(0x27,0) || !reg_mpu(0x2A,0) ||
        !reg_mpu(0x2D,0) || !reg_mpu(0x30,0) || !reg_mpu(0x34,0) ||
        !reg_mpu(0x24,0x08) || !reg_mpu(0x67,0x80) || !reg_mpu(0x6A,0x20)) return false;
    HAL_Delay(3);
    S.via_aux=get_mpu(0x6A,&S.user_ctrl) && (S.user_ctrl&0x20);
    return S.via_aux;
}
static bool aux_reg(uint8_t addr,uint8_t reg,uint8_t *v,bool wr) {
    uint8_t status;
    if (!get_mpu(0x36,&status) || !reg_mpu(0x31,(uint8_t)(addr|(wr?0:0x80))) ||
        !reg_mpu(0x32,reg) || (wr && !reg_mpu(0x33,*v)) || !reg_mpu(0x34,0x80)) return false;
    uint32_t start_ms=HAL_GetTick();
    do {
        delay_us(300);
        if (!get_mpu(0x36,&status) || (status&0x30)) return false;
        if (status&0x40) return wr || get_mpu(0x35,v);
    } while (HAL_GetTick()-start_ms<25);
    return false;
}
static bool mag_get(uint8_t a,uint8_t r,uint8_t *v) {
    return S.via_aux?aux_reg(a,r,v,false):read_reg(a,r,v,1);
}
static bool mag_put(uint8_t a,uint8_t r,uint8_t v) {
    return S.via_aux?aux_reg(a,r,&v,true):write_reg(a,r,v);
}
static bool identify(uint8_t addr) {
    uint8_t id=0,a=0,b=0,part=MAG_NONE;
    bool h=addr==0x1E,p=addr==0x2C;
    if (!mag_get(addr,h?0x0A:(p?0:0x0D),&id)) return false;
    if (h) {
        if (id=='H' && mag_get(addr,0x0B,&a) && a=='4' &&
            mag_get(addr,0x0C,&b) && b=='3') part=MAG_H;
    } else if (p) {
        if (id==0x80) part=MAG_P;
    } else if (id==0xff) part=MAG_L;
    else if (addr==0x0D && (id==0 || id==1) &&
             mag_get(addr,0x09,&a) && (a==0 || a==0x15 || a==0x1D) &&
             mag_get(addr,0x0B,&b) && b<=1) part=MAG_COMPAT;
    if (!part && S.addr) return false;
    S.addr=addr;S.id=id;S.part=part;S.state=part?M_INIT:M_ID;
    if (!part) return false;
    uint8_t ctl,expect,mask;
    if (part==MAG_L || part==MAG_COMPAT) {
        /* Some lots briefly NACK while resetting. Never accept an ID alone. */
        (void)mag_put(addr,0x0A,0x80);
        HAL_Delay(12);
        ctl=0x09;expect=0x15;mask=0xff;
        if (!mag_put(addr,0x0B,1) || !mag_put(addr,ctl,expect)) return false;
    } else if (part==MAG_P) {
        ctl=0x0A;expect=0xC5;mask=0xff; /* 50 Hz normal mode, +/-8 G */
        if (!mag_put(addr,0x29,0x06) || !mag_put(addr,0x0B,0x08) ||
            !mag_put(addr,ctl,expect)) return false;
    } else {
        ctl=2;expect=0;mask=3;
        if (!mag_put(addr,0,0x74) || !mag_put(addr,1,0x20) || !mag_put(addr,2,0)) return false;
    }
    HAL_Delay(3);
    if (!mag_get(addr,ctl,&S.ctrl) || (S.ctrl&mask)!=expect) return false;
    if (S.via_aux) {
        /* H: [03..09], L: [00..06], P: [01..09], status always last. */
        if (!reg_mpu(0x25,(uint8_t)(0x80|addr)) || !reg_mpu(0x26,h?3:(p?1:0)) ||
            !reg_mpu(0x27,p?0x89:0x87)) return false;
        HAL_Delay(24);
    }
    S.state=M_WAIT;S.status=0;mag_fail=0;
    return true;
}
static bool find_mag(void) {
    static const uint8_t addrs[]={0x0D,0x0C,0x2C,0x1E};
    for (unsigned i=0;i<COUNT(addrs);i++)
        if (identify(addrs[i])) return true;
    return false;
}
static int16_t be(const uint8_t *p) {return (int16_t)bmp_be(p);}
static int16_t le(const uint8_t *p) {return (int16_t)bmp_le(p);}
static void no_field(uint8_t state) {
    S.state=state;desk.motion.mag=false;desk.motion.heading=false;
}
static int16_t scaled(int v,int mul,int div) {
    int n=v*mul/div;
    return (int16_t)limit(n,-32767,32767);
}
static void magnetic(void) {
    uint8_t data[9],stat=0;
    bool h=S.part==MAG_H,p=S.part==MAG_P,ok;
    if (S.via_aux) {
        ok=get_mpu(0x36,&stat) && !(stat&0x21) &&
           read_reg(S.mpu,0x49,data,p?9:7);
        if (ok) stat=data[p?8:6];
    } else {
        ok=mag_get(S.addr,h||p?9:6,&stat);
        /* Always finish the six-byte burst. It also releases a stale data
           lock after an interrupted host read, even if DRDY has cleared. */
        if (ok && ((stat&7) || elapsed(valid_ms)>180))
            ok=read_reg(S.addr,h?3:(p?1:0),data,6);
        else if (ok) return;
    }
    if (!ok) {
        if (++mag_fail>=4) {configured=false;no_field(M_IO);probe_ms=desk.ms-2400;}
        return;
    }
    mag_fail=0;S.status=stat;
    if (!h && (stat&2)) {no_field(M_RANGE);valid_ms=desk.ms;return;}
    if (h && (stat&2)) return;
    /* Reading data first through SLV0 clears DRDY in L/H. Reject blank
       samples independently. On the direct bus keep DRDY/DOR authoritative. */
    if (!S.via_aux && !(stat&(h||p?1:5))) return;
    int x=h?be(data):le(data),y=h?be(data+4):le(data+2),z=h?be(data+2):le(data+4);
    S.raw[0]=(int16_t)x;S.raw[1]=(int16_t)y;S.raw[2]=(int16_t)z;
    if (h && (x==-4096 || y==-4096 || z==-4096)) {no_field(M_RANGE);valid_ms=desk.ms;return;}
    if ((!x && !y && !z) || (x==-1 && y==-1 && z==-1) || x==INT16_MIN || y==INT16_MIN || z==INT16_MIN ||
        x==INT16_MAX || y==INT16_MAX || z==INT16_MAX) {no_field(M_INVALID);return;}
    /* Convert to a shared 3000 counts per gauss before calibration. */
    int mul=h?300:(p?4:1),div=h?109:(p?5:1);
    motion_field(scaled(x,mul,div),scaled(y,mul,div),scaled(z,mul,div));
    valid_ms=desk.ms;S.samples++;S.state=M_OK;
}

static void init_baro(void) {
    for (int i=0;i<2;i++) {
        uint8_t addr=i?0x76:0x77,id=0;
        if (!read_reg(addr,0xD0,&id,1)) continue;
        if (id!=0x55 && id!=0x58 && id!=0x56 && id!=0x57 && id!=0x60) continue;
        bool classic=id==0x55;
        if (!read_reg(addr,classic?0xAA:0x88,bmp.c,classic?22:24)) continue;
        uint16_t gain=classic?bmp_be(bmp.c+6):bmp_le(bmp.c+6);
        if (!gain || gain==0xffff) continue;
        B.id=id;B.addr=addr;
        bmp.phase=bmp.fail=0;bmp.at=desk.ms;
        return;
    }
}
static void pressure(void) {
    if (!B.addr || !due(bmp.at)) return;
    uint8_t d[6];int pa=0,t=0;
    bool classic=B.id==0x55,ok=false;
    if (!bmp.phase) {
        /* Trigger, leave the bus free for touch and motion while converting. */
        if (write_reg(B.addr,0xF4,classic?0x2E:0x31)) {
            bmp.at=desk.ms+(classic?7:30);bmp.phase=1;return;
        }
    } else if (classic && bmp.phase==1) {
        if (read_reg(B.addr,0xF6,d,2) && write_reg(B.addr,0xF4,0xF4)) {
            bmp.ut=bmp_be(d);bmp.at=desk.ms+29;bmp.phase=2;return;
        }
    } else if (classic) {
        if (read_reg(B.addr,0xF6,d,3)) {
            int up=((d[0]<<16)|(d[1]<<8)|d[2])>>5;
            ok=bmp180_calc(bmp.c,bmp.ut,up,3,&pa,&t);
        }
    } else if (read_reg(B.addr,0xF7,d,6)) {
        int up=(d[0]<<12)|(d[1]<<4)|(d[2]>>4);
        int ut=(d[3]<<12)|(d[4]<<4)|(d[5]>>4);
        ok=bmp280_calc(bmp.c,ut,up,&pa,&t);
    }
    bmp.phase=0;bmp.at=desk.ms+450;
    if (ok) {
        bmp.fail=0;baro_sample(pa,t);
    } else if (++bmp.fail>=3) {
        B.valid=false;B.addr=0;B.id=0;
    }
}
static void log_probe(void) {
    char s[128],list[34]={0};
    for (int i=0;i<S.count;i++) snprintf(list+3*i,4,"%02X ",S.found[i]);
    snprintf(s,sizeof s,"GY87 I2C %s[%s] MPU=%02X USER=%02X INT=%02X BARO=%02X/%02X",
        S.slow?"slow ":"",list,S.mpu,S.user_ctrl,S.int_cfg,B.addr,B.id);
    hw_log(s);
    snprintf(s,sizeof s,"GY87 MAG %s %s addr=%02X ID=%02X CTRL=%02X state=%u",
        S.via_aux?"AUX":"BUS",S.part==MAG_H?"HMC5883L":(S.part==MAG_P?"QMC5883P":
        (S.part==MAG_L?"QMC5883L":(S.part==MAG_COMPAT?"QMC-compatible":"--"))),S.addr,S.id,S.ctrl,S.state);
    hw_log(s);
}
static void probe(bool manual) {
    bool initial=manual || !probe_ms;
    if (manual) {
        memset(&S,0,sizeof S);memset(&B,0,sizeof B);
        configured=false;
        desk.motion.imu=false;
        no_field(M_SEARCH);
    }
    if (!recover()) {
        S.count=0;configured=false;S.mpu=0;B.valid=false;B.addr=0;B.id=0;
        no_field(M_BUS);
    } else {
        bool new_imu=!S.mpu;
        if (new_imu) init_imu();
        if (!configured || (new_imu && S.mpu)) {
            S.addr=S.id=S.part=S.ctrl=S.status=0;S.state=M_NO_ACK;
            (void)bypass();
            scan();
            configured=find_mag();
            if (!configured && !S.slow) {
                S.slow=true;
                (void)bypass();
                scan();
                configured=find_mag();
            }
            if (!configured && S.mpu) {
                if (enable_aux()) configured=find_mag();
                if (!configured) (void)bypass();
            }
            if (!configured) no_field(S.state);
            valid_ms=desk.ms;
        }
        if (!B.addr) init_baro();
    }
    if (initial || elapsed(report_ms)>=15000) {log_probe();report_ms=desk.ms;}
    probe_ms=desk.ms;desk.ui.dirty=true;
}
void gy87_init(void) {
    SDA(true);SCL(true);
    pin_init(GPIOB,GPIO_PIN_6|GPIO_PIN_7,GPIO_MODE_OUTPUT_OD,GPIO_PULLUP,0);
    HAL_Delay(12);
    probe(true);
}
void gy87_poll(void) {
    if (S.rescan) probe(true);
    else if (elapsed(probe_ms)>3000 && (!S.mpu || !configured || !B.addr)) probe(false);
    pressure();
    if (elapsed(read_ms)<20) return;
    read_ms=desk.ms;
    uint8_t b[14];
    if (S.mpu) {
        if (read_reg(S.mpu,0x3B,b,14)) {
            imu_fail=0;
            Vec3 g={be(b)/8192.0f,be(b+2)/8192.0f,be(b+4)/8192.0f};
            Vec3 dps={be(b+8)/65.5f,be(b+10)/65.5f,be(b+12)/65.5f};
            motion_step(g,dps);
        } else if (++imu_fail>=4) {
            S.mpu=0;
            if (S.via_aux) {configured=false;no_field(M_IO);}
        }
    }
    if (configured) {
        magnetic();
        if (configured && elapsed(valid_ms)>1250) {
            if (S.state!=M_INVALID) no_field(M_STALE);
            configured=false;probe_ms=desk.ms-1500;
        }
    }
}
