#include "desk.h"
#include <math.h>
#include <string.h>
#include <limits.h>

#define DEG 57.295779513f
static Vec3 axes(Vec3 v,int r) {
    switch(r&3) {
    case 1:return (Vec3){-v.y, v.x,v.z};
    case 2:return (Vec3){-v.x,-v.y,v.z};
    case 3:return (Vec3){ v.y,-v.x,v.z};
    default:return v;
    }
}
static float dot(Vec3 a,Vec3 b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
static float norm(Vec3 v) {return sqrtf(dot(v,v));}
static Vec3 scale(Vec3 a,float k) {return (Vec3){a.x*k,a.y*k,a.z*k};}
static Vec3 cross(Vec3 a,Vec3 b) {
    return (Vec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
static void auto_rotate(Vec3 up) {
    Motion *m=&desk.motion;
    Ui *u=&desk.ui;
    int candidate;
    if (desk.cfg.rotation!=AUTO_ROT || u->down || u->page==KEYBOARD ||
        u->page==CAL_TOUCH || u->page==CAL_MAG || !m->stable) {
        m->candidate_since=desk.ms;
        return;
    }
    /* Above 30 degrees of tilt. A dead zone around the diagonals prevents chatter. */
    float x=fabsf(up.x),y=fabsf(up.y);
    if (x>0.50f && x>y+0.16f) candidate=up.x>0?1:3;
    else if (y>0.50f && y>x+0.16f) candidate=up.y>0?0:2;
    else {m->candidate_since=desk.ms;return;}
    if (candidate!=m->candidate) {
        m->candidate=(uint8_t)candidate;
        m->candidate_since=desk.ms;
    } else if (candidate!=u->rot && elapsed(m->candidate_since)>=550) {
        rotate_to(candidate);
    }
}

/* Reference frame: +X to the right, +Y towards the top edge, +Z out of the glass.
   Acceleration at rest points up. Project the top edge onto the horizontal plane
   before taking the bearing. Keep calibration in raw sensor axes. */
void motion_reproject(void) {
    Motion *m=&desk.motion;
    Config *c=&desk.cfg;
    Vec3 base=axes(m->up,-c->mount);
    Vec3 up=axes(base,desk.ui.rot);
    Vec3 level=base;
    level.x-=c->zero_mg[0]*0.001f;
    level.y-=c->zero_mg[1]*0.001f;
    level=axes(level,desk.ui.rot);
    m->roll=atan2f(level.x,sqrtf(level.y*level.y+level.z*level.z))*DEG;
    m->pitch=atan2f(level.y,sqrtf(level.x*level.x+level.z*level.z))*DEG;
    bool prior=m->heading;
    m->heading=false;
    if (!m->mag) return;
    if (!m->imu) up=(Vec3){0,0,1};
    float n=norm(up);
    if (n<0.5f || n>1.5f) return;
    up=scale(up,1.0f/n);
    Vec3 right=cross((Vec3){0,1,0},up);
    float rn=norm(right);
    if (rn<0.24f) return;
    right=scale(right,1.0f/rn);
    Vec3 forward=cross(up,right);
    float avg=(c->mag_span[0]+c->mag_span[1]+c->mag_span[2])/3.0f;
    float b[3];
    for(int i=0;i<3;i++)
        b[i]=c->mag_ok?(m->field[i]-c->mag_bias[i])*avg/c->mag_span[i]:m->field[i];
    Vec3 field={b[0],b[1],b[2]};
    if (c->mag_map&4) field.x=-field.x;
    if (c->mag_map&8) field.z=-field.z;
    field=axes(field,(c->mag_map&3)-c->mount+desk.ui.rot);
    m->strength=norm(field)/30.0f;  /* +/- 8 gauss, 3000 LSB/G */
    float east=dot(field,right),north=dot(field,forward);
    if (east*east+north*north<80.0f*80.0f || m->strength>200.0f) return;
    float a=atan2f(-east,north)*DEG+c->declination10*0.1f;
    if (prior) {
        float d=a-m->azimuth;
        while(d>180.0f) d-=360.0f;
        while(d< -180.0f) d+=360.0f;
        a=m->azimuth+d*0.30f;
    }
    while(a<0) a+=360;
    while(a>=360) a-=360;
    m->azimuth=a;
    m->heading=true;
}

void motion_step(Vec3 g,Vec3 dps) {
    Motion *m=&desk.motion;
    float n=norm(g);
    if (n<0.05f || !isfinite(n)) return;
    bool first=!m->imu;
    m->imu=true;
    m->last_motion=desk.ms;
    m->gyro=dps;
    m->stable=n>0.85f && n<1.15f && norm(dps)<38.0f;
    if (!first && (n>1.48f || norm(dps)>220.0f) && elapsed(m->last_shake)>1800) {
        m->last_shake=desk.ms;
        if (desk.ui.page==HOME) interact(WOW);
    }
    float k=first?1.0f:(m->stable?0.17f:0.09f);
    m->up.x+=(g.x-m->up.x)*k;
    m->up.y+=(g.y-m->up.y)*k;
    m->up.z+=(g.z-m->up.z)*k;
    auto_rotate(axes(m->up,-desk.cfg.mount));
    motion_reproject();
}
void motion_field(int16_t x,int16_t y,int16_t z) {
    Motion *m=&desk.motion;
    int16_t raw[]={x,y,z};
    if ((x==0 && y==0 && z==0) || x==INT16_MIN || y==INT16_MIN || z==INT16_MIN) return;
    for(int i=0;i<3;i++) {
        m->field[i]=(float)raw[i];
        if (m->collecting) {
            if (raw[i]<m->lo[i]) m->lo[i]=raw[i];
            if (raw[i]>m->hi[i]) m->hi[i]=raw[i];
        }
    }
    if (m->collecting) m->samples++;
    m->last_field=desk.ms;
    m->mag=true;
    motion_reproject();
}

void motion_calibrate(void) {
    Motion *m=&desk.motion;
    if (!m->mag) {notice("未检测到磁力计");return;}
    for (int i=0;i<3;i++) {m->lo[i]=INT16_MAX;m->hi[i]=INT16_MIN;}
    m->samples=0;
    m->collecting=true;
    m->cal_start=desk.ms;
    go(CAL_MAG);
}
bool motion_finish(void) {
    Motion *m=&desk.motion;
    if (!m->collecting) return false;
    m->collecting=false;
    Config cfg=desk.cfg;
    if (!m->mag || m->samples<80) return false;
    for(int i=0;i<3;i++) {
        int span=(int)m->hi[i]-m->lo[i];
        if (span<400 || span>12000) return false;
        cfg.mag_span[i]=(uint16_t)span;
        cfg.mag_bias[i]=(int16_t)(((int)m->hi[i]+m->lo[i])/2);
    }
    cfg.mag_ok=1;
    if (!save_config(&cfg)) return false;
    m->heading=false;
    motion_reproject();
    return true;
}
bool motion_zero(void) {
    Motion *m=&desk.motion;
    if (!m->imu || !m->stable || m->up.z<0.94f || fabsf(m->up.x)>0.22f || fabsf(m->up.y)>0.22f)
        return false;
    Config cfg=desk.cfg;
    Vec3 base=axes(m->up,-cfg.mount);
    cfg.zero_mg[0]=(int16_t)lroundf(base.x*1000);
    cfg.zero_mg[1]=(int16_t)lroundf(base.y*1000);
    if (!save_config(&cfg)) return false;
    motion_reproject();
    return true;
}
const char *mag_name(void) {
    switch (desk.sensor.part) {
    case MAG_L:return "QMC5883L";
    case MAG_P:return "QMC5883P";
    case MAG_H:return "HMC5883L";
    case MAG_COMPAT:return "QMC 兼容";
    default:return "磁力计";
    }
}
const char *mag_status(void) {
    if (desk.motion.mag) return desk.cfg.mag_ok?"已校准":"在线 · 待校准";
    switch (desk.sensor.state) {
    case M_NO_ACK:return "地址无应答";
    case M_ID:return "芯片 ID 异常";
    case M_INIT:return "配置失败";
    case M_WAIT:return "等待采样";
    case M_RANGE:return "磁场超量程";
    case M_INVALID:return "数据无效";
    case M_BUS:return "总线被拉低";
    case M_IO:return "读取失败";
    case M_STALE:case M_OK:return "采样超时";
    default:return "检测中";
    }
}
const char *baro_name(void) {
    switch (desk.baro.id) {
    case 0x55:return "BMP180";
    case 0x56:case 0x57:case 0x58:return "BMP280";
    case 0x60:return "BME280";
    default:return "气压计";
    }
}
static int reference_pressure(void) {
    if (desk.cfg.qnh_pa) return (int)desk.cfg.qnh_pa;
    if (desk.weather.valid && elapsed(desk.weather.received)<7200000u &&
        desk.weather.msl_pa>=85000 && desk.weather.msl_pa<=110000)
        return desk.weather.msl_pa;
    return 101325;
}
void baro_update(void) {
    Barometer *b=&desk.baro;
    int ref=reference_pressure();
    if (b->valid && elapsed(b->measured)>3000) b->valid=false;
    if (b->reference_pa==ref) return;
    b->reference_pa=ref;
    if (b->valid) b->altitude_m=(int)lroundf(44330.0f*(1.0f-powf((float)b->filtered_pa/ref,1.0f/5.255f)));
    desk.ui.dirty=true;
}
void baro_sample(int pa,int temp10) {
    if (pa<30000 || pa>110000 || temp10< -400 || temp10>850) return;
    Barometer *b=&desk.baro;
    b->pa=pa;b->temp10=temp10;
    b->filtered_pa=b->valid && elapsed(b->measured)<3000 ?
        (3*b->filtered_pa+pa+2)/4:pa;
    b->valid=true;b->measured=desk.ms;b->reference_pa=0;
    baro_update();
}
bool set_altitude(int metres) {
    if (!desk.baro.valid || metres< -600 || metres>9000) return false;
    Config cfg=desk.cfg;
    cfg.qnh_pa=(uint32_t)lroundf(desk.baro.filtered_pa/powf(1.0f-metres/44330.0f,5.255f));
    if (!save_config(&cfg)) return false;
    baro_update();
    return true;
}
void motion_tick(void) {
    baro_update();
    Motion *m=&desk.motion;
    if (m->imu && elapsed(m->last_motion)>550) {
        m->imu=false;
        m->stable=false;
        motion_reproject();
    }
    if (m->mag && elapsed(m->last_field)>650) {
        m->mag=false;
        m->heading=false;
    }
    if (m->collecting && elapsed(m->cal_start)>=MAG_CAL_MS) {
        bool ok=motion_finish();
        go(COMPASS);
        notice(ok?"磁场校准已保存":"范围不足，保留原校准");
    }
}
