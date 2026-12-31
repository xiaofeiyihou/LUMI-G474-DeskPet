#include "platform.h"
#include "controls.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

Desk desk;
static Hit hits[64];
static int nhits;
static uint32_t second_ms;
static bool wake_release;

void hits_clear(void) {nhits=0;}
void hit(int x,int y,int w,int h,Action a,int arg) {
    if (nhits<(int)COUNT(hits))
        hits[nhits++]=(Hit){(int16_t)x,(int16_t)y,(int16_t)w,(int16_t)h,a,arg};
}
Hit hit_at(int x,int y) {
    for(int i=nhits-1;i>=0;i--) {
        Hit h=hits[i];
        if (x>=h.x && y>=h.y && x<h.x+h.w && y<h.y+h.h) return h;
    }
    return (Hit){0};
}
int wifi_rows(void) {return wide()?2:4;}
bool is_main(Page p) {return (unsigned)p<=SYSTEM;}
const char *keycaps(int mode) {
    if (mode==2) return "!@#$%^&*()-_=+[]{}\\|;:'\",.<>/?~\x60";
    if (mode==1) return "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM._/";
    return "1234567890qwertyuiopasdfghjkl-zxcvbnm._/";
}
const char *link_label(void) {
    switch(desk.net.status) {
    case N_BOOT:return "检测无线模块";
    case N_NO_AT:return "无 AT 响应";
    case N_IDLE:return "未连接";
    case N_SCAN:return "扫描中";
    case N_JOIN:return "连接中";
    case N_ONLINE:return "已连接";
    case N_REJECT:return "连接失败";
    case N_LOST:return "等待重连";
    case N_AP_START:return "开启热点中";
    case N_AP:return "热点已开启";
    default:return "热点启动失败";
    }
}
const char *direction_name(void) {
    static const char *const modes[]={"竖屏 0°","横屏 90°","竖屏 180°","横屏 270°","自动旋转"};
    return modes[desk.cfg.rotation];
}
const char *theme_name(void) {
    static const char *const names[]={"极光青","星云紫","日落橙"};
    return names[desk.cfg.theme];
}
void notice(const char *s) {
    snprintf(desk.ui.notice,sizeof desk.ui.notice,"%s",s);
    desk.ui.notice_to=desk.ms+2200;
    desk.ui.dirty=true;
}
void interact(Expression a) {
    Ui *u=&desk.ui;
    u->action=a;u->animation_to=desk.ms+(a==FEED?2800:1850);
    if (a==HAPPY || a==FEED) u->affinity=limit(u->affinity+(a==FEED?5:2),0,100);
    u->dirty=true;
}
Expression expression(void) {
    Ui *u=&desk.ui;
    if (!due(u->animation_to)) return u->action;
    if (elapsed(u->last_input)>120000 || (desk.clock_valid && (desk.clock.hour>=23 || desk.clock.hour<6) && elapsed(u->last_input)>8000))
        return SLEEPY;
    return NORMAL;
}
void rotate_to(int r) {
    Ui *u=&desk.ui;
    r&=3;
    if (u->rot==r) return;
    u->rot=r;
    u->width=(r&1)?320:240;u->height=(r&1)?240:320;
    u->list=0;
    hits_clear();
    hw_rotate(r);
    desk.motion.heading=false;
    motion_reproject();
    redraw();
}
static bool remember(const Config *cfg) {
    if (save_config(cfg)) return true;
    notice("设置保存失败");
    return false;
}
void go(Page p) {
    Ui *u=&desk.ui;
    Page was=u->page;
    if (was==HOTSPOT && p!=HOTSPOT) net_setup(false);
    if (was==CAL_MAG && p!=CAL_MAG) desk.motion.collecting=false;
    if (was==KEYBOARD && p!=KEYBOARD) {
        memset(u->input,0,sizeof u->input);
        memset(u->edit_ssid,0,sizeof u->edit_ssid);
    }
    u->page=p;u->notice[0]=0;u->held=false;
    u->list=0;u->last_input=desk.ms;
    if (p==CAL_TOUCH) {rotate_to(0);u->cal_index=0;}
    else if (desk.cfg.rotation!=AUTO_ROT) rotate_to(desk.cfg.rotation);
    if (p==ALTIMETER) u->target_m=desk.baro.valid?desk.baro.altitude_m:0;
    if (p==CLOCK_EDIT) {
        u->edit=desk.clock;
        if (!desk.clock_valid) u->edit=(Date){2026,1,1,12,0,0};
        u->edit.second=0;
    }
    if (p==WIFI && was!=KEYBOARD && !desk.net.scanning && desk.net.status!=N_JOIN)
        net_scan();
    if (p==HOTSPOT) net_setup(true);
    hits_clear();
    redraw();
}
static void back(void) {
    switch(desk.ui.page) {
    case ALTIMETER:go(LEVEL);break;
    case SENSOR_TEST:go(DIAGNOSTICS);break;
    case CAL_MAG:go(COMPASS);break;
    case KEYBOARD:go(WIFI);break;
    case DIAGNOSTICS:case HOTSPOT:case CLOCK_EDIT:case CONFIRM_FORGET:go(SYSTEM);break;
    default:go(HOME);break;
    }
}
static void keyboard(Keyboard mode,const char *ssid) {
    Ui *u=&desk.ui;
    if (ssid) snprintf(u->edit_ssid,sizeof u->edit_ssid,"%s",ssid);
    else u->edit_ssid[0]=0;
    memset(u->input,0,sizeof u->input);
    u->keyboard=mode;u->key_mode=0;u->reveal=false;u->need_password=false;
    go(KEYBOARD);
}
static void clock_change(int arg) {
    Date *d=&desk.ui.edit;
    int sign=arg<0?-1:1;
    switch(abs(arg)) {
    case 1:d->year=limit(d->year+sign,2024,2099);break;
    case 2:d->month=(d->month+sign+11)%12+1;break;
    case 3:{
        int days=month_days(d->year,d->month);
        d->day=(d->day+sign-1+days)%days+1;break;
    }
    case 4:d->hour=(d->hour+sign+24)%24;break;
    case 5:d->minute=(d->minute+sign+60)%60;break;
    }
    d->day=limit(d->day,1,month_days(d->year,d->month));
}
void activate(Action a,int arg) {
    Ui *u=&desk.ui;
    Config cfg=desk.cfg;
    u->dirty=true;
    switch(a) {
    case A_PAGE:go((Page)arg);break;
    case A_BACK:back();break;
    case A_PET:interact(HAPPY);break;
    case A_FEED:interact(FEED);break;
    case A_SCAN:net_scan();break;
    case A_RESCAN:desk.sensor.rescan=true;break;
    case A_AP:go(HOTSPOT);break;
    case A_RETRY:net_setup(false);net_setup(true);break;
    case A_PREV:u->list=limit(u->list-wifi_rows(),0,MAX_AP-1);break;
    case A_NEXT:if (u->list+wifi_rows()<desk.net.count) u->list+=wifi_rows();break;
    case A_JOIN:
        if (arg<0 || arg>=desk.net.count || desk.net.scanning) break;
        if (desk.net.aps[arg].encryption==0) {
            if (!net_join(desk.net.aps[arg].ssid,"")) notice("无线模块忙");
        } else {keyboard(K_PASS,desk.net.aps[arg].ssid);u->need_password=true;}
        break;
    case A_MANUAL:keyboard(K_SSID,NULL);break;
    case A_KEY:{
        size_t len=strlen(u->input);
        if (len<(u->keyboard==K_PASS?63u:32u)) {u->input[len]=(char)arg;u->input[len+1]=0;}
        else notice("已达长度上限");
        break;
    }
    case A_ERASE:{
        size_t len=strlen(u->input);
        if (len) u->input[len-1]=0;
        break;
    }
    case A_CASE:u->key_mode=(u->key_mode==1)?0:1;break;
    case A_SYMBOL:u->key_mode=(u->key_mode==2)?0:2;break;
    case A_SHOW:u->reveal=!u->reveal;break;
    case A_OK:
        if (u->keyboard==K_SSID) {
            if (!*u->input) notice("请输入网络名称");
            else keyboard(K_PASS,u->input);
        } else if ((u->need_password && !u->input[0]) || !valid_password(u->input)) notice("密码至少需要 8 位");
        else if (net_join(u->edit_ssid,u->input)) go(WIFI);
        else notice("请检查网络信息");
        break;
    case A_ROTATE:
        cfg.rotation=(uint8_t)((cfg.rotation+1)%5);
        if (remember(&cfg) && cfg.rotation!=AUTO_ROT) rotate_to(cfg.rotation);
        break;
    case A_THEME:
        cfg.theme=(uint8_t)((cfg.theme+1)%3);
        if (remember(&cfg)) redraw();
        break;
    case A_ALT_ADJUST:u->target_m=limit(u->target_m+arg,-600,9000);break;
    case A_ALT_SET:
        if (!desk.baro.valid) notice("未检测到气压计");
        else if (set_altitude(u->target_m)) notice("海拔基准已保存");
        else notice("请核对当地海拔");
        break;
    case A_ALT_AUTO:
        cfg.qnh_pa=0;
        if (remember(&cfg)) {
            baro_update();u->target_m=desk.baro.valid?desk.baro.altitude_m:0;
            notice("已恢复自动基准");
        }
        break;
    case A_MAG:motion_calibrate();break;
    case A_MAG_END:{
        bool ok=motion_finish();
        go(COMPASS);notice(ok?"磁场校准完成":"覆盖不足，请绕三轴转动");break;
    }
    case A_ZERO:
        if (!desk.motion.imu) notice("未检测到 MPU6050");
        else if (motion_zero()) notice("已设为水平基准");
        else notice("请平放并保持静止");
        break;
    case A_CLEAR_ZERO:
        cfg.zero_mg[0]=cfg.zero_mg[1]=0;
        if (remember(&cfg)) {motion_reproject();notice("已恢复默认基准");}
        break;
    case A_CLOCK_FIELD:clock_change(arg);break;
    case A_CLOCK_SET:
        if (set_time(&u->edit)) {
            desk.net.time_sync=false;go(HOME);
            notice(desk.rtc_ok?"时间已保存":"使用软件时钟");
        }
        break;
    case A_WEATHER:net_refresh();break;
    case A_FORGET:go(WIFI);net_forget();break;
    default:break;
    }
}
void desk_key(int key,bool held) {
    Ui *u=&desk.ui;
    u->last_input=desk.ms;
    if (u->dim) {u->dim=false;hw_light(true);redraw();return;}
    if (held) {
        if (key==1) go(CAL_TOUCH);
        else go(u->page==HOTSPOT?SYSTEM:HOTSPOT);
    } else if (key==1 && is_main(u->page)) go((Page)((u->page+1)%5));
    else back();
}
void desk_point(bool down,int x,int y) {
    Ui *u=&desk.ui;
    if (down) {
        u->last_input=desk.ms;
        if (u->dim) {u->dim=false;hw_light(true);redraw();wake_release=true;}
        if (wake_release) return;
        if (!u->down) {
            u->down=true;u->press=(Point){x,y};u->press_ms=desk.ms;
            u->dragged=u->held=false;u->dirty=true;
        }
        u->last=(Point){x,y};
        if (abs(u->press.x-x)>13 || abs(u->press.y-y)>13) u->dragged=true;
        if (!u->dragged && !u->held && elapsed(u->press_ms)>600) {
            Hit h=hit_at(u->press.x,u->press.y);
            if (h.action==A_PET) {u->held=true;interact(FEED);}
            if (h.action==A_ERASE) {u->held=true;u->input[0]=0;u->dirty=true;}
        }
    } else {
        wake_release=false;
        if (!u->down) return;
        u->down=false;u->dirty=true;
        if (u->held) return;
        if (!u->dragged) {
            Hit h=hit_at(u->press.x,u->press.y);
            activate(h.action,h.arg);
        } else {
            int dx=u->last.x-u->press.x,dy=u->last.y-u->press.y;
            if (is_main(u->page) && abs(dx)>52 && abs(dx)>abs(dy)*2)
                go((Page)((u->page+(dx<0?1:4))%5));
            else if (u->page==WIFI && abs(dy)>36) activate(dy<0?A_NEXT:A_PREV,0);
        }
    }
}

void desk_init(uint32_t now) {
    memset(&desk,0,sizeof desk);
    desk.ms=second_ms=now;
    wake_release=false;
    cfg_load();
    desk.ui.rot=-1;desk.ui.affinity=70;
    desk.ui.last_input=now;desk.ui.animation_to=now;
    desk.rtc_ok=hw_read_time(&desk.clock);
    desk.clock_valid=desk.rtc_ok && clock_valid(&desk.clock);
    rotate_to(desk.cfg.rotation==AUTO_ROT?0:desk.cfg.rotation);
    go(HOME);
    net_init();
}
void desk_tick(uint32_t now) {
    desk.ms=now;
    net_tick();
    motion_tick();
    Ui *u=&desk.ui;
    if (elapsed(second_ms)>=1000) {
        unsigned ticks=elapsed(second_ms)/1000;
        second_ms+=ticks*1000u;
        Date d={0};
        if (hw_read_time(&d) && clock_valid(&d)) {
            desk.clock=d;desk.rtc_ok=true;desk.clock_valid=true;
        } else if (desk.clock_valid) {
            desk.rtc_ok=false;
            for (unsigned i=0;i<ticks && i<3600;i++) clock_step(&desk.clock);
        }
        if (weather_age()>(int)desk.cfg.weather_mins*2 && desk.net.wx==W_OK) desk.net.wx=W_OLD;
        if (u->page!=KEYBOARD) u->dirty=true;
    }
    if (*u->notice && due(u->notice_to)) {u->notice[0]=0;u->dirty=true;}
    if (!u->dim && desk.cfg.dim_mins && !desk.net.setup && u->page!=CAL_TOUCH &&
        u->page!=CAL_MAG && elapsed(u->last_input)>desk.cfg.dim_mins*60000u) {
        u->dim=true;hw_light(false);
    }
    if (u->dim) return;
    unsigned interval=(u->page==HOME?65:(u->page==COMPASS || u->page==LEVEL?75:
                       (u->page==CAL_MAG?125:(u->page==SENSOR_TEST?250:1000))));
    if ((u->dirty && elapsed(u->frame_ms)>=22) || elapsed(u->frame_ms)>=interval) {
        u->frame_ms=now;render();u->dirty=false;
    }
}
