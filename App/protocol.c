#include "protocol.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

bool quote_at(char *out,size_t space,const char *s) {
    if (!space) return false;
    while (*s) {
        if ((unsigned char)*s<32 || *s==127) return false;
        if (*s=='"' || *s=='\\' || *s==',') {
            if (space<3) return false;
            *out++='\\';space--;
        }
        if (space<2) return false;
        *out++=*s++;space--;
    }
    *out=0;
    return true;
}
bool scan_line(const char *s,AccessPoint *ap) {
    if (strncmp(s,"+CWLAP:(",8)) return false;
    char *tail;
    long auth=strtol(s+8,&tail,10);
    if (tail==s+8 || auth<0 || auth>15 || strncmp(tail,",\"",2)) return false;
    s=tail+2;
    unsigned n=0;
    while(*s && *s!='"') {
        if (*s=='\\' && (s[1]=='\\' || s[1]=='"' || s[1]==',')) s++;
        if (n>=32 || (uint8_t)*s<32 || *s==127) return false;
        ap->ssid[n++]=*s++;
    }
    ap->ssid[n]=0;
    if (!n || strncmp(s,"\",",2)) return false;
    long db=strtol(s+2,&tail,10);
    if (tail==s+2 || (*tail!=',' && *tail!=')') || db>0 || db< -127) return false;
    ap->rssi=(int)db;
    ap->encryption=(uint8_t)auth;
    return true;
}
void scan_add(AccessPoint *item) {
    Network *n=&desk.net;
    int pos=0;
    while(pos<n->count && strcmp(n->aps[pos].ssid,item->ssid)) pos++;
    if (pos<n->count && n->aps[pos].rssi>=item->rssi) return;
    if (pos>=MAX_AP) {
        if (item->rssi<=n->aps[MAX_AP-1].rssi) return;
        pos=MAX_AP-1;
    }
    if (pos==n->count) n->count++;
    while(pos>0 && n->aps[pos-1].rssi<item->rssi) {
        n->aps[pos]=n->aps[pos-1];pos--;
    }
    n->aps[pos]=*item;
}

static bool iequal_n(const char *s,const char *key,size_t n) {
    while(n--) if (tolower((unsigned char)*s++)!=tolower((unsigned char)*key++)) return false;
    return true;
}
/* The frame owner always appends a NUL byte, which is not part of its length. */
bool header_value(const char *h,const char *key,char *out,size_t cap) {
    size_t k=strlen(key);
    const char *s=strstr(h,"\r\n");
    while(s && s[2] && s[2]!='\r') {
        s+=2;
        const char *e=strstr(s,"\r\n");
        if (!e) return false;
        if ((size_t)(e-s)>k && s[k]==':' && iequal_n(s,key,k)) {
            s+=k+1;
            while(s<e && (*s==' ' || *s=='\t')) s++;
            while(e>s && (e[-1]==' ' || e[-1]=='\t')) e--;
            if ((size_t)(e-s)>=cap) return false;
            memcpy(out,s,(size_t)(e-s));out[e-s]=0;
            return true;
        }
        s=e;
    }
    return false;
}

static int length_value(const char *s,int max) {
    int n=0;
    if (!*s) return -1;
    while(*s) {
        if (*s<'0' || *s>'9') return -1;
        n=n*10+*s++-'0';
        if (n>max) return -1;
    }
    return n;
}
/* 0 means wait for more bytes, -1 means reject a bad or oversized request. */
int request_size(const char *buf,size_t n) {
    if (n>HTTP_RX_MAX || memchr(buf,0,n)) return -1;
    const char *end=strstr(buf,"\r\n\r\n");
    if (!end) return n==HTTP_RX_MAX?-1:0;
    int size=(int)(end-buf)+4;
    char val[96];
    if (header_value(buf,"Transfer-Encoding",val,sizeof val)) return -1;
    if (header_value(buf,"Content-Length",val,sizeof val)) {
        int len=length_value(val,HTTP_RX_MAX);
        if (len<0 || size+len>HTTP_RX_MAX) return -1;
        size+=len;
    } else if (!strncmp(buf,"POST ",5)) return -1;
    if (size<(int)n) return -1;
    return (size==(int)n)?size:0;
}

static int dechunk(char *dest,size_t len) {
    char *src=dest,*wr=dest,*end=dest+len;
    while (src<end) {
        char *line=strstr(src,"\r\n");
        if (!line || line==src || line-src>60) return -1;
        unsigned n=0;
        if (*src==';') return -1;
        for(;src<line && *src!=';';src++) {
            int c=tolower((unsigned char)*src);
            if (c>='0'&&c<='9') c-='0';
            else if (c>='a'&&c<='f') c-=('a'-10);
            else return -1;
            n=n*16+(unsigned)c;
            if (n>WEATHER_MAX) return -1;
        }
        src=line+2;
        if (end-src<(int)n+2 || src[n]!='\r' || src[n+1]!='\n') return -1;
        if (!n) {*wr=0;return (int)(wr-dest);}
        memmove(wr,src,n);
        wr+=n;
        src+=n+2;
    }
    return -1;
}

static const char *skip_ws(const char *s) {
    while (*s==' ' || *s=='\n' || *s=='\r' || *s=='\t') s++;
    return s;
}
static const char *field(const char *s,const char *key) {
    const char *p=strstr(s,key);
    if (!p) return NULL;
    p=skip_ws(p+strlen(key));
    if (*p!=':') return NULL;
    return skip_ws(p+1);
}
static bool decimal(const char *s,const char *key,int low,int high,int *out) {
    s=field(s,key);
    if (!s) return false;
    bool neg=*s=='-'; if(neg) s++;
    int x=0;
    if (*s<'0'||*s>'9') return false;
    while(*s>='0'&&*s<='9') {
        x=x*10+*s++-'0';
        if (x>10000) return false;
    }
    x*=10;
    if (*s=='.') {
        s++;
        if (*s<'0'||*s>'9') return false;
        x+=*s++-'0';
        if (*s>='5' && *s<='9') x++;
        while(*s>='0'&&*s<='9') s++;
    }
    s=skip_ws(s);
    if (*s!=',' && *s!='}') return false;
    if (neg) x=-x;
    if (x<low || x>high) return false;
    *out=x;
    return true;
}

/* RFC 7231 Date header, used only when the AT firmware lacks SNTP.
   The UI and RTC both use Beijing local time (UTC+8, no DST). */
static bool http_date(const char *s,Date *d) {
    if (strlen(s)!=29 || s[3]!=',' || strcmp(s+25," GMT")) return false;
    char tmp[25]="Mon Jan 01 00:00:00 2025";
    memcpy(tmp+4,s+8,3);
    memcpy(tmp+8,s+5,2);
    memcpy(tmp+11,s+17,8);
    memcpy(tmp+20,s+12,4);
    Date stamp;
    if (!parse_sntp(tmp,&stamp)) return false;
    int hour=stamp.hour+8;
    if (hour>=24) {
        int minute=stamp.minute,second=stamp.second;
        stamp.hour=23;stamp.minute=59;stamp.second=59;
        clock_step(&stamp);
        stamp.minute=minute;stamp.second=second;
        hour-=24;
    }
    stamp.hour=hour;
    if (!clock_valid(&stamp)) return false;
    *d=stamp;
    return true;
}

bool parse_weather(char *buf,size_t n,Weather *out,Date *server_time) {
    if (n<24 || n>WEATHER_MAX || memchr(buf,0,n) ||
       (strncmp(buf,"HTTP/1.1 200 ",13) && strncmp(buf,"HTTP/1.0 200 ",13))) return false;
    char *body=strstr(buf,"\r\n\r\n"),val[96];
    if (!body) return false;
    body+=4;
    size_t len=n-(size_t)(body-buf);
    if (header_value(buf,"Content-Encoding",val,sizeof val) && strcmp(val,"identity")) return false;
    if (header_value(buf,"Transfer-Encoding",val,sizeof val)) {
        if (strlen(val)!=7 || !iequal_n(val,"chunked",7) || dechunk(body,len)<0) return false;
    } else if (header_value(buf,"Content-Length",val,sizeof val) &&
        length_value(val,WEATHER_MAX)!=(int)len) return false;
    const char *current=field(body,"\"current\"");
    if (!current || *current!='{') return false;
    char *end=strchr(body+(current-body),'}');
    if (!end || !strchr(end+1,'}')) return false;
    end[1]=0;
    Weather w={0};
    int humid,day,code;
    if (!decimal(current,"\"temperature_2m\"",-800,650,&w.temp10)
        || !decimal(current,"\"relative_humidity_2m\"",0,1000,&humid)
        || !decimal(current,"\"weather_code\"",0,990,&code)
        || !decimal(current,"\"wind_speed_10m\"",0,1500,&w.wind10)
        || !decimal(current,"\"is_day\"",0,10,&day)
        || day%10 || code%10 || humid%10) return false;
    const char *iso=field(current,"\"time\"");
    if (!iso || iso[0]!='"' || strlen(iso)<18 || iso[17]!='"') return false;
    char stamp[17];
    memcpy(stamp,iso+1,16);stamp[16]=0;
    if (!parse_iso(stamp,&w.at)) return false;
    int msl;
    if (decimal(current,"\"pressure_msl\"",8500,11000,&msl)) w.msl_pa=msl*10;
    w.code=code/10;w.day=day!=0;w.humidity=humid/10;
    w.valid=true;w.received=desk.ms;
    *out=w;
    if (server_time) {
        memset(server_time,0,sizeof(*server_time));
        if (header_value(buf,"Date",val,sizeof val)) http_date(val,server_time);
    }
    return true;
}
