/* ESP8266 AT modem. A single in-flight command, asynchronous UART queues,
 * and byte counts for +IPD. Incoming HTTP bytes never pass through the AT
 * line parser. AP setup and Internet access are mutually exclusive. */
#include "platform.h"
#include "protocol.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

typedef enum {
    PROBE, ECHO, INFO, STORE, SERVER_OFF, CLOSE_ALL, LEAVE, MODE, DHCP,
    NORMAL_MODE, MUX, ACTIVE_RX, IPD_MODE, SET_AP, AP_IP, AP_DHCP, AP_VERIFY, SERVER_ON, SERVER_TMO,
    IDLE, SCAN_OPT, SCAN, JOIN, GET_IP, SNTP_CONFIG, SNTP_QUERY,
    WX_SNI, WX_CONNECT, WX_SEND, WX_WAIT, WX_CLOSE, WEB_SEND, WEB_CLOSE
} Cmd;
typedef struct {
    char buf[HTTP_RX_MAX+1];
    size_t size;
    uint32_t seen;
    bool ready, drop;
} Client;
typedef struct {
    Cmd op;
    bool waiting, prompt, modern, switch_mode, req_scan, req_join, req_weather;
    bool try_new, got_ip, sntp, plain, receiving, weather_done, overflow, ignore_line;
    uint8_t baud_index, probes, sntp_tries;
    uint32_t at, deadline, next_clock, next_weather, next_join, rx_since;
    char line[368], pending_ssid[33], pending_password[64];
    size_t used, payload_size;
    int rx_id, rx_left, serving;
    uint8_t payload[TX_BLOCK];
    char weather[WEATHER_MAX+1];
    size_t weather_len, sent;
    Client clients[5];
    Reply reply;
} Modem;
static Modem io;
static const uint32_t bauds[]={115200,9600,57600,38400,19200};
static const char request[]=
    "GET " WEATHER_PATH " HTTP/1.1\r\nHost: " WEATHER_HOST "\r\n"
    "User-Agent: Lumi-G474/1.0\r\nAccept: application/json\r\n"
    "Accept-Encoding: identity\r\nConnection: close\r\n\r\n";

static void schedule(Cmd op,uint32_t delay) {
    io.waiting=io.prompt=false;
    io.op=op;
    io.at=desk.ms+delay;
}
static void status(NetState s) {
    if (desk.net.status!=s) desk.ui.dirty=true;
    desk.net.status=s;
}
static void command(const char *s,uint32_t timeout) {
    char wire[284];
    int n=snprintf(wire,sizeof wire,"%s\r\n",s);
    if (n<0 || n>=(int)sizeof wire || !hw_send(wire,(size_t)n)) {
        io.at=desk.ms+10;return;
    }
    io.waiting=true;
    io.deadline=desk.ms+timeout;
}
static void disconnect(void) {
    Network *n=&desk.net;
    n->online=false;
    n->joined=false;
    io.got_ip=false;
    n->connected[0]=n->ip[0]=0;
    io.sntp=false;
    desk.ui.dirty=true;
}
static void reset_clients(void) {
    memset(io.clients,0,sizeof io.clients);
    io.serving=-1;
    io.sent=0;
}
static void clear_pending(void) {
    io.try_new=false;
    memset(io.pending_ssid,0,sizeof io.pending_ssid);
    memset(io.pending_password,0,sizeof io.pending_password);
}
static void configure(void) {
    io.switch_mode=false;
    disconnect();
    reset_clients();
    io.receiving=false;
    io.req_weather=false;
    io.next_join=desk.ms+1500;
    desk.net.scanning=false;
    status(desk.net.setup?N_AP_START:N_BOOT);
    schedule(SERVER_OFF,0);
}
static void restart(void) {
    io.waiting=false;
    io.used=0;io.rx_left=0;io.ignore_line=false;
    io.receiving=false;
    io.probes=0;
    io.modern=false;
    disconnect();
    reset_clients();
    desk.net.at=false;
    desk.net.scanning=false;
    status(desk.net.setup?N_AP_START:N_BOOT);
    hw_baud(bauds[io.baud_index]);
    desk.net.baud=bauds[io.baud_index];
    schedule(PROBE,850);
}
void net_init(void) {
    memset(&io,0,sizeof io);
    memset(&desk.net,0,sizeof desk.net);
    restart();
}
void net_overrun(void) {
    hw_log("ESP RX overflow: resync");
    restart();
}
void net_scan(void) {
    if (desk.net.setup || desk.net.scanning) return;
    io.req_scan=true;
    desk.net.scanning=true;
    desk.ui.list=0;
    if (!desk.net.at && desk.net.status==N_NO_AT) io.at=desk.ms;
    desk.ui.dirty=true;
}
bool net_join(const char *ssid,const char *password) {
    if (!ssid[0] || !valid_text(ssid,32) || !valid_password(password) || desk.net.setup ||
        io.op==JOIN || io.op==GET_IP) return false;
    char a[65],b[127];
    if (!quote_at(a,sizeof a,ssid) || !quote_at(b,sizeof b,password)) return false;
    clear_pending();
    strcpy(io.pending_ssid,ssid);strcpy(io.pending_password,password);
    io.req_join=true;io.try_new=true;
    status(N_JOIN);
    desk.ui.dirty=true;
    return true;
}
void net_forget(void) {
    Config cfg=desk.cfg;
    memset(cfg.ssid,0,sizeof cfg.ssid);memset(cfg.password,0,sizeof cfg.password);
    if (!save_config(&cfg)) {notice("保存失败");return;}
    io.req_join=io.req_scan=false;
    clear_pending();
    io.switch_mode=true;
    disconnect();
    notice("已忘记网络");
}
void net_refresh(void) {
    if (!desk.net.online || desk.net.setup) {notice("请先连接网络");return;}
    io.req_weather=true;
    desk.net.wx=W_BUSY;
    desk.ui.dirty=true;
}
void net_setup(bool on) {
    Network *n=&desk.net;
    if (on==n->setup) return;
    memset(n->ap_key,0,sizeof n->ap_key);
    memset(n->pin,0,sizeof n->pin);
    if (on) {
        static const char alphabet[]="23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
        uint32_t a,b,id,pin;
        if (!hw_entropy(&a) || !hw_entropy(&b) || !hw_entropy(&id) || !hw_entropy(&pin)) {
            status(N_AP_ERROR);notice("随机源不可用，请重试");return;
        }
        for(int i=0;i<6;i++) {
            n->ap_key[i]=alphabet[a&31U];a>>=5;
            n->ap_key[i+6]=alphabet[b&31U];b>>=5;
        }
        snprintf(n->ap_name,sizeof n->ap_name,"LUMI-%04X",(unsigned)(id&65535U));
        snprintf(n->pin,sizeof n->pin,"%06u",(unsigned)(pin%1000000U));
        n->ap_since=desk.ms;
        portal_reset();
    }
    n->setup=on;
    io.req_scan=io.req_join=io.req_weather=false;
    clear_pending();
    io.switch_mode=true;
    disconnect();
    status(on?N_AP_START:N_BOOT);
    desk.ui.dirty=true;
}

static void weather_retry(WeatherStatus why) {
    io.receiving=false;
    if (!io.plain && ALLOW_WEATHER_HTTP && why==W_CONN && desk.net.online) {
        io.plain=true;
        schedule(WX_CONNECT,300);
        return;
    }
    desk.net.wx=why;
    io.next_weather=desk.ms+180000U;
    desk.ui.dirty=true;
    schedule(IDLE,100);
}
static void weather_deliver(void) {
    io.receiving=false;
    Weather result;
    Date header={0};
    if (io.overflow || !io.weather_len || !parse_weather(io.weather,io.weather_len,&result,&header)) {
        weather_retry(io.weather_len?W_FORMAT:W_CONN);
        return;
    }
    desk.weather=result;
    if (!desk.clock_valid && clock_valid(&header)) set_time(&header);
    desk.net.wx=W_OK;
    desk.ui.dirty=true;
    io.next_weather=desk.ms+(uint32_t)desk.cfg.weather_mins*60000;
    hw_log(io.plain?"WX update (HTTP public data)":"WX update (SSL)");
    schedule(IDLE,80);
}

static void start_payload(int link) {
    char cmd[48];
    snprintf(cmd,sizeof cmd,"AT+CIPSEND=%d,%u",link,(unsigned)io.payload_size);
    command(cmd,4500);
    io.prompt=io.waiting;
}
static void web_chunk(void) {
    Reply *r=&io.reply;
    size_t size=r->size+r->header_len;
    size_t n=size-io.sent;
    if (n>TX_BLOCK) n=TX_BLOCK;
    for(size_t i=0;i<n;i++) {
        size_t pos=io.sent+i;
        io.payload[i]=pos<r->header_len?(uint8_t)r->header[pos]:
                      ((const uint8_t*)r->body)[pos-r->header_len];
    }
    io.payload_size=n;
    start_payload(io.serving);
}
static void serve(void) {
    for (int i=0;i<5;i++) {
        Client *c=&io.clients[i];
        if (c->drop || (c->size && !c->ready && elapsed(c->seen)>5500)) {
            io.serving=i;schedule(WEB_CLOSE,0);return;
        }
        if (!c->ready) continue;
        io.serving=i;
        portal_request(c->buf,c->size,&io.reply);
        memset(c,0,sizeof *c);
        io.sent=0;
        schedule(WEB_SEND,0);return;
    }
}
static void idle(void) {
    Network *n=&desk.net;
    if (n->setup) {if (n->status==N_AP) serve();return;}
    if (io.req_scan) {
        io.req_scan=false;
        n->count=0;n->scanning=true;
        desk.ui.list=0;
        status(N_SCAN);schedule(SCAN_OPT,0);
    } else if (io.req_join || (!n->online && desk.cfg.ssid[0] && due(io.next_join))) {
        io.req_join=false;disconnect();
        status(N_JOIN);schedule(JOIN,0);
    } else if (n->online) {
        if (io.sntp && due(io.next_clock)) schedule(SNTP_QUERY,0);
        else if (io.req_weather || due(io.next_weather)) {
            io.req_weather=false;
            io.plain=false;n->wx=W_BUSY;
            desk.ui.dirty=true;
            schedule(WX_SNI,0);
        }
    }
}
static void run(void) {
    char s[272];
    Network *n=&desk.net;
    const char *cur=io.modern?"":"_CUR";
    switch(io.op) {
    case PROBE:command("AT",620);break;
    case ECHO:command("ATE0",1200);break;
    case INFO:command("AT+GMR",1200);break;
    case STORE:command("AT+SYSSTORE=0",1200);break;
    case SERVER_OFF:command("AT+CIPSERVER=0",1500);break;
    case CLOSE_ALL:command("AT+CIPCLOSE=5",2000);break;
    case LEAVE:command("AT+CWQAP",2500);break;
    case MODE:snprintf(s,sizeof s,"AT+CWMODE%s=%d",cur,n->setup?2:1);command(s,4000);break;
    case DHCP:command(io.modern?"AT+CWDHCP=1,1":"AT+CWDHCP_CUR=1,1",1500);break;
    case NORMAL_MODE:command("AT+CIPMODE=0",1300);break;
    case MUX:command("AT+CIPMUX=1",1700);break;
    case ACTIVE_RX:command("AT+CIPRECVMODE=0",1400);break;
    case IPD_MODE:command("AT+CIPDINFO=0",1300);break;
    case SET_AP:
        snprintf(s,sizeof s,"AT+CWSAP%s=\"%s\",\"%s\",6,3,1,0",cur,n->ap_name,n->ap_key);
        command(s,4500);break;
    case AP_IP:
        snprintf(s,sizeof s,"AT+CIPAP%s=\"" SETUP_HOST "\"",cur);command(s,2200);break;
    /* Setting a static SoftAP address can disable DHCP. Enable it last and
       verify the actual AP address before exposing the configuration form. */
    case AP_DHCP:command(io.modern?"AT+CWDHCP=1,2":"AT+CWDHCP_CUR=0,1",2000);break;
    case AP_VERIFY:n->ip[0]=0;command("AT+CIFSR",2500);break;
    case SERVER_ON:command("AT+CIPSERVER=1,80",2500);break;
    case SERVER_TMO:command("AT+CIPSTO=15",1500);break;
    case IDLE:idle();break;
    case SCAN_OPT:command("AT+CWLAPOPT=1,31",1600);break;
    case SCAN:command("AT+CWLAP",20000);break;
    case JOIN:{
        char a[65],b[127];
        const char *ssid=io.try_new?io.pending_ssid:desk.cfg.ssid;
        const char *pass=io.try_new?io.pending_password:desk.cfg.password;
        if (!*ssid || !quote_at(a,sizeof a,ssid) || !quote_at(b,sizeof b,pass)) {
            status(N_IDLE);clear_pending();schedule(IDLE,200);break;
        }
        snprintf(s,sizeof s,"AT+CWJAP%s=\"%s\",\"%s\"",cur,a,b);
        command(s,30000);
        break;
    }
    case GET_IP:command("AT+CIFSR",2500);break;
    case SNTP_CONFIG:command("AT+CIPSNTPCFG=1,8,\"ntp.aliyun.com\",\"ntp.tencent.com\",\"pool.ntp.org\"",2500);break;
    case SNTP_QUERY:command("AT+CIPSNTPTIME?",3000);break;
    case WX_SNI:command("AT+CIPSSLCSNI=4,\"" WEATHER_HOST "\"",1500);break;
    case WX_CONNECT:
        io.receiving=true;io.weather_done=false;io.overflow=false;
        io.weather_len=0;io.weather[0]=0;
        command(io.plain?"AT+CIPSTART=4,\"TCP\",\"" WEATHER_HOST "\",80":
                       "AT+CIPSTART=4,\"SSL\",\"" WEATHER_HOST "\",443",16000);
        break;
    case WX_SEND:
        io.payload_size=sizeof request-1;
        memcpy(io.payload,request,io.payload_size);
        start_payload(4);break;
    case WX_WAIT:
        if (io.weather_done) weather_deliver();
        else if (io.overflow || due(io.deadline)) schedule(WX_CLOSE,0);
        break;
    case WX_CLOSE:command("AT+CIPCLOSE=4",2000);break;
    case WEB_SEND:
        if (io.serving<0) {schedule(IDLE,0);break;}
        web_chunk();break;
    case WEB_CLOSE:
        if (io.serving<0) {schedule(IDLE,0);break;}
        snprintf(s,sizeof s,"AT+CIPCLOSE=%d",io.serving);command(s,1800);break;
    }
}
static void join_failed(void) {
    bool tried=io.try_new;
    clear_pending();
    disconnect();
    status(tried?N_REJECT:N_LOST);
    io.next_join=desk.ms+(tried?20000U:35000U);
    schedule(IDLE,200);
}
static void finish(bool ok) {
    Network *n=&desk.net;
    Cmd op=io.op;
    io.waiting=false;io.prompt=false;
    if (io.switch_mode && n->at) {configure();return;}
    switch(op) {
    case PROBE:
        if (ok) {
            n->at=true;io.probes=0;
            io.switch_mode=false;
            hw_log("ESP AT ready");
            schedule(ECHO,30);
        } else {
            if (++io.probes>=2) {
                io.probes=0;
                io.baud_index=(uint8_t)((io.baud_index+1)%COUNT(bauds));
                n->baud=bauds[io.baud_index];
                hw_baud(n->baud);
                if (!io.baud_index) {
                    status(N_NO_AT);n->scanning=false;
                    schedule(PROBE,6500);break;
                }
            }
            schedule(PROBE,100);
        }
        break;
    case ECHO:schedule(INFO,25);break;
    case INFO:schedule(STORE,25);break;
    case STORE:io.modern=ok;configure();break;
    case SERVER_OFF:schedule(CLOSE_ALL,30);break;
    case CLOSE_ALL:schedule(LEAVE,30);break;
    case LEAVE:schedule(MODE,50);break;
    case MODE:
        if (!ok && !io.modern) {io.modern=true;schedule(MODE,70);}
        else if (!ok) {status(n->setup?N_AP_ERROR:N_NO_AT);schedule(PROBE,5000);}
        else schedule(n->setup?NORMAL_MODE:DHCP,40);
        break;
    case DHCP:schedule(NORMAL_MODE,35);break;
    case NORMAL_MODE:schedule(MUX,35);break;
    case MUX:
        if (!ok) {status(n->setup?N_AP_ERROR:N_NO_AT);schedule(PROBE,5000);}
        else schedule(ACTIVE_RX,40);
        break;
    case ACTIVE_RX:schedule(IPD_MODE,20);break;
    case IPD_MODE:
        if (n->setup) schedule(SET_AP,20);
        else {status(N_IDLE);io.next_join=desk.ms;schedule(IDLE,30);}
        break;
    case SET_AP:case AP_IP:case AP_DHCP:case AP_VERIFY:case SERVER_ON:
        if (!ok || (op==AP_VERIFY && strcmp(n->ip,SETUP_HOST))) {
            status(N_AP_ERROR);schedule(SERVER_OFF,5000);
        } else if (op==SET_AP) schedule(AP_IP,80);
        else if (op==AP_IP) schedule(AP_DHCP,80);
        else if (op==AP_DHCP) schedule(AP_VERIFY,80);
        else if (op==AP_VERIFY) schedule(SERVER_ON,80);
        else schedule(SERVER_TMO,80);
        break;
    case SERVER_TMO:
        status(N_AP);strcpy(n->ip,SETUP_HOST);schedule(IDLE,0);break;
    case SCAN_OPT:schedule(SCAN,50);break;
    case SCAN:
        n->scanning=false;
        status(n->online?N_ONLINE:N_IDLE);
        if (!ok && desk.ui.page==WIFI) notice("扫描失败，请重试");
        schedule(IDLE,80);break;
    case JOIN:
        if (!ok) join_failed();
        else schedule(GET_IP,250);
        break;
    case GET_IP:
        if (!io.got_ip && (!ok || !n->ip[0])) {join_failed();break;}
        if (io.try_new) {
            Config cfg=desk.cfg;
            strcpy(cfg.ssid,io.pending_ssid);strcpy(cfg.password,io.pending_password);
            if (!save_config(&cfg)) notice("已连接，保存失败");
            strcpy(n->connected,io.pending_ssid);
            clear_pending();
        } else strcpy(n->connected,desk.cfg.ssid);
        n->online=n->joined=true;
        status(N_ONLINE);
        io.next_weather=desk.ms+1800;
        io.sntp_tries=0;
        schedule(SNTP_CONFIG,50);break;
    case SNTP_CONFIG:io.sntp=ok;io.next_clock=desk.ms+1400;schedule(IDLE,50);break;
    case SNTP_QUERY:
        io.next_clock=desk.ms+(io.sntp_tries>=4?21600000U:9000U);
        if (io.sntp_tries<4) io.sntp_tries++;
        schedule(IDLE,30);break;
    case WX_SNI:schedule(WX_CONNECT,45);break;
    case WX_CONNECT:
        if (!ok) schedule(WX_CLOSE,80);
        else schedule(WX_SEND,30);
        break;
    case WX_SEND:
        if (!ok) schedule(WX_CLOSE,50);
        else {io.deadline=desk.ms+10500;schedule(WX_WAIT,0);}
        break;
    case WX_CLOSE:weather_deliver();break;
    case WEB_SEND:
        io.sent+=io.payload_size;
        if (!ok || io.serving<0 || io.sent>=io.reply.header_len+io.reply.size)
            schedule(WEB_CLOSE,20);
        else schedule(WEB_SEND,12);
        break;
    case WEB_CLOSE:
        if (io.serving>=0) memset(&io.clients[io.serving],0,sizeof(Client));
        io.serving=-1;schedule(IDLE,5);break;
    default:schedule(IDLE,50);break;
    }
}

static void line_received(const char *s) {
    Network *n=&desk.net;
    if (!*s) return;
    if (!strcmp(s,"ready")) {restart();return;}
    if (!strcmp(s,"WIFI DISCONNECT")) {
        if (n->online) {
            disconnect();
            status(N_LOST);
            io.next_join=desk.ms+5500;
        }
        return;
    }
    if (!strcmp(s,"WIFI GOT IP")) {io.got_ip=true;return;}
    if (s[0]>='0' && s[0]<='4' && s[1]==',') {
        int id=s[0]-'0';
        if (!strcmp(s+2,"CLOSED")) {
            if (io.receiving && id==4) io.weather_done=true;
            if (n->setup) {
                memset(&io.clients[id],0,sizeof(Client));
                if (io.serving==id) io.serving=-1;
            }
        } else if (!strcmp(s+2,"CONNECT") && n->setup) {
            memset(&io.clients[id],0,sizeof(Client));
        }
        return;
    }
    if (!io.waiting) return;
    if (io.op==AP_VERIFY && !strcmp(s,"+CIFSR:APIP,\"" SETUP_HOST "\"")) {
        strcpy(n->ip,SETUP_HOST);
        return;
    }
    if (io.op==SCAN) {
        AccessPoint ap={0};
        if (scan_line(s,&ap)) {scan_add(&ap);desk.ui.dirty=true;return;}
    }
    if (io.op==GET_IP && !strncmp(s,"+CIFSR:STAIP,\"",14)) {
        const char *e=strchr(s+14,'"');
        if (e && e>s+14 && e-(s+14)<16 && strncmp(s+14,"0.0.0.0\"",8)) {
            size_t len=(size_t)(e-s-14);memcpy(n->ip,s+14,len);n->ip[len]=0;
        }
        return;
    }
    if (io.op==SNTP_QUERY && !strncmp(s,"+CIPSNTPTIME:",13)) {
        Date d;
        if (parse_sntp(s+13,&d) && set_time(&d)) {
            n->time_sync=true;io.sntp_tries=4;
            hw_log("RTC sync UTC+8");
        }
        return;
    }
    if (io.op==INFO && (!strncmp(s,"AT version:",11) || !strncmp(s,"SDK version:",12))) hw_log(s);
    if (!strcmp(s,"OK")) {
        if (io.op!=WX_SEND && io.op!=WEB_SEND) finish(true);
    } else if (!strcmp(s,"SEND OK")) {
        if ((io.op==WX_SEND || io.op==WEB_SEND) && !io.prompt) finish(true);
    } else if (!strcmp(s,"ERROR") || !strcmp(s,"FAIL") || !strcmp(s,"SEND FAIL") ||
              !strncmp(s,"busy ",5) || !strcmp(s,"link is not valid")) finish(false);
}

static void consume(uint8_t b) {
    if (io.receiving && io.rx_id==4) {
        if (io.weather_len<WEATHER_MAX) io.weather[io.weather_len++]=(char)b;
        else io.overflow=true;
        io.weather[io.weather_len]=0;
    } else if (desk.net.setup && desk.net.status==N_AP && io.rx_id!=io.serving) {
        Client *c=&io.clients[io.rx_id];
        c->seen=desk.ms;
        if (!c->drop && !c->ready && c->size<HTTP_RX_MAX) {
            c->buf[c->size++]=(char)b;
            if (io.rx_left==1) {
                c->buf[c->size]=0;
                int size=request_size(c->buf,c->size);
                c->ready=size>0;c->drop=size<0;
            }
        } else c->drop=true;
    }
    io.rx_left--;
}
void net_feed(uint8_t b) {
    io.rx_since=desk.ms;
    if (io.rx_left) {consume(b);return;}
    if (b=='>' && io.waiting && io.prompt) {
        io.used=0;
        if (!hw_send(io.payload,io.payload_size)) {restart();return;}
        io.prompt=false;
        io.deadline=desk.ms+5500;
        return;
    }
    if (b=='\r') return;
    if (b=='\n') {
        io.line[io.used]=0;
        if (!io.ignore_line) line_received(io.line);
        io.used=0;io.ignore_line=false;
        return;
    }
    if (io.ignore_line || (!io.used && b==' ')) return;
    if (b==':' && io.used>=8 && !memcmp(io.line,"+IPD,",5)) {
        io.line[io.used]=0;
        if (io.line[5]>='0' && io.line[5]<='4' && io.line[6]==',') {
            char *e;
            long len=strtol(io.line+7,&e,10);
            if (!*e && len>0 && len<=65535) {
                io.rx_id=io.line[5]-'0';io.rx_left=(int)len;io.used=0;
                return;
            }
        }
        restart();return;
    }
    if (io.used>=sizeof io.line-1 || !b) {io.ignore_line=true;return;}
    io.line[io.used++]=(char)b;
}

void net_tick(void) {
    if (desk.net.setup && elapsed(desk.net.ap_since)>=SETUP_MS) {
        net_setup(false);
        if (desk.ui.page==HOTSPOT) {go(SYSTEM);notice("热点已自动关闭");}
    }
    if (io.rx_left && elapsed(io.rx_since)>3000) {restart();return;}
    if (io.waiting && due(io.deadline)) {finish(false);return;}
    if (io.waiting || io.rx_left) return;
    if (io.switch_mode && desk.net.at) {configure();return;}
    if (due(io.at)) run();
}
