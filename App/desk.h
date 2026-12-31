#ifndef LUMI_DESK_H
#define LUMI_DESK_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define MAX_AP 16
#define AUTO_ROT 4
#define CONFIG_SCHEMA 0x4C550104UL
#define SETUP_MS 600000UL
#define MAG_CAL_MS 30000UL
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

typedef struct { int year, month, day, hour, minute, second; } Date;
typedef struct { float x,y,z; } Vec3;
typedef struct { int x,y; } Point;

/* Fixed-width fields only. All bytes including padding are initialised before storage. */
typedef struct {
    char ssid[33], password[64], name[13];
    uint8_t rotation, theme, mount, mag_map;
    uint8_t weather_mins, dim_mins, touch_ok, mag_ok;
    int16_t declination10;
    int16_t mag_bias[3];
    uint16_t mag_span[3];
    int16_t zero_mg[2];
    float touch[6];
    uint32_t qnh_pa; /* 0 -> use recent local forecast or standard atmosphere */
} Config;

typedef struct {
    bool valid, day;
    int temp10, humidity, wind10, code;
    Date at;
    uint32_t received;
    int msl_pa;
} Weather;

typedef struct {
    uint8_t addr,id;
    bool valid;
    int temp10, pa, filtered_pa, altitude_m, reference_pa;
    uint32_t measured;
} Barometer;

typedef struct {
    Vec3 up, gyro;
    float field[3], azimuth, roll, pitch, strength;
    bool imu, mag, heading, collecting, stable;
    int16_t lo[3], hi[3];
    uint32_t last_motion, last_field, last_shake, cal_start, candidate_since;
    uint8_t candidate;
    unsigned samples;
} Motion;

typedef struct {
    char ssid[33];
    int rssi;
    uint8_t encryption;
} AccessPoint;
typedef enum {
    N_BOOT, N_NO_AT, N_IDLE, N_SCAN, N_JOIN, N_ONLINE, N_REJECT, N_LOST,
    N_AP_START, N_AP, N_AP_ERROR
} NetState;
typedef enum {
    W_WAIT, W_BUSY, W_OK, W_CONN, W_FORMAT, W_OLD
} WeatherStatus;
typedef struct {
    NetState status;
    WeatherStatus wx;
    bool at, online, setup, scanning, joined, time_sync;
    char ip[16], connected[33];
    char ap_name[20], ap_key[16], pin[7];
    uint32_t ap_since, baud;
    AccessPoint aps[MAX_AP];
    int count;
} Network;

typedef enum {
    HOME, COMPASS, LEVEL, WIFI, SYSTEM, WEATHER, CLOCK_EDIT, HOTSPOT,
    KEYBOARD, CAL_TOUCH, CAL_MAG, CONFIRM_FORGET, DIAGNOSTICS, SENSOR_TEST, ALTIMETER
} Page;
typedef enum { K_SSID, K_PASS, K_NAME } Keyboard;
typedef enum { HAPPY, FEED, WOW, SLEEPY, NORMAL } Expression;

typedef struct {
    Page page;
    int rot, width, height;
    int list, cursor, key_mode, cal_index;
    Keyboard keyboard;
    bool reveal, dim, dirty, down, dragged, need_password, held;
    Point cal_raw[4], press, last;
    Date edit;
    char edit_ssid[33], input[65];
    char notice[72];
    uint32_t notice_to, last_input, press_ms, animation_to, frame_ms;
    Expression action;
    int affinity, target_m;
} Ui;

typedef enum { MAG_NONE, MAG_L, MAG_P, MAG_H, MAG_COMPAT } MagPart;
typedef enum {
    M_SEARCH, M_NO_ACK, M_ID, M_INIT, M_WAIT, M_OK, M_RANGE, M_INVALID, M_BUS, M_IO, M_STALE
} MagState;
typedef struct {
    uint8_t part, state, addr, id, ctrl, status;
    uint8_t mpu, user_ctrl, int_cfg, bus, count, found[10];
    bool via_aux, slow, rescan;
    int16_t raw[3];
    uint32_t samples;
} SensorInfo;

typedef struct {
    uint32_t ms;
    Config cfg;
    Date clock;
    bool clock_valid, rtc_ok, saved;
    Motion motion;
    Network net;
    Weather weather;
    Ui ui;
    SensorInfo sensor;
    Barometer baro;
} Desk;

extern Desk desk;
static inline int limit(int x, int low, int high) {
    return x<low? low : (x>high?high:x);
}
static inline uint32_t elapsed(uint32_t start) {return desk.ms-start;}
static inline bool due(uint32_t deadline) {return (int32_t)(desk.ms-deadline)>=0;}
static inline bool wide(void) {return (desk.ui.rot&1)!=0;}

void defaults(Config *c);
bool valid_config(const Config *c);
bool save_config(const Config *c);
bool valid_text(const char *s, unsigned max_len);
bool valid_password(const char *s);
bool clock_valid(const Date *d);
int month_days(int year,int month);
int weekday(const Date *d);
bool parse_iso(const char *s, Date *out);
bool parse_sntp(const char *s, Date *out);
void clock_step(Date *d);
bool set_time(const Date *d);
const char *weather_text(int code);
int weather_age(void);

void desk_init(uint32_t now);
void desk_tick(uint32_t now);
void desk_key(int key, bool held);
void desk_point(bool down,int x,int y);
void desk_raw(bool down,int x,int y);
void go(Page page);
void rotate_to(int rot);
Point map_point(int rot, int x,int y);
Point native_point(int rot, int x,int y);
void notice(const char *text);
void interact(Expression action);
void render(void);
void redraw(void);
bool solve_touch(const Point raw[4],float out[6]);
Point target_point(int i);

void motion_step(Vec3 g, Vec3 dps);
void motion_field(int16_t x,int16_t y,int16_t z);
void motion_tick(void);
const char *mag_status(void);
const char *mag_name(void);
const char *baro_name(void);
void baro_sample(int pa,int temp10);
void baro_update(void);
bool set_altitude(int metres);
void motion_calibrate(void);
bool motion_finish(void);
bool motion_zero(void);
void motion_reproject(void);

void net_init(void);
void net_tick(void);
void net_feed(uint8_t b);
void net_overrun(void);
void net_scan(void);
bool net_join(const char *ssid,const char *password);
void net_forget(void);
void net_setup(bool on);
void net_refresh(void);

#endif
