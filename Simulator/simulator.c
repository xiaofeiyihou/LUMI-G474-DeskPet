/* Workstation front end. All screens use the actual firmware layout, fonts,
 * event handlers and RGB565 renderer. The modem, sensors and clock are simulated.
 * No network or serial port is opened. Settings are held only in memory. */
#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0601
#endif
#include "platform.h"
#include "protocol.h"
#include "controls.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#endif
#define RAD 0.01745329252f
static uint16_t display[320*240];
static union {uint64_t align;uint8_t slot[2][SLOT_LEN];} flash;
static uint32_t last_second,last_motion;
static Date now;
static char serial[1025];
static bool pending,light=true,changed,live,mag_present=true,imu_present=true;
static float tilt_x=1.2f,tilt_y=-0.5f,bearing=42;
static int view_rot;

bool hw_read_time(Date *d){*d=now;return clock_valid(d);}
bool hw_set_time(const Date *d){now=*d;last_second=desk.ms;return true;}
bool hw_entropy(uint32_t *out){static uint32_t k=12345;*out=(k=k*1664525U+1013904223U);return true;}
void hw_light(bool on){light=on;changed=true;}
void hw_rotate(int rotation){view_rot=rotation;changed=true;}
void hw_flush(int x,int y,int w,int h,const uint16_t *pixels) {
    if(x<0 || y<0 || x+w>desk.ui.width || y+h>desk.ui.height || w<1 || h<1)abort();
    for(int r=0;r<h;r++)memcpy(display+(y+r)*desk.ui.width+x,pixels+r*w,w*sizeof *pixels);
    changed=true;
}
void hw_baud(uint32_t baud){(void)baud;pending=false;}
bool hw_send(const void *data,size_t len){
    if (pending || len>=sizeof serial)return false;
    memcpy(serial,data,len);serial[len]=0;
    pending=true;return true;
}
void hw_log(const char *text){(void)text;}
const char *hw_panel(void){return "RGB565 / SIM";}
const void *hw_slot(unsigned slot){return flash.slot[slot];}
bool hw_store(unsigned s,const void *r,size_t n){memcpy(flash.slot[s],r,n);return true;}

static void rx(const char *s){while(*s)net_feed((uint8_t)*s++);}
static const char scan[]=
    "+CWLAP:(3,\"Orbit_2.4G\",-43,\"00\",1)\r\n"
    "+CWLAP:(4,\"工作室 WiFi\",-55,\"11\",3)\r\n"
    "+CWLAP:(0,\"Guest\",-62,\"22\",6)\r\n"
    "+CWLAP:(3,\"北极星的家\",-71,\"33\",11)\r\n"
    "+CWLAP:(3,\"Long-network-name-for-preview\",-81,\"44\",11)\r\n";
static void populate(void) {
    const char *p=scan;
    desk.net.count=0;
    while (*p) {
        const char *e=strstr(p,"\r\n");
        char row[98]={0};
        if (!e || e-p>96)break;
        memcpy(row,p,(size_t)(e-p));
        AccessPoint ap={0};
        if (scan_line(row,&ap))scan_add(&ap);
        p=e+2;
    }
}
static void modem(void) {
    if (!pending)return;
    pending=false;
    if (!strncmp(serial,"AT+CWLAP\r",9))rx(scan);
    else if (!strncmp(serial,"AT+CWJAP",8))rx("WIFI CONNECTED\r\nWIFI GOT IP\r\n");
    else if (!strncmp(serial,"AT+CIFSR",8))rx(desk.net.setup?"+CIFSR:APIP,\"192.168.4.1\"\r\n":"+CIFSR:STAIP,\"192.168.1.25\"\r\n");
    else if (!strncmp(serial,"AT+CIPSNTPCFG",13)){rx("ERROR\r\n");return;}
    else if (!strncmp(serial,"AT+CIPSEND",10)){rx("OK\r\n> ");return;}
    else if(!strncmp(serial,"GET ",4)){
        char msg[480],prefix[42];
        snprintf(msg,sizeof msg,
            "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n{\"current\":{\"time\":\"%04d-%02d-%02dT%02d:%02d\","
            "\"temperature_2m\":18.6,\"relative_humidity_2m\":42,\"weather_code\":2,\"wind_speed_10m\":2.7,\"is_day\":1,\"pressure_msl\":1025.3}}",
            now.year,now.month,now.day,now.hour,now.minute);
        snprintf(prefix,sizeof prefix,"SEND OK\r\n+IPD,4,%u:",(unsigned)strlen(msg));
        rx(prefix);rx(msg);rx("\r\n4,CLOSED\r\n");return;
    }
    rx("OK\r\n");
}

static void sensors(void) {
    float a=tilt_x*RAD,b=tilt_y*RAD,az=bearing*RAD;
    if (desk.motion.collecting) {
        float t=desk.ms*0.003f;
        a=1.5f*sinf(t);b=2.0f*cosf(t*1.3f);az=t*2;
    }
    if (!desk.baro.valid || elapsed(desk.baro.measured)>=500) {
        desk.baro.addr=0x77;desk.baro.id=0x55;
        baro_sample(102252,296);
    }
    SensorInfo *s=&desk.sensor;
    if (s->rescan) {s->rescan=false;s->samples=0;}
    s->part=mag_present?MAG_P:MAG_NONE;s->addr=mag_present?0x2c:0;
    s->id=mag_present?0x80:0;s->ctrl=0xc5;s->status=0x19;
    s->bus=3;s->int_cfg=imu_present?2:0;s->mpu=imu_present?0x68:0;
    s->count=0;
    if (mag_present) s->found[s->count++]=s->addr;
    if (imu_present) s->found[s->count++]=s->mpu;
    s->found[s->count++]=0x77;
    s->state=mag_present?M_OK:M_NO_ACK;
    if (imu_present)motion_step((Vec3){sinf(a),sinf(b)*cosf(a),cosf(a)*cosf(b)},(Vec3){0,0,0});
    if (mag_present) {
        motion_field((int16_t)(-1400*sinf(az)),(int16_t)(1400*cosf(az)),(int16_t)(desk.motion.collecting?900*sinf(a*2):-700));
        for (int i=0;i<3;i++) s->raw[i]=(int16_t)(desk.motion.field[i]*1.25f);
        s->samples++;
    }
}
static void setup_sim(void) {
    memset(&flash,255,sizeof flash);
    now=(Date){2026,12,22,10,28,36};
    if(live) {
        time_t utc=time(NULL)+8*3600;
        struct tm *t=gmtime(&utc);
        if (t) now=(Date){t->tm_year+1900,t->tm_mon+1,t->tm_mday,t->tm_hour,t->tm_min,t->tm_sec};
    }
    desk_init(0);
    Config c=desk.cfg;
    c.touch_ok=1;c.mag_ok=1;
    c.mag_span[0]=c.mag_span[1]=c.mag_span[2]=2600;
    strcpy(c.ssid,"Orbit_2.4G");strcpy(c.password,"demo-only");
    save_config(&c);
    desk.weather=(Weather){true,true,186,42,27,2,now,0,102530};
    if(!live) {
        desk.ms=6610;desk.net.online=desk.net.at=desk.net.time_sync=true;
        desk.net.status=N_ONLINE;desk.net.wx=W_OK;
        strcpy(desk.net.connected,c.ssid);strcpy(desk.net.ip,"192.168.1.25");
        desk.ui.last_input=desk.ms;
    }
    sensors();render();
}
static void frame(const char *name) {
    char path[100];
    redraw();render();
    snprintf(path,sizeof path,"build/%s-%dx%d.565",name,desk.ui.width,desk.ui.height);
    FILE *f=fopen(path,"wb");
    if(!f)exit(2);
    if(fwrite(display,2,320*240,f)!=320*240)exit(3);
    fclose(f);
}
static int frames(void) {
    setup_sim();
    for(int i=0;i<2;i++) {
        rotate_to(i);
        desk.net.status=N_ONLINE;desk.net.online=desk.net.at=true;
        desk.net.wx=W_OK;desk.net.scanning=false;
        desk.ui.action=NORMAL;desk.ui.animation_to=desk.ms;
        desk.cfg.theme=0;
        strcpy(desk.net.connected,"Orbit_2.4G");desk.ui.affinity=70;
        go(HOME);frame("home");
        Weather saved=desk.weather;
        desk.weather.temp10=-183;desk.weather.code=85;desk.weather.day=false;
        frame("snow");go(WEATHER);frame("negative");go(HOME);desk.weather=saved;
        interact(HAPPY);frame("happy");
        desk.cfg.theme=1;interact(FEED);frame("violet");
        desk.ui.animation_to=desk.ms;desk.cfg.theme=2;frame("amber");
        desk.cfg.theme=0;
        go(COMPASS);frame("compass");
        go(LEVEL);frame("level");
        go(ALTIMETER);frame("altimeter");
        go(SENSOR_TEST);desk.sensor.samples=326;frame("sensor");
        go(WEATHER);frame("weather");
        go(WIFI);populate();desk.net.scanning=false;frame("wifi");
        activate(A_JOIN,1);strcpy(desk.ui.input,"example01");frame("keyboard");
        activate(A_SYMBOL,0);frame("symbols");
        go(SYSTEM);frame("settings");
        go(CLOCK_EDIT);frame("clock");
        go(DIAGNOSTICS);frame("diag");
        go(CONFIRM_FORGET);frame("forget");
        motion_calibrate();desk.motion.samples=500;
        for(int k=0;k<3;k++){desk.motion.lo[k]=-100;desk.motion.hi[k]=(int16_t)(k*450+200);}
        frame("magcal");go(COMPASS);
        go(HOTSPOT);desk.net.status=N_AP;
        strcpy(desk.net.ap_name,"LUMI-DEMO");strcpy(desk.net.ap_key,"PREVIEW-ONLY");
        strcpy(desk.net.pin,"123456");frame("hotspot");
        go(HOME);desk.net.status=N_NO_AT;desk.net.scanning=false;desk.net.online=false;
        desk.clock_valid=false;desk.weather.valid=false;frame("offline");
        desk.clock_valid=true;desk.weather.valid=true;
    }
    go(CAL_TOUCH);frame("touch");
    return 0;
}
#ifdef _WIN32
static int left,top,scale=2;
static bool held;
static HWND win;
static HFONT title_font,body_font,small_font;
static uint32_t start_ms;
static void update(void) {
    desk.ms=GetTickCount()-start_ms;
    if(elapsed(last_second)>=1000){clock_step(&now);last_second+=1000;}
    if(elapsed(last_motion)>=20){last_motion=desk.ms;sensors();}
    modem();
    if(held) {
        POINT p;
        if(GetCursorPos(&p)) {
            ScreenToClient(win,&p);
            int x=limit((p.x-left)/scale,0,desk.ui.width-1);
            int y=limit((p.y-top)/scale,0,desk.ui.height-1);
            if (desk.ui.page==CAL_TOUCH)desk_raw(true,200+x*15,200+y*11);
            else desk_point(true,x,y);
        }
    }
    desk_tick(desk.ms);
    if(changed){InvalidateRect(win,NULL,FALSE);changed=false;}
}
static void info(HDC dc,int x,int y,HFONT font,COLORREF color,const wchar_t *s) {
    SelectObject(dc,font);SetTextColor(dc,color);TextOutW(dc,x,y,s,(int)wcslen(s));
}
static void paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dst=BeginPaint(hwnd,&ps);
    RECT rc;GetClientRect(hwnd,&rc);
    HDC dc=CreateCompatibleDC(dst);
    HBITMAP bitmap=CreateCompatibleBitmap(dst,rc.right,rc.bottom);
    HGDIOBJ old=SelectObject(dc,bitmap);
    HBRUSH bg=CreateSolidBrush(RGB(7,15,30));FillRect(dc,&rc,bg);DeleteObject(bg);
    int w=desk.ui.width,h=desk.ui.height;
    int side=rc.right>720?225:0;
    int sc=(rc.right-side-32)/w;
    scale=limit(sc<((rc.bottom-24)/h)?sc:(rc.bottom-24)/h,1,4);
    left=(rc.right-side-w*scale)/2;top=(rc.bottom-h*scale)/2;
    RECT outline={left-3,top-3,left+w*scale+3,top+h*scale+3};
    HBRUSH edge=CreateSolidBrush(RGB(43,78,103));FrameRect(dc,&outline,edge);DeleteObject(edge);
    static uint32_t pixels[320*240];
    for(int i=0;i<w*h;i++){
        uint32_t p=light?display[i]:0;
        pixels[i]=(((p>>11)*255u/31)<<16)|((((p>>5)&63)*255u/63)<<8)|((p&31)*255u/31);
    }
    BITMAPINFO bmp={0};
    bmp.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bmp.bmiHeader.biWidth=w;bmp.bmiHeader.biHeight=-h;
    bmp.bmiHeader.biPlanes=1;bmp.bmiHeader.biBitCount=32;bmp.bmiHeader.biCompression=BI_RGB;
    SetStretchBltMode(dc,COLORONCOLOR);
    StretchDIBits(dc,left,top,w*scale,h*scale,0,0,w,h,pixels,&bmp,DIB_RGB_COLORS,SRCCOPY);
    SetBkMode(dc,TRANSPARENT);
    if (side) {
        int x=rc.right-side+4,y=(rc.bottom-408)/2;
        COLORREF mint=RGB(85,246,217),white=RGB(227,243,255),muted=RGB(157,181,211);
        info(dc,x,y,title_font,mint,L"LUMI");
        info(dc,x,y+46,body_font,white,L"桌面伙伴 · 界面预览");
        const wchar_t *lines[]={L"鼠标   点击或拖动屏幕",L"1–5     切换主页面",L"空格   喂食",L"R         旋转屏幕",L"方向键   调节倾角",L"Q / E    改变航向",L"0         放平并朝北",L"M / I    磁力计 / 惯导开关",L"Esc     返回"};
        for(int i=0;i<9;i++) info(dc,x,y+94+i*27,small_font,muted,lines[i]);
        info(dc,x,y+354,small_font,mint,L"传感器和天气为模拟数据");
        info(dc,x,y+380,small_font,muted,L"不会开启真实无线热点");
        info(dc,x,y+404,small_font,muted,L"请勿输入真实密码");
    }
    BitBlt(dst,0,0,rc.right,rc.bottom,dc,0,0,SRCCOPY);
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);EndPaint(hwnd,&ps);
}
static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    switch(msg) {
    case WM_TIMER:update();return 0;
    case WM_PAINT:paint(hwnd);return 0;
    case WM_LBUTTONDOWN:{
        int x=(GET_X_LPARAM(lp)-left)/scale,y=(GET_Y_LPARAM(lp)-top)/scale;
        if (x>=0 && x<desk.ui.width && y>=0 && y<desk.ui.height) {
            held=true;SetCapture(hwnd);
            if(desk.ui.page==CAL_TOUCH)desk_raw(true,200+x*15,200+y*11);else desk_point(true,x,y);
        }return 0;
    }
    case WM_CAPTURECHANGED:
    case WM_LBUTTONUP:
        if(held){held=false;ReleaseCapture();desk_raw(false,0,0);desk_point(false,0,0);}
        return 0;
    case WM_KEYDOWN:
        if (wp>='1'&&wp<='5')go((Page)(wp-'1'));
        else if(wp=='R' && desk.ui.page!=CAL_TOUCH){
            desk.cfg.rotation=(uint8_t)((view_rot+1)&3);
            rotate_to(desk.cfg.rotation);
        } else if(wp==VK_SPACE)interact(FEED);
        else if(wp=='Q')bearing-=5;
        else if(wp=='E')bearing+=5;
        else if(wp=='M')mag_present=!mag_present;
        else if(wp=='I')imu_present=!imu_present;
        else if(wp==VK_LEFT)tilt_x-=1;
        else if(wp==VK_RIGHT)tilt_x+=1;
        else if(wp==VK_UP)tilt_y+=1;
        else if(wp==VK_DOWN)tilt_y-=1;
        else if(wp=='0')tilt_x=tilt_y=bearing=0;
        else if(wp==VK_ESCAPE)desk_key(2,false);
        desk.ui.dirty=true;return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    default:return DefWindowProcW(hwnd,msg,wp,lp);
    }
}
static HFONT font(int h,int weight) {
    return CreateFontW(-h,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR args,int show) {
    (void)previous;
    if (strstr(args,"--frames")) return frames();
    live=true;
    SetProcessDPIAware();
    setup_sim();
    WNDCLASSW wc={0};wc.lpfnWndProc=proc;wc.hInstance=instance;
    wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.lpszClassName=L"LumiPreviewWindow";
    if (!RegisterClassW(&wc)) return 1;
    title_font=font(34,800);body_font=font(18,600);small_font=font(15,400);
    start_ms=GetTickCount();
    win=CreateWindowW(wc.lpszClassName,L"LUMI  /  STM32G474  ·  触摸屏模拟器（示例数据）",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,936,726,NULL,NULL,instance,NULL);
    if(!win)return 2;
    ShowWindow(win,show);
    SetTimer(win,1,16,NULL);
    MSG msg;
    while(GetMessageW(&msg,NULL,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    DeleteObject(title_font);DeleteObject(body_font);DeleteObject(small_font);return 0;
}
#else
int main(void){(void)modem;(void)last_motion;return frames();}
#endif
