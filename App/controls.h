#ifndef LUMI_CONTROLS_H
#define LUMI_CONTROLS_H
#include "desk.h"

typedef enum {
    A_NONE,A_PAGE,A_BACK,A_PET,A_FEED,A_SCAN,A_AP,A_JOIN,A_MANUAL,A_KEY,A_RESCAN,
    A_ERASE,A_SYMBOL,A_CASE,A_OK,A_SHOW,A_PREV,A_NEXT,A_ROTATE,A_THEME,A_MAG,
    A_MAG_END,A_ZERO,A_CLEAR_ZERO,A_CLOCK_FIELD,A_CLOCK_SET,A_WEATHER,A_FORGET,A_RETRY,
    A_ALT_ADJUST,A_ALT_SET,A_ALT_AUTO
} Action;
typedef struct { int16_t x,y,w,h; Action action; int arg; } Hit;
void hits_clear(void);
void hit(int x,int y,int w,int h,Action a,int arg);
Hit hit_at(int x,int y);
void activate(Action a,int arg);
const char *keycaps(int mode);
int wifi_rows(void);
bool is_main(Page page);
const char *link_label(void);
const char *direction_name(void);
const char *theme_name(void);
Expression expression(void);

#endif
