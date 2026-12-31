#ifndef LUMI_PROTOCOL_H
#define LUMI_PROTOCOL_H
#include "desk.h"

#define WEATHER_HOST "api.open-meteo.com"
#define WEATHER_PATH "/v1/forecast?latitude=39.73&longitude=116.34&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,is_day,pressure_msl&wind_speed_unit=ms&timezone=Asia%2FShanghai"
#ifndef ALLOW_WEATHER_HTTP
#define ALLOW_WEATHER_HTTP 1
#endif
#define SETUP_HOST "192.168.4.1"
#define HTTP_RX_MAX 2048
#define HTTP_PAGE_LIMIT 15000
#define WEATHER_MAX 4096
#define TX_BLOCK 1024

typedef struct {
    char header[400];
    char data[768];
    const void *body;
    size_t header_len, size;
} Reply;

bool scan_line(const char *s,AccessPoint *ap);
void scan_add(AccessPoint *item);
bool quote_at(char *out,size_t space,const char *input);
bool parse_weather(char *buffer, size_t n,Weather *out, Date *server_time);
int request_size(const char *buf,size_t n);
bool header_value(const char *header,const char *key,char *out,size_t cap);
void portal_reset(void);
void portal_request(char *buf,size_t len,Reply *r);

#endif
