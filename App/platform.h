#ifndef LUMI_PLATFORM_H
#define LUMI_PLATFORM_H
#include "desk.h"

/* Hardware boundary used by the board, desktop simulator and integration tests. */
bool hw_read_time(Date *d);
bool hw_set_time(const Date *d);
bool hw_entropy(uint32_t *value);
void hw_light(bool on);
void hw_rotate(int rotation);
void hw_flush(int x,int y,int w,int h,const uint16_t *pixels);
void hw_baud(uint32_t baud);
bool hw_send(const void *payload,size_t len);
void hw_log(const char *text);
const char *hw_panel(void);

#define SLOT_LEN 4096u
const void *hw_slot(unsigned slot);
bool hw_store(unsigned slot,const void *record,size_t length);
void cfg_load(void);

#endif
