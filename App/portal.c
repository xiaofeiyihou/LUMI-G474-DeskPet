#include "platform.h"
#include "protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "portal_gz.h"

static unsigned failures;
static uint32_t locked_at;
void portal_reset(void) { failures=0;locked_at=0; }

static void send_reply(Reply *r,int code,const char *type,const void *body,size_t len,bool gzip) {
    r->body=body;
    r->size=len;
    const char *reason=code==200?"OK":(code==403?"Forbidden":(code==404?"Not Found":(code==429?"Too Many Requests":"Bad Request")));
    int n=snprintf(r->header,sizeof r->header,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
        "Connection: close\r\nCache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n"
        "Referrer-Policy: no-referrer\r\n%s\r\n",code,reason,type,(unsigned)len,
        gzip?"Content-Encoding: gzip\r\n":"");
    r->header_len=n>0 && n<(int)sizeof r->header?(size_t)n:0;
}
static void message(Reply *r,int code,const char *body) {
    send_reply(r,code,"application/json;charset=utf-8",body,strlen(body),false);
}
static void bad(Reply *r) {message(r,400,"{\"error\":\"检查输入内容与长度\"}");}
static int nibble(char c) {
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}
/* Exact field names, one value per field. No truncation or control bytes. */
static bool form(const char *s,const char *key,char *out,size_t room) {
    size_t k=strlen(key);
    bool found=false;
    while(*s) {
        const char *end=strchr(s,'&');
        if (!end) end=s+strlen(s);
        if ((size_t)(end-s)>k && s[k]=='=' && !memcmp(s,key,k)) {
            if (found) return false;
            found=true;
            s+=k+1;
            while(s<end) {
                int c=(unsigned char)*s++;
                if (c=='+') c=' ';
                else if (c=='%') {
                    if (end-s<2 || nibble(s[0])<0 || nibble(s[1])<0) return false;
                    c=16*nibble(*s)+nibble(s[1]);s+=2;
                }
                if (room<2 || c<32 || c==127) return false;
                *out++=(char)c;room--;
            }
            *out=0;
        }
        s=end+(*end!=0);
    }
    return found;
}
static bool num(const char *s,const char *key,int min,int max,int *v) {
    char tmp[8],*e;
    if (!form(s,key,tmp,sizeof tmp) || !*tmp) return false;
    long n=strtol(tmp,&e,10);
    if (*e || n<min || n>max) return false;
    *v=(int)n;
    return true;
}
static void escape(char *dst,const char *src) {
    while(*src) {
        if (*src=='\\' || *src=='"') *dst++='\\';
        *dst++=*src++;
    }
    *dst=0;
}
static void read_status(Reply *r) {
    Config *c=&desk.cfg;
    char ssid[65],name[25];
    escape(ssid,c->ssid);escape(name,c->name);
    Date d=desk.clock;
    int n=snprintf(r->data,sizeof r->data,
        "{\"name\":\"%s\",\"ssid\":\"%s\",\"rot\":%u,\"theme\":%u,\"mount\":%u,"
        "\"mag\":%u,\"decl\":%d,\"mins\":%u,\"dim\":%u,\"imu\":%d,\"compass\":%d,"
        "\"cal\":%d,\"valid\":%d,\"rtc\":%d,\"time\":\"%04d-%02d-%02dT%02d:%02d:%02d\","
        "\"part\":\"%s\",\"magstate\":\"%s\",\"baro\":\"%s\",\"pa\":%d,\"alt\":%d,"
        "\"qnh\":%lu,\"ref\":%d,\"left\":%u}",name,ssid,c->rotation,c->theme,c->mount,c->mag_map,
        c->declination10,c->weather_mins,c->dim_mins,desk.motion.imu,desk.motion.mag,
        c->mag_ok,desk.clock_valid,desk.rtc_ok,d.year,d.month,d.day,d.hour,d.minute,d.second,
        mag_name(),mag_status(),baro_name(),desk.baro.valid?desk.baro.filtered_pa:0,
        desk.baro.valid?desk.baro.altitude_m:0,(unsigned long)c->qnh_pa,desk.baro.reference_pa,
        (unsigned)((SETUP_MS-elapsed(desk.net.ap_since))/1000));
    if (n<=0 || n>=(int)sizeof r->data) {bad(r);return;}
    message(r,200,r->data);
}
static bool profile_form(const char *s,Config *cfg) {
    int rot,theme,mount,map,decl,mins,dim;
    if (!form(s,"name",cfg->name,sizeof cfg->name) || !*cfg->name ||
        !num(s,"rot",0,4,&rot) || !num(s,"theme",0,2,&theme) ||
        !num(s,"mount",0,3,&mount) || !num(s,"mag",0,15,&map) ||
        !num(s,"decl",-1800,1800,&decl) || !num(s,"mins",15,60,&mins) ||
        !num(s,"dim",0,60,&dim)) return false;
    for (const char *p=cfg->name;*p;p++)
        if ((unsigned char)*p>126) return false;
    if (cfg->mount!=mount) cfg->zero_mg[0]=cfg->zero_mg[1]=0;
    if (strstr(s,"&qnh=") || !strncmp(s,"qnh=",4)) {
        int pa;
        if (!num(s,"qnh",0,110000,&pa) || (pa && pa<85000)) return false;
        cfg->qnh_pa=(uint32_t)pa;
    }
    cfg->rotation=(uint8_t)rot;
    cfg->theme=(uint8_t)theme;
    cfg->mount=(uint8_t)mount;
    cfg->mag_map=(uint8_t)map;
    cfg->declination10=(int16_t)decl;
    cfg->weather_mins=(uint8_t)mins;
    cfg->dim_mins=(uint8_t)dim;
    return valid_config(cfg);
}
void portal_request(char *buf,size_t len,Reply *r) {
    memset(r,0,sizeof *r);
    if (!desk.net.setup || desk.net.status!=N_AP || elapsed(desk.net.ap_since)>=SETUP_MS) {
        message(r,403,"{\"error\":\"请重新开启热点\"}");return;
    }
    if (request_size(buf,len)<=0) {bad(r);return;}
    if (!strncmp(buf,"GET / HTTP/1.",13)) {
        send_reply(r,200,"text/html;charset=utf-8",portal_gz,sizeof portal_gz,true);
        return;
    }
    if (strncmp(buf,"POST /api/ HTTP/1.",18)) {
        message(r,404,"{}");return;
    }
    char value[96];
    if (!header_value(buf,"Host",value,sizeof value) ||
        (strcmp(value,SETUP_HOST) && strcmp(value,SETUP_HOST ":80")) ||
        !header_value(buf,"X-Lumi",value,sizeof value) || strcmp(value,"1") ||
        !header_value(buf,"Content-Type",value,sizeof value) ||
        strncmp(value,"application/x-www-form-urlencoded",33)) {bad(r);return;}
    if (failures>=5) {
        if (elapsed(locked_at)<60000) {
            message(r,429,"{\"error\":\"请等待一分钟再试\"}");return;
        }
        failures=0;
    }
    const char *s=strstr(buf,"\r\n\r\n")+4;
    char pin[7],action[12];
    if (!form(s,"pin",pin,sizeof pin) || strlen(pin)!=6 ||
        !desk.net.pin[0] || memcmp(pin,desk.net.pin,6)) {
        failures++;locked_at=desk.ms;
        message(r,403,"{\"error\":\"请核对屏幕上的配对码\"}");return;
    }
    failures=0;
    if (!form(s,"action",action,sizeof action)) {bad(r);return;}
    if (!strcmp(action,"read")) {read_status(r);return;}
    Config cfg=desk.cfg;
    if (!strcmp(action,"profile")) {
        if (!profile_form(s,&cfg)) {bad(r);return;}
    } else if (!strcmp(action,"wifi")) {
        if (!form(s,"ssid",cfg.ssid,sizeof cfg.ssid) || !*cfg.ssid ||
            !form(s,"password",cfg.password,sizeof cfg.password) || !valid_config(&cfg)) {bad(r);return;}
    } else if (!strcmp(action,"forget")) {
        memset(cfg.ssid,0,sizeof cfg.ssid);memset(cfg.password,0,sizeof cfg.password);
    } else if (!strcmp(action,"time")) {
        Date d;
        if (!form(s,"time",value,sizeof value) || !parse_iso(value,&d) || !set_time(&d)) {bad(r);return;}
        desk.net.time_sync=false;
        read_status(r); return;
    } else {bad(r);return;}
    if (!save_config(&cfg)) {message(r,400,"{\"error\":\"写入失败，原配置已保留\"}");return;}
    if (cfg.rotation!=AUTO_ROT) rotate_to(cfg.rotation);
    desk.motion.heading=false;
    motion_reproject();baro_update();
    read_status(r);
}
