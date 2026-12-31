#include "platform.h"
#include "controls.h"
#include "barometer.h"
#include "protocol.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

static int assertions;
#define CHECK(x) do{assertions++;if(!(x)){fprintf(stderr,"FAIL %s:%d: %s [%s]\n",__FILE__,__LINE__,#x,last);exit(1);}}while(0)
static char last[1025];
static union {uint64_t align;uint8_t slot[2][SLOT_LEN];} storage;
static bool write_fail;
static int writes;
static uint32_t baud;
static size_t last_n;
static Date rtc;
static int entropy;
static bool no_rng;
static unsigned frames;
bool hw_read_time(Date *d){*d=rtc;return clock_valid(&rtc);}
bool hw_set_time(const Date *d){rtc=*d;return true;}
bool hw_entropy(uint32_t *p){*p=0x8c45c12u+(++entropy)*37u;return !no_rng;}
void hw_light(bool on){(void)on;}
void hw_rotate(int r){(void)r;}
void hw_flush(int x,int y,int w,int h,const uint16_t *buf) {
    CHECK(x>=0&&w>0&&y>=0&&h>0&&x+w<=desk.ui.width&&y+h<=desk.ui.height&&buf);
    frames++;
}
void hw_baud(uint32_t b){baud=b;}
bool hw_send(const void *payload,size_t n){
    CHECK(!last_n && n<=1024);
    memcpy(last,payload,n);last[n]=0;last_n=n;return true;
}
void hw_log(const char *s){(void)s;}
const char *hw_panel(void){return "TEST";}
const void *hw_slot(unsigned s){return storage.slot[s];}
bool hw_store(unsigned s,const void *p,size_t n){
    CHECK(s<2 && n<=2048 && (n%8)==0);
    writes++;
    memset(storage.slot[s],0xff,SLOT_LEN);
    memcpy(storage.slot[s],p,write_fail?n/2:n);
    return !write_fail;
}
#ifdef NO_DISPLAY
void redraw(void){desk.ui.dirty=true;}
void render(void){}
#endif
static void reset(void){
    memset(&storage,0xff,sizeof storage);memset(&rtc,0,sizeof rtc);
    write_fail=false;writes=0;last_n=0;last[0]=0;
    desk_init(0);
}

static void test_storage(void){
    reset();CHECK(desk.cfg.rotation==AUTO_ROT && !desk.saved);
    Config c=desk.cfg;
    strcpy(c.ssid,"home");strcpy(c.password,"password");
    CHECK(save_config(&c) && writes==1);
    CHECK(save_config(&c) && writes==1);
    c.theme=2;write_fail=true;CHECK(!save_config(&c));cfg_load();
    CHECK(desk.cfg.theme==0 && !strcmp(desk.cfg.ssid,"home"));
    write_fail=false;CHECK(save_config(&c));
    cfg_load();CHECK(desk.cfg.theme==2);
    storage.slot[1][32]^=1;cfg_load();CHECK(desk.cfg.theme==0);
    c.mount=6;CHECK(!save_config(&c));
    c.mount=0;c.touch[1]=NAN;CHECK(!save_config(&c));
    CHECK(!valid_password("short") && valid_password("") && !valid_password("abcdefg\nh"));
    puts("  PASS config CRC, interrupted write, range guards and wear avoidance");
}
static void test_clock(void) {
    reset();Date d;
    CHECK(parse_iso("2024-02-29T23:59:59",&d));clock_step(&d);
    CHECK(d.month==3&&d.day==1&&d.hour==0&&d.minute==0&&d.second==0);
    CHECK(!parse_iso("2025-02-29T00:00",&d));
    CHECK(!parse_iso("2025-13-01T00:00",&d));
    CHECK(!parse_iso("2026-07-01T24:00",&d));
    CHECK(parse_sntp("Tue Dec 22 16:15:55 2026",&d));
    CHECK(d.year==2026&&d.month==12&&d.day==22&&weekday(&d)==2);
    CHECK(parse_sntp("Sun Mar  1 08:30:00 2026",&d));
    CHECK(weekday(&d)==0&&d.day==1);
    CHECK(!parse_sntp("Thu Jan 01 00:00:00 1970",&d));
    CHECK(parse_iso("2026-12-31T23:59:59",&d));clock_step(&d);
    CHECK(d.year==2027&&d.month==1&&d.day==1);
    CHECK(set_time(&d));desk_init(0);CHECK(desk.clock_valid&&desk.clock.year==2027);
    desk.ms=0xfffffff0UL;CHECK(!due(2));desk.ms=3;CHECK(due(2));
    puts("  PASS Beijing RTC, SNTP, leap year, rollover and tick wrap");
}
static void test_touch(void) {
    reset();
    for(int r=0;r<4;r++){
        for(int x=0;x<240;x++)for(int y=0;y<320;y++){
            Point a=map_point(r,x,y);Point b=native_point(r,a.x,a.y);
            CHECK(a.x>=0&&a.y>=0&&a.x<((r&1)?320:240)&&a.y<((r&1)?240:320)&&b.x==x&&b.y==y);
        }
    }
    Point p[4]={{3700,460},{3700,3550},{310,3550},{310,460}};
    float f[6];
    CHECK(solve_touch(p,f));CHECK(fabsf(f[0])<0.001f&&f[1]>0.06f&&f[3]<-0.07f);
    Point invalid[4]={{40,5},{40,6},{40,7},{40,4}};CHECK(!solve_touch(invalid,f));
    desk_raw(true,1000,1000);CHECK(desk.ui.page==CAL_TOUCH);desk_raw(false,0,0);
    for(int i=0;i<5;i++){
        Point xy=(i<4)?p[i]:(Point){2005,2005};
        desk_raw(true,xy.x,xy.y);desk.ms+=50;desk_raw(true,xy.x,xy.y);
        desk_raw(false,0,0);
    }
    CHECK(desk.cfg.touch_ok&&desk.ui.page==HOME);
    rotate_to(1);desk_raw(true,2005,2005);
    CHECK(abs(desk.ui.press.x-160)<2&&abs(desk.ui.press.y-120)<2);
    desk_raw(false,0,0);
    CHECK(strlen(keycaps(0))==40 && strlen(keycaps(1))==40);
    for(int i=33;i<=126;i++)CHECK(strchr(keycaps(0),i)||strchr(keycaps(1),i)||strchr(keycaps(2),i));
    activate(A_MANUAL,0);activate(A_KEY,'A');activate(A_OK,0);
    CHECK(!strcmp(desk.ui.edit_ssid,"A")&&desk.ui.keyboard==K_PASS);
    activate(A_BACK,0);CHECK(!desk.ui.input[0]&&!desk.ui.edit_ssid[0]);
    puts("  PASS 307200 native/rotated touch positions, swapped axes, calibration and keyboard");
}
static void sample(Vec3 g,int n) {
    while(n--){desk.ms+=20;motion_step(g,(Vec3){0,0,0});}
}
static void test_motion(void) {
    reset();Motion *m=&desk.motion;
    sample((Vec3){0,0,1},3);CHECK(m->imu&&m->stable&&fabsf(m->roll)<0.01f);
    motion_field(0,1300,-760);CHECK(m->heading&&fabsf(m->azimuth)<0.01f);
    m->heading=false;motion_field(-1100,0,-760);CHECK(fabsf(m->azimuth-90)<0.02f);
    m->heading=false;motion_field(0,-1200,-760);CHECK(fabsf(m->azimuth-180)<0.02f);
    m->heading=false;motion_field(1300,0,-760);CHECK(fabsf(m->azimuth-270)<0.02f);
    sample((Vec3){0.5f,0,0.8660254f},50);
    m->heading=false;motion_field(-500,1000,-866);
    CHECK(fabsf(m->roll-30)<0.1f&&fminf(m->azimuth,360-m->azimuth)<0.15f);
    CHECK(!motion_zero());
    sample((Vec3){0.04f,-0.03f,0.9987f},55);CHECK(motion_zero());
    CHECK(fabsf(m->roll)<0.1 && fabsf(m->pitch)<0.1);
    sample((Vec3){1,0,0},20);CHECK(desk.ui.rot==0);
    sample((Vec3){1,0,0},35);CHECK(desk.ui.rot==1&&desk.ui.width==320);
    sample((Vec3){0.71f,0.70f,0},60);CHECK(desk.ui.rot==1);
    sample((Vec3){0,-1,0},60);CHECK(desk.ui.rot==2);
    sample((Vec3){-1,0,0},60);CHECK(desk.ui.rot==3);
    sample((Vec3){0,0,1},60);CHECK(desk.ui.rot==3);
    sample((Vec3){0,1,0},60);CHECK(desk.ui.rot==0);
    desk.cfg.rotation=2;sample((Vec3){1,0,0},60);CHECK(desk.ui.rot==0);
    motion_field(100,500,1200);motion_calibrate();CHECK(m->collecting);
    motion_field(50,-500,100);CHECK(!motion_finish()&&!desk.cfg.mag_ok);
    motion_calibrate();
    for(int i=0;i<100;i++)motion_field((i&1)?1200:-800,(i&2)?600:-1100,(i&4)?1050:-1050);
    CHECK(motion_finish() && desk.cfg.mag_ok && desk.cfg.mag_bias[0]==200 && desk.cfg.mag_span[1]==1700);
    desk.ms+=701;motion_tick();CHECK(!m->imu&&!m->mag&&!m->heading);
    puts("  PASS tilt compensation, four bearings, rotation hysteresis, level zero, calibration and sensor loss");
}
static const char actual[]="{\"latitude\":39.683655,\"longitude\":116.375,\"generationtime_ms\":0.1035928726196289,\"utc_offset_seconds\":28800,\"timezone\":\"Asia/Shanghai\",\"timezone_abbreviation\":\"GMT+8\",\"elevation\":41.0,\"current_units\":{\"time\":\"iso8601\",\"interval\":\"seconds\",\"temperature_2m\":\"°C\",\"relative_humidity_2m\":\"%\",\"weather_code\":\"wmo code\",\"wind_speed_10m\":\"m/s\",\"is_day\":\"\"},\"current\":{\"time\":\"2026-12-22T16:15\",\"interval\":900,\"temperature_2m\":0.7,\"relative_humidity_2m\":40,\"weather_code\":1,\"wind_speed_10m\":0.21,\"is_day\":1}}";
static size_t weather_http(char *dst) {
    return (size_t)snprintf(dst,WEATHER_MAX,
        "HTTP/1.1 200 OK\r\nDate: Tue, 22 Dec 2026 08:15:52 GMT\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n"
        "11\r\n%.*s\r\n%X\r\n%s\r\n0\r\n\r\n",17,actual,(unsigned)(strlen(actual)-17),actual+17);
}
static void test_parser(void) {
    reset();AccessPoint ap={0};char at[128];
    CHECK(scan_line("+CWLAP:(3,\"A\\,B\\\"C\",-65,\"xx\",1)",&ap));
    CHECK(!strcmp(ap.ssid,"A,B\"C") && ap.rssi==-65 && ap.encryption==3);scan_add(&ap);
    ap.rssi=-30;scan_add(&ap);CHECK(desk.net.count==1 && desk.net.aps[0].rssi==-30);
    CHECK(!scan_line("+CWLAP:(3,\"\",-65)",&ap));
    CHECK(!scan_line("+CWLAP:(3,\"ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567\",-60)",&ap));
    CHECK(quote_at(at,sizeof at,"a,b\"c\\d")&&!strcmp(at,"a\\,b\\\"c\\\\d"));
    CHECK(!quote_at(at,sizeof at,"ssid\r\nAT"));CHECK(!quote_at(at,3,"fff"));
    char buf[WEATHER_MAX+1];Weather w={0};Date d;
    size_t n=weather_http(buf);
    CHECK(parse_weather(buf,n,&w,&d));
    CHECK(w.valid&&w.code==1&&w.temp10==7&&w.humidity==40&&w.wind10==2&&w.day);
    CHECK(d.hour==16&&d.minute==15&&d.second==52);
    n=weather_http(buf);buf[n-4]=0;CHECK(!parse_weather(buf,n-4,&w,&d));
    n=weather_http(buf);buf[9]='4';CHECK(!parse_weather(buf,n,&w,&d));
    n=(size_t)snprintf(buf,sizeof buf,"HTTP/1.0 200 OK\r\nDate: Thu, 31 Dec 2026 17:59:59 GMT\r\nContent-Length: %d\r\n\r\n%s",(int)strlen(actual),actual);
    CHECK(parse_weather(buf,n,&w,&d)&&d.hour==1&&d.day==1&&d.year==2027);
    n=weather_http(buf);memcpy(strstr(buf,"0.7,\"relative"),"-12",3);
    CHECK(parse_weather(buf,n,&w,&d)&&w.temp10==-120);
    n=weather_http(buf);memcpy(strstr(buf,"0.7,\"relative"),"nul",3);
    CHECK(!parse_weather(buf,n,&w,&d));
    CHECK(!strcmp(weather_text(85),"阵雪"));
    puts("  PASS escaped SSID, sorted scan, live Open-Meteo fixture, chunks, dates and malformed data");
}
static void feedn(const char *p,size_t n){for(size_t i=0;i<n;i++)net_feed((uint8_t)p[i]);}
static void feed(const char *p){feedn(p,strlen(p));}
static void ipd(int id,const char *p,size_t n){
    char header[50];snprintf(header,sizeof header,"\r\n+IPD,%d,%u:",id,(unsigned)n);feed(header);feedn(p,n);
}
static void wait_for(const char *prefix){
    for(int i=0;i<5000&&!last_n;i++){desk.ms+=10;net_tick();}
    if(!last_n||strncmp(last,prefix,strlen(prefix))) {
        fprintf(stderr,"expected %s, got %s at %u\n",prefix,last,(unsigned)desk.ms);exit(1);
    }
    assertions++;
}
static void answer(const char *s) {last_n=0;feed(s);}
static void ack(const char *prefix) {wait_for(prefix);answer("\r\nOK\r\n");}
static void common_init(bool ap,bool modern) {
    ack("AT+CIPSERVER=0");ack("AT+CIPCLOSE=5");ack("AT+CWQAP");
    if (ap) ack(modern?"AT+CWMODE=2":"AT+CWMODE_CUR=2");
    else ack(modern?"AT+CWMODE=1":"AT+CWMODE_CUR=1");
    if (!ap) ack("AT+CWDHCP");
    ack("AT+CIPMODE=0");ack("AT+CIPMUX=1");ack("AT+CIPRECVMODE=0");ack("AT+CIPDINFO=0");
    if(ap){
        wait_for("AT+CWSAP");CHECK(strstr(last,desk.net.ap_key)&&strstr(last,",6,3,1,0"));answer("\r\nOK\r\n");
        ack("AT+CIPAP");ack(modern?"AT+CWDHCP=1,2":"AT+CWDHCP_CUR=0,1");
        wait_for("AT+CIFSR");answer("+CIFSR:APIP,\"192.168.4.1\"\r\nOK\r\n");
        ack("AT+CIPSERVER=1,80");ack("AT+CIPSTO=15");CHECK(desk.net.status==N_AP);
    }
}
static void at_boot(bool modern){
    ack("AT\r\n");ack("ATE0");ack("AT+GMR");
    wait_for("AT+SYSSTORE=0");answer(modern?"OK\r\n":"ERROR\r\n");
    common_init(false,modern);
    CHECK(desk.net.at && desk.net.status==N_IDLE && baud==115200);
}
static size_t post(char *dst,const char *pin,const char *fields) {
    return (size_t)snprintf(dst,HTTP_RX_MAX,"POST /api/ HTTP/1.1\r\nHost: 192.168.4.1\r\nContent-Type: application/x-www-form-urlencoded;charset=UTF-8\r\nX-Lumi: 1\r\nContent-Length: %u\r\n\r\npin=%s&%s",
        (unsigned)(strlen(pin)+strlen(fields)+5),pin,fields);
}
static void test_portal(void){
    reset();net_setup(true);
    desk.net.status=N_AP;
    char buf[HTTP_RX_MAX+1];
    Reply r;
    size_t n=post(buf,"999999","action=read");
    for(int i=0;i<5;i++){portal_request(buf,n,&r);CHECK(strstr(r.header,"403 Forbidden"));}
    portal_request(buf,n,&r);CHECK(strstr(r.header,"429 Too Many"));
    desk.ms+=60001;
    n=post(buf,desk.net.pin,"action=wifi&ssid=Home%2B%2C%E5%AE%B6&password=12345%2B67");
    CHECK(request_size(buf,n)==(int)n);
    CHECK(request_size(buf,n-2)==0);
    portal_request(buf,n,&r);CHECK(strstr(r.header,"200 OK")&&strstr(r.data,"Home+,家"));
    CHECK(!strcmp(desk.cfg.password,"12345+67")&&!strstr(r.data,"12345+67"));
    n=post(buf,desk.net.pin,"action=wifi&ssid=evil%0D%0AAT&password=");
    portal_request(buf,n,&r);CHECK(strstr(r.header,"400 Bad Request")&&strcmp(desk.cfg.ssid,"evil"));
    n=post(buf,desk.net.pin,"action=profile&name=ASTRO&rot=3&theme=2&mount=1&mag=9&decl=-77&mins=15&dim=5");
    portal_request(buf,n,&r);CHECK(strstr(r.header,"200 OK")&&desk.ui.rot==3&&desk.cfg.declination10==-77);
    n=post(buf,desk.net.pin,"action=time&time=2026-12-22T19%3A01%3A05");
    portal_request(buf,n,&r);CHECK(strstr(r.header,"200 OK")&&desk.clock.hour==19);
    n=post(buf,desk.net.pin,"action=read");memcpy(strstr(buf,"192.168"),"10.2345",7);
    portal_request(buf,n,&r);CHECK(strstr(r.header,"400 Bad Request"));
    n=post(buf,desk.net.pin,"action=forget");
    portal_request(buf,n,&r);CHECK(!*desk.cfg.ssid && !*desk.cfg.password);
    net_setup(false);portal_request(buf,n,&r);CHECK(strstr(r.header,"403 Forbidden"));
    no_rng=true;net_setup(true);CHECK(!desk.net.setup);no_rng=false;
    puts("  PASS portal PIN lockout, POST, URL decoding, validation, secrets, persistence and RTC");
}
static void test_network(void){
    reset();at_boot(true);
    net_scan();ack("AT+CWLAPOPT");wait_for("AT+CWLAP\r\n");
    answer("\r\n+CWLAP:(3,\"Lumi\\,Home\",-67,\"11\",11)\r\n+CWLAP:(0,\"Guest\",-28,\"22\",6)\r\nOK\r\n");
    CHECK(desk.net.count==2&&!strcmp(desk.net.aps[0].ssid,"Guest"));
    CHECK(net_join("Lumi,Home","sample123"));wait_for("AT+CWJAP=\"Lumi\\,Home\",\"sample123\"");
    answer("WIFI CONNECTED\r\nWIFI GOT IP\r\nOK\r\n");wait_for("AT+CIFSR");
    answer("+CIFSR:STAIP,\"192.168.1.8\"\r\nOK\r\n");
    CHECK(desk.net.online&&!strcmp(desk.cfg.ssid,"Lumi,Home")&&!strcmp(desk.net.ip,"192.168.1.8"));
    ack("AT+CIPSNTPCFG=1,8");wait_for("AT+CIPSNTPTIME?");
    answer("+CIPSNTPTIME:Tue Dec 22 16:15:51 2026\r\nOK\r\n");
    CHECK(desk.net.time_sync&&desk.clock.hour==16);
    ack("AT+CIPSSLCSNI");wait_for("AT+CIPSTART=4,\"SSL\"");answer("ERROR\r\n");
    ack("AT+CIPCLOSE=4");
    ack("AT+CIPSTART=4,\"TCP\"");wait_for("AT+CIPSEND=4,");answer("OK\r\n> ");
    wait_for("GET /v1/forecast?");CHECK(strstr(last,"latitude=39.73&longitude=116.34")&&!strstr(last,"sample123"));
    answer("SEND OK\r\n");
    char data[WEATHER_MAX+1];size_t n=weather_http(data);
    for(size_t i=0;i<n;i+=23) ipd(4,data+i,n-i>23?23:n-i);
    feed("\r\n4,CLOSED\r\n");
    for(int i=0;i<10;i++){desk.ms+=20;net_tick();}
    CHECK(desk.weather.valid&&desk.net.wx==W_OK);
    feed("WIFI DISCONNECT\r\n");CHECK(!desk.net.online);
    wait_for("AT+CWJAP");answer("FAIL\r\n");CHECK(desk.net.status==N_LOST);
    net_setup(true);common_init(true,true);
    const char request[]="GET / HTTP/1.1\r\nHost: 192.168.4.1\r\n\r\n";
    ipd(0,request,8);ipd(0,request+8,strlen(request)-8);
    unsigned total=0,needed=0;
    do{
        wait_for("AT+CIPSEND=0,");answer("\r\nOK\r\n> ");
        CHECK(last_n>0&&last_n<=1024);
        if (!total) {
            CHECK(strstr(last,"HTTP/1.1 200 OK") && strstr(last,"Content-Encoding: gzip"));
            const char *body=strstr(last,"\r\n\r\n")+4;
            needed=(unsigned)strtoul(strstr(last,"Content-Length: ")+16,NULL,10)+(unsigned)(body-last);
            CHECK((uint8_t)body[0]==0x1f && (uint8_t)body[1]==0x8b);
        }
        total+=(unsigned)last_n;answer("\r\nSEND OK\r\n");
    }while(total<needed);
    CHECK(total==needed);ack("AT+CIPCLOSE=0");
    n=post(data,desk.net.pin,"action=read");
    ipd(2,data,80);ipd(2,data+80,n-80);
    wait_for("AT+CIPSEND=2,");answer("> ");CHECK(strstr(last,"Lumi,Home")&&!strstr(last,"sample123"));
    answer("SEND OK\r\n");ack("AT+CIPCLOSE=2");
    desk.ms+=SETUP_MS+100;net_tick();CHECK(!desk.net.setup&&!*desk.net.ap_key);
    common_init(false,true);wait_for("AT+CWJAP");answer("FAIL\r\n");
    reset();at_boot(false);net_setup(true);common_init(true,false);
    reset();wait_for("AT\r\n");last_n=0;wait_for("AT\r\n");last_n=0;wait_for("AT\r\n");CHECK(baud==9600);
    puts("  PASS AT boot, legacy AT, scan, join, SNTP, SSL fallback, fragmented +IPD, AP page transfer, expiry and baud retry");
}

static void test_baro(void) {
    reset();
    const uint8_t c180[]={0x01,0x98,0xff,0xb8,0xc7,0xd1,0x7f,0xe5,0x7f,0xf5,0x5a,0x71,
        0x18,0x2e,0,4,0x80,0,0xdd,0xf9,0x0b,0x34};
    const uint8_t c280[]={0x70,0x6b,0x43,0x67,0x18,0xfc,0x7d,0x8e,0x43,0xd6,0xd0,0x0b,
        0x27,0x0b,0x8c,0,0xf9,0xff,0x8c,0x3c,0xf8,0xc6,0x70,0x17};
    int pa,t;
    CHECK(bmp180_calc(c180,27898,23843,0,&pa,&t));
    CHECK(pa==69964 && t==150);
    CHECK(!bmp180_calc(c180,0,23843,0,&pa,&t));
    CHECK(!bmp180_calc(c180,27898,23843,4,&pa,&t));
    CHECK(bmp280_calc(c280,519888,415148,&pa,&t));
    CHECK(pa==100653 && t==251);
    CHECK(!bmp280_calc(c280,0x80000,415148,&pa,&t));
    CHECK(!bmp280_calc((const uint8_t[24]){0},519888,415148,&pa,&t));
    baro_sample(101325,242);
    CHECK(desk.baro.valid && desk.baro.altitude_m==0);
    desk.weather.valid=true;desk.weather.msl_pa=101800;baro_update();
    CHECK(desk.baro.reference_pa==101800 && desk.baro.altitude_m==39);
    CHECK(set_altitude(25)&&desk.baro.altitude_m==25&&desk.cfg.qnh_pa>101325);
    uint32_t saved=desk.cfg.qnh_pa;
    CHECK(!set_altitude(5000)&&desk.cfg.qnh_pa==saved);
    cfg_load();CHECK(desk.cfg.qnh_pa==saved);
    activate(A_ALT_AUTO,0);CHECK(desk.cfg.qnh_pa==0 && desk.baro.altitude_m==39);
    desk.ms+=7200000;motion_tick();
    CHECK(!desk.baro.valid && desk.baro.reference_pa==101325 && !set_altitude(20));
    baro_sample(0,244);CHECK(!desk.baro.valid);
    baro_sample(101325,240);CHECK(desk.baro.valid&&desk.baro.altitude_m==0);
    desk.ms=UINT32_MAX-500;baro_sample(100320,190);desk.ms=10;motion_tick();CHECK(desk.baro.valid);
    desk.ms=3000;motion_tick();CHECK(!desk.baro.valid);
    puts("  PASS BMP180/280 reference vectors, QNH, altitude calibration, expiry and wrap");
}
static void tap(int x,int y,Action expected) {
    Hit h=hit_at(x,y);
    if (h.action!=expected) fprintf(stderr,"page %d rot %d tap %d,%d got %d expected %d\n",desk.ui.page,desk.ui.rot,x,y,h.action,expected);
    CHECK(h.action==expected);
    desk_point(true,x,y);
    desk.ms+=55;
    desk_point(false,0,0);
    render();
}
static void test_ui(void) {
    for (int r=0;r<4;r++) {
        reset();rotate_to(r);render();
        bool w=wide();int width=desk.ui.width,height=desk.ui.height;
        unsigned count=frames;render();CHECK(frames==count);
        int x=w?237:120,y=w?115:140;
        tap(x,y,A_PET);CHECK(expression()==HAPPY&&desk.ui.affinity==72);
        desk_point(true,x,y);desk.ms+=705;desk_point(true,x,y);desk_point(false,0,0);
        CHECK(expression()==FEED&&desk.ui.affinity==77);
        tap(w?62:114,w?148:251,A_PAGE);CHECK(desk.ui.page==WEATHER);
        tap(19,16,A_BACK);CHECK(desk.ui.page==HOME);
        tap(80,59,A_PAGE);CHECK(desk.ui.page==CLOCK_EDIT);
        tap(width/2,height-28,A_CLOCK_SET);CHECK(desk.ui.page==HOME&&desk.clock_valid);
        tap(width*3/10,height-22,A_PAGE);CHECK(desk.ui.page==COMPASS);
        tap(w?225:184,w?160:225,A_PAGE);CHECK(desk.ui.page==SENSOR_TEST);
        tap(width/4,height-30,A_RESCAN);CHECK(desk.sensor.rescan);
        tap(width*3/4,height-30,A_PAGE);CHECK(desk.ui.page==COMPASS);
        motion_field(0,1000,-750);render();
        tap(w?225:184,w?160:225,A_MAG);CHECK(desk.ui.page==CAL_MAG&&desk.motion.collecting);
        tap(35,height-30,A_BACK);CHECK(desk.ui.page==COMPASS&&!desk.motion.collecting);
        baro_sample(101325,222);desk.baro.id=0x55;
        tap(width/2,height-24,A_PAGE);CHECK(desk.ui.page==LEVEL);
        tap(w?220:83,w?126:214,A_PAGE);CHECK(desk.ui.page==ALTIMETER);
        tap(width*7/8,w?153:207,A_ALT_ADJUST);CHECK(desk.ui.target_m==10);
        tap(width*3/4,height-28,A_ALT_SET);CHECK(desk.baro.altitude_m==10);
        tap(18,18,A_BACK);CHECK(desk.ui.page==LEVEL);
        tap(width*9/10,height-25,A_PAGE);CHECK(desk.ui.page==SYSTEM);
        tap(width*3/4,w?160:225,A_PAGE);CHECK(desk.ui.page==DIAGNOSTICS);
        tap(width/4,height-30,A_PAGE);CHECK(desk.ui.page==SENSOR_TEST);
        tap(18,18,A_BACK);tap(18,18,A_BACK);CHECK(desk.ui.page==SYSTEM);
        tap(width*3/4,63,A_THEME);CHECK(desk.cfg.theme==1);
        tap(width*3/4,w?113:147,A_AP);CHECK(desk.net.setup&&desk.ui.page==HOTSPOT);
        tap(18,18,A_BACK);CHECK(!desk.net.setup&&desk.ui.page==SYSTEM);
        tap(width*7/10,height-22,A_PAGE);CHECK(desk.ui.page==WIFI);
        desk.net.aps[0]=(AccessPoint){"Sky", -45,3};
        desk.net.scanning=false;desk.net.count=1;render();
        tap(65,84,A_JOIN);CHECK(desk.ui.page==KEYBOARD&&desk.ui.need_password);
        tap(width-22,height-23,A_OK);CHECK(desk.ui.page==KEYBOARD);
        int cell=(width-4)/10,left=(width-cell*10)/2;
        for(int i=0;i<8;i++)tap(left+cell*i+cell/2,w?91:126,A_KEY);
        CHECK(!strcmp(desk.ui.input,"12345678"));
        tap(width-25,w?56:75,A_SHOW);CHECK(desk.ui.reveal);
        tap(width-22,height-23,A_OK);
        CHECK(desk.ui.page==WIFI&&desk.net.status==N_JOIN&&!*desk.ui.input);
        tap(width/10,height-22,A_PAGE);CHECK(desk.ui.page==HOME);
        desk.ui.dim=true;tap(x,y,A_PET);CHECK(!desk.ui.dim&&desk.ui.affinity==77);
        desk_point(true,120,100);desk_point(true,40,108);desk_point(false,0,0);
        CHECK(desk.ui.page==COMPASS);
    }
    CHECK(frames>0);
    puts("  PASS all rotations: on-screen hit regions, feeding, clock, compass diagnostics, altitude, AP, keyboard, swipe, wake");
}

int main(void) {
    puts("LUMI G474 host regression");
    test_storage();test_clock();test_touch();test_motion();test_parser();
    test_portal();test_network();test_baro();test_ui();
    printf("PASS: %d assertions; %u LCD flushes\n",assertions,frames);
    return 0;
}
