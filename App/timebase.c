#include "platform.h"
#include <string.h>

int month_days(int year,int month) {
    static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    if (month<1 || month>12) return 0;
    return days[month-1]+(month==2 && year%4==0 && (year%100!=0 || year%400==0));
}
bool clock_valid(const Date *d) {
    return d->year>=2024 && d->year<=2099 && d->month>=1 && d->month<=12
        && d->day>0 && d->day<=month_days(d->year,d->month)
        && d->hour>=0 && d->hour<=23 && d->minute>=0 && d->minute<=59
        && d->second>=0 && d->second<=59;
}
int weekday(const Date *d) {
    static const int offset[]={0,3,2,5,0,3,5,1,4,6,2,4};
    int year=d->year-(d->month<3);
    return (year+year/4-year/100+year/400+offset[limit(d->month,1,12)-1]+d->day)%7;
}
void clock_step(Date *d) {
    if (++d->second<60) return;
    d->second=0;
    if (++d->minute<60) return;
    d->minute=0;
    if (++d->hour<24) return;
    d->hour=0;
    if (++d->day<=month_days(d->year,d->month)) return;
    d->day=1;
    if (++d->month<=12) return;
    d->month=1;
    d->year++;
}
static int number(const char *s,int count) {
    int n=0;
    while(count--) {
        if (*s<'0' || *s>'9') return -1;
        n=10*n+*s++-'0';
    }
    return n;
}
bool parse_iso(const char *s, Date *out) {
    size_t len=strlen(s);
    if ((len!=16 && len!=19) || s[4]!='-' || s[7]!='-' || s[10]!='T' ||
        s[13]!=':' || (len==19 && s[16]!=':')) return false;
    Date d={number(s,4),number(s+5,2),number(s+8,2),number(s+11,2),
            number(s+14,2),len==19?number(s+17,2):0};
    if (!clock_valid(&d)) return false;
    *out=d;
    return true;
}
bool parse_sntp(const char *s, Date *out) {
    static const char months[]="JanFebMarAprMayJunJulAugSepOctNovDec";
    if (strlen(s)!=24 || s[3]!=' ' || s[7]!=' ' || s[10]!=' ' || s[13]!=':' ||
        s[16]!=':' || s[19]!=' ') return false;
    int month=1;
    while (month<=12 && memcmp(months+(month-1)*3,s+4,3)) month++;
    Date d={number(s+20,4),month,s[8]==' '?number(s+9,1):number(s+8,2),
            number(s+11,2),number(s+14,2),number(s+17,2)};
    if (!clock_valid(&d)) return false;
    *out=d;
    return true;
}
bool set_time(const Date *d) {
    if (!clock_valid(d)) return false;
    desk.clock=*d;
    desk.clock_valid=true;
    desk.rtc_ok=hw_set_time(d);
    desk.ui.dirty=true;
    return true;
}
const char *weather_text(int code) {
    switch(code) {
    case 0:return "晴";
    case 1:return "晴间多云";
    case 2:return "多云";
    case 3:return "阴";
    case 45:case 48:return "雾";
    case 51:case 53:case 55:return "毛毛雨";
    case 56:case 57:case 66:case 67:return "冻雨";
    case 61:return "小雨";
    case 63:return "中雨";
    case 65:return "大雨";
    case 71:return "小雪";
    case 73:return "中雪";
    case 75:return "大雪";
    case 77:return "米雪";
    case 80:case 81:case 82:return "阵雨";
    case 85:case 86:return "阵雪";
    case 95:return "雷雨";
    case 96:case 99:return "雷暴冰雹";
    default:return "未知";
    }
}
int weather_age(void) {
    if (!desk.weather.valid) return -1;
    return (int)(elapsed(desk.weather.received)/60000U);
}
