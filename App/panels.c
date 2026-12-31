#include "widgets.h"
#include "platform.h"
#include "protocol.h"
#include <stdio.h>
#include <string.h>

static void wireless(void) {
    Network *n=&desk.net;
    heading("无线网络",false);
    if (visible(40,32)) {
        disk(17,54,3,n->online?accent:PEACH);
        const char *s=link_label();
        label(BODY,27,54,LEFT,n->online?accent:CLOUD,s);
        int start=35+text_width(BODY,s);
        if (n->online) crop_text(BODY,start,54,sw-start-10,WHITE,n->connected);
        else label(SMALL,sw-14,54,RIGHT,MUTED,"2.4 GHz");
    }
    int rows=wifi_rows(),top=wide()?69:73,step=wide()?39:38;
    if (!n->count) {
        int y=wide()?92:132;
        if (n->status==N_NO_AT) {
            label(BODY,sw/2,y,CENTER,PEACH,"请检查 H2 跳帽与 AT 固件");
            label(SMALL,sw/2,y+21,CENTER,CLOUD,"PB10 / PB11  ·  3-5  /  4-6");
        } else {
            label(BODY,sw/2,y,CENTER,WHITE,n->scanning?"正在搜索附近网络":"暂无扫描结果");
            label(SMALL,sw/2,y+21,CENTER,MUTED,"也可在设置中开启电脑热点");
        }
    }
    for(int i=0;i<rows;i++) {
        int index=desk.ui.list+i;
        if (index>=n->count)break;
        int y=top+i*step,mid=y+17;
        if (!n->scanning)area(10,y,sw-20,step,A_JOIN,index);
        if (!visible(y,step))continue;
        AccessPoint *ap=&n->aps[index];
        bool saved=desk.cfg.ssid[0] && !strcmp(ap->ssid,desk.cfg.ssid);
        Ink color=saved?accent:CLOUD;
        card(10,y,sw-20,34,9,saved?tint:HEX(0x102039),saved?mix(tint,accent,110):SLATE);
        wifi_icon(29,mid,ap->rssi> -56?3:(ap->rssi> -76?2:1),color);
        crop_text(BODY,48,mid,sw-112,WHITE,ap->ssid);
        if (ap->encryption) {
            oval(sw-57,mid-2,3,4,1.3f,MUTED);pill(sw-62,mid-2,10,8,2,MUTED);
        }
        char rssi[8];snprintf(rssi,sizeof rssi,"%d",ap->rssi);
        label(SMALL,sw-19,mid,RIGHT,color,rssi);
    }
    int b=sh-NAV_H-40;
    if (!wide() && n->count>0) {
        char hint[56];snprintf(hint,sizeof hint,"%d / %d    ·    %d 个网络",
            desk.ui.list/rows+1,(n->count+rows-1)/rows,n->count);
        label(SMALL,sw/2,b-10,CENTER,MUTED,hint);
    }
    int w=(sw-20)/4;
    button(7,b,w,34,"扫描",A_SCAN,0,true);
    button(9+w,b,w,34,"手输",A_MANUAL,0,false);
    button(11+w*2,b,w,34,"上一页",A_PREV,0,false);
    button(13+w*3,b,w,34,"下一页",A_NEXT,0,false);
}
static void keyboard_page(void) {
    Ui *u=&desk.ui;
    bool secret=u->keyboard==K_PASS;
    heading(secret?"输入密码":"网络名称",true);
    int top=wide()?39:47;
    if(!wide() && secret)crop_text(SMALL,14,48,sw-28,CLOUD,u->edit_ssid);
    if (!wide())top=61;
    int h=wide()?32:40;
    card(7,top,sw-14,h,8,BASE,SLATE);
    if(visible(top,h)) {
        size_t n=strlen(u->input);
        char val[68];
        if (!n) strcpy(val,secret?(desk.ui.need_password?"请输入密码":"开放网络留空"):"输入 SSID");
        else if (secret&&!u->reveal) {memset(val,'*',n);val[n]=0;}
        else strcpy(val,u->input);
        const char *p=val;
        while (*p && text_width(BODY,p)>sw-87)p++;
        label(BODY,15,top+h/2,LEFT,n?WHITE:MUTED,p);
        if (secret) label(SMALL,sw-31,top+h/2,CENTER,accent,u->reveal?"隐藏":"显示");
        else label(SMALL,sw-20,top+h/2,RIGHT,MUTED,"32");
    }
    if (secret)area(sw-62,top,54,h,A_SHOW,0);
    int ky=top+h+5;
    int cell=(sw-4)/10;
    int left=(sw-cell*10)/2;
    int step=wide()?30:40;
    const char *caps=keycaps(u->key_mode);
    for(int i=0;caps[i] && i<40;i++){
        int x=left+(i%10)*cell,y=ky+(i/10)*step;
        area(x,y,cell,step,A_KEY,caps[i]);
        if(!visible(y,step))continue;
        char s[2]={caps[i],0};
        Ink fill=HEX(0x182d49);
        if (u->down && hit_at(u->last.x,u->last.y).arg==caps[i])fill=tint;
        pill(x+1,y+1,cell-2,step-3,5,fill);
        label(TITLE,x+cell/2,y+step/2,CENTER,i<10?accent:WHITE,s);
    }
    int y=ky+step*4+1;
    int space=(sw-8)/5;
    button(3,y,space-2,37,u->key_mode==1?"abc":"ABC",A_CASE,0,false);
    button(3+space,y,space-2,37,u->key_mode==2?"abc":"#+=",A_SYMBOL,0,false);
    button(3+space*2,y,space-2,37,"空格",A_KEY,' ',false);
    button(3+space*3,y,space-2,37,"删除",A_ERASE,0,false);
    button(3+space*4,y,sw-6-4*space,37,secret?"连接":"下一步",A_OK,0,true);
}
static void system_page(void) {
    heading("设备设置",false);
    const char *names[]={"方向","发光","北京时间","电脑设置","触摸屏","硬件状态"};
    const char *vals[]={direction_name(),theme_name(),"校准时间","开启热点","五点校准","查看详情"};
    const Action act[]={A_ROTATE,A_THEME,A_PAGE,A_AP,A_PAGE,A_PAGE};
    const int args[]={0,0,CLOCK_EDIT,0,CAL_TOUCH,DIAGNOSTICS};
    int step=wide()?49:74,top=wide()?43:48;
    int w=(sw-28)/2;
    for(int i=0;i<6;i++) {
        int x=10+(i%2)*(w+8),y=top+step*(i/2),h=step-6;
        area(x,y,w,h,act[i],args[i]);
        if (!visible(y,h))continue;
        card(x,y,w,h,11,i==3?tint:HEX(0x10233c),i==3?mix(tint,accent,100):HEX(0x243d5b));
        if (wide()){
            label(SMALL,x+10,y+13,LEFT,CLOUD,names[i]);
            label(BODY,x+10,y+31,LEFT,WHITE,vals[i]);
        }else {
            label(SMALL,x+11,y+19,LEFT,CLOUD,names[i]);
            label(BODY,x+11,y+44,LEFT,WHITE,vals[i]);
        }
        int xx=x+w-17,yy=y+h/2;
        if (i==1)disk(xx,yy,4,accent);
        else if(i==3)wifi_icon(xx,yy,3,accent);
        else {stroke(xx-1,yy-4,xx+3,yy,1.5f,accent);stroke(xx+3,yy,xx-1,yy+4,1.5f,accent);}
    }
}
static void setup(void) {
    Network *n=&desk.net;
    heading("电脑设置",true);
    int mid=sw/2;
    if(n->status==N_AP && n->setup){
        int y=wide()?51:61;
        label(SMALL,mid,y,CENTER,CLOUD,"电脑连接以下热点，再打开浏览器");
        const char *names[]={"名称","密码","地址","配对码"};
        const char *vals[]={n->ap_name,n->ap_key,"http://" SETUP_HOST,n->pin};
        int top=wide()?67:86,step=wide()?25:35;
        for(int i=0;i<4;i++){
            int yy=top+i*step;
            int left=wide()?33:12;
            if(i==3)pill(left,yy-1,sw-2*left,step+2,7,tint);
            label(BODY,left+9,yy+step/2,LEFT,CLOUD,names[i]);
            label(i==3?NUM:(i==2?BODY:TITLE),sw-left-9,yy+step/2,RIGHT,i==3?accent:WHITE,vals[i]);
        }
        int left=limit((int)((SETUP_MS-elapsed(n->ap_since))/1000),0,600);
        char hint[52];
        snprintf(hint,sizeof hint,"%02d:%02d 后自动关闭",left/60,left%60);
        label(SMALL,mid,wide()?181:247,CENTER,PEACH,hint);
        button(12,sh-46,sw-24,36,"关闭热点",A_BACK,0,true);
    }else{
        bool fail=n->status==N_NO_AT||n->status==N_AP_ERROR;
        int y=wide()?89:126;
        wifi_icon(mid,y-21,fail?0:3,accent);
        label(TITLE,mid,y+8,CENTER,fail?PEACH:WHITE,link_label());
        label(SMALL,mid,y+34,CENTER,CLOUD,fail?"检查 H2 的 3-5 与 4-6 跳帽":"启动期间会暂停家庭网络");
        button(12,sh-50,mid-17,36,"返回",A_BACK,0,false);
        button(mid+5,sh-50,mid-17,36,"重试",A_RETRY,0,true);
    }
}
static void clock_edit(void) {
    heading("北京时间",true);
    Date *d=&desk.ui.edit;
    int vals[]={d->year,d->month,d->day,d->hour,d->minute};
    const char *names[]={"年","月","日","时","分"};
    int w=(sw-12)/5,top=wide()?56:81;
    int step=wide()?44:58;
    for(int i=0;i<5;i++) {
        int x=(sw-w*5)/2+i*w;
        button(x+2,top,w-4,35,"+",A_CLOCK_FIELD,i+1,false);
        char s[8];snprintf(s,sizeof s,"%02d",vals[i]);
        label(TITLE,x+w/2,top+step+5,CENTER,WHITE,s);
        label(SMALL,x+w/2,top+step+24,CENTER,MUTED,names[i]);
        button(x+2,top+step*2,w-4,35,"-",A_CLOCK_FIELD,-i-1,false);
    }
    if (!wide()) label(SMALL,sw/2,253,CENTER,CLOUD,"联网后会自动同步北京时间");
    button(12,sh-46,sw-24,36,"保存时间",A_CLOCK_SET,0,true);
}
static void diagnostics(void) {
    heading("硬件状态",true);
    char uart[32],pressure[32];
    snprintf(uart,sizeof uart,"%s / %lu",desk.net.at?"AT":"--",(unsigned long)desk.net.baud);
    if (desk.baro.valid) snprintf(pressure,sizeof pressure,"%d.%d hPa",desk.baro.filtered_pa/100,desk.baro.filtered_pa/10%10);
    else strcpy(pressure,desk.baro.addr?"等待采样":"无应答");
    const char *l[]={"屏幕","MPU6050",mag_name(),baro_name(),"时钟","ESP-12F","IP 地址","配置存储"};
    const char *r[]={hw_panel(),desk.motion.imu?"在线":"离线",mag_status(),pressure,
        desk.rtc_ok?(desk.net.time_sync?"RTC + SNTP":"RTC / LSE"):(desk.clock_valid?"软件时钟":"待校时"),uart,
        desk.net.ip[0]?desk.net.ip:"--",desk.saved?"已校验":"未保存"};
    int step=wide()?18:27;
    area(0,(wide()?46:53)+step-8,sw,3*step,A_PAGE,SENSOR_TEST);
    for(int i=0;i<8;i++) {
        int y=(wide()?46:53)+step*i;
        if(!visible(y-10,step+1))continue;
        Face f=wide()?SMALL:BODY;
        label(f,16,y,LEFT,CLOUD,l[i]);
        label(f,sw-16,y,RIGHT,i==2?(desk.motion.mag?accent:PEACH):WHITE,r[i]);
        rect(15,y+step/2,sw-30,1,SLATE);
    }
    button(10,sh-46,sw/2-14,36,"传感器诊断",A_PAGE,SENSOR_TEST,true);
    button(sw/2+4,sh-46,sw/2-14,36,"忘记网络",A_PAGE,CONFIRM_FORGET,false);
}
static void sensor_test(void) {
    SensorInfo *s=&desk.sensor;
    Barometer *b=&desk.baro;
    heading("传感器诊断",true);
    int mid=sw/2;
    int top=wide()?51:57,step=wide()?18:26;
    char buf[80],list[34]={0};
    for (int i=0;i<s->count && i<8;i++) snprintf(list+3*i,4,"%02X ",s->found[i]);
    snprintf(buf,sizeof buf,"I2C  %s%s",s->count?list:"--",s->count>8?"...":"");
    label(BODY,mid,top,CENTER,accent,buf);
    if (s->bus!=3) snprintf(buf,sizeof buf,"PB6 SCL = %d     PB7 SDA = %d",s->bus>>1,s->bus&1);
    else if (!s->mpu) strcpy(buf,"MPU6050 无应答");
    else snprintf(buf,sizeof buf,"MPU %02X   6A=%02X  37=%02X   %s",s->mpu,s->user_ctrl,s->int_cfg,
            s->via_aux?"AUX":((s->int_cfg&2)&&!(s->user_ctrl&0x20)?"旁路开":"旁路关"));
    label(SMALL,mid,top+step,CENTER,CLOUD,buf);
    snprintf(buf,sizeof buf,"%s   %s",mag_name(),mag_status());
    label(BODY,mid,top+step*2,CENTER,desk.motion.mag?accent:PEACH,buf);
    if (s->addr) snprintf(buf,sizeof buf,"0x%02X   ID %02X   CTRL %02X   ST %02X",s->addr,s->id,s->ctrl,s->status);
    else strcpy(buf,"已查  0D  0C  2C  1E");
    label(SMALL,mid,top+step*3,CENTER,WHITE,buf);
    if (s->addr) snprintf(buf,sizeof buf,"X %d   Y %d   Z %d",s->raw[0],s->raw[1],s->raw[2]);
    else strcpy(buf,"磁场原始值   --");
    label(SMALL,mid,top+step*4,CENTER,CLOUD,buf);
    snprintf(buf,sizeof buf,"%s   %s   %lu 次",s->slow?"低速":"标准",s->via_aux?"MPU AUX":"PB6 / PB7",(unsigned long)s->samples);
    label(SMALL,mid,top+step*5,CENTER,MUTED,buf);
    if (b->addr) snprintf(buf,sizeof buf,"%s   0x%02X   ID %02X",baro_name(),b->addr,b->id);
    else strcpy(buf,"气压计   76 / 77   无应答");
    label(BODY,mid,top+step*6,CENTER,b->addr?WHITE:PEACH,buf);
    if (b->valid) snprintf(buf,sizeof buf,"%d.%d hPa    估算海拔 %d m",b->filtered_pa/100,b->filtered_pa/10%10,b->altitude_m);
    else strcpy(buf,"暂无气压读数");
    label(SMALL,mid,top+step*7,CENTER,b->valid?accent:MUTED,buf);
    button(10,sh-46,mid-14,36,"重新检测",A_RESCAN,0,true);
    button(mid+4,sh-46,mid-14,36,"返回罗盘",A_PAGE,COMPASS,false);
}
static void touch_cal(void) {
    int i=desk.ui.cal_index;
    Point p=target_point(i);
    char s[32];snprintf(s,sizeof s,"触摸校准    %d / 5",i+1);
    label(TITLE,120,89,CENTER,WHITE,s);
    label(BODY,120,116,CENTER,CLOUD,"用触控笔按住圆心后松开");
    label(SMALL,120,215,CENTER,MUTED,"按 K2 取消");
    oval(p.x,p.y,14,14,1,glint);
    oval(p.x,p.y,8,8,1.4f,accent);
    stroke(p.x-18,p.y,p.x+18,p.y,1,accent);stroke(p.x,p.y-18,p.x,p.y+18,1,accent);
    disk(p.x,p.y,2.4f,WHITE);
}
void panels(Page p) {
    switch(p) {
    case WIFI:wireless();break;
    case SYSTEM:system_page();break;
    case HOTSPOT:setup();break;
    case KEYBOARD:keyboard_page();break;
    case CLOCK_EDIT:clock_edit();break;
    case CAL_TOUCH:touch_cal();break;
    case DIAGNOSTICS:diagnostics();break;
    case SENSOR_TEST:sensor_test();break;
    case CONFIRM_FORGET:
        heading("忘记无线网络",true);
        label(TITLE,sw/2,sh/2-15,CENTER,WHITE,"要移除已保存的网络吗？");
        label(BODY,sw/2,sh/2+18,CENTER,CLOUD,"下次连接时需要重新输入密码");
        button(12,sh-55,sw/2-16,38,"取消",A_BACK,0,false);
        button(sw/2+4,sh-55,sw/2-16,38,"确认移除",A_FORGET,0,true);
        break;
    default:break;
    }
}
