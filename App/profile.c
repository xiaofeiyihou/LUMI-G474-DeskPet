#include "platform.h"
#include <math.h>
#include <string.h>

typedef struct {
    uint32_t schema, sequence;
    Config cfg;
    uint32_t checksum;
} Record;
typedef union {
    Record value;
    uint64_t aligned[(sizeof(Record)+7)/8];
} Image;
typedef char verify_size[(sizeof(Image)<=2048)?1:-1];

static int current;
static uint32_t sequence;

void defaults(Config *c) {
    memset(c,0,sizeof(*c));
    strcpy(c->name,"LUMI");
    c->rotation=AUTO_ROT;
    c->weather_mins=30;
    c->dim_mins=0;
    c->touch[0]=239.0f/3650.0f;
    c->touch[2]=-14;
    c->touch[4]=319.0f/3650.0f;
    c->touch[5]=-18;
}

bool valid_text(const char *s,unsigned max_len) {
    unsigned n=0;
    while (*s) {
        if ((uint8_t)*s<32 || (uint8_t)*s==127 || ++n>max_len) return false;
        s++;
    }
    return true;
}

bool valid_password(const char *s) {
    return valid_text(s,63) && (!*s || strlen(s)>=8);
}

bool valid_config(const Config *c) {
    if (!memchr(c->ssid,0,sizeof c->ssid) || !memchr(c->password,0,sizeof c->password)
          || !memchr(c->name,0,sizeof c->name)) return false;
    if (!valid_text(c->ssid,32) || !valid_password(c->password)
          || !*c->name || !valid_text(c->name,12)) return false;
    if (c->qnh_pa && (c->qnh_pa<85000 || c->qnh_pa>110000)) return false;
    if (c->rotation>4 || c->theme>2 || c->mount>3 || c->mag_map>15 ||
        c->declination10 < -1800 || c->declination10>1800 ||
        c->touch_ok>1 || c->mag_ok>1 || c->dim_mins>60 ||
        (c->weather_mins!=15 && c->weather_mins!=30 && c->weather_mins!=60)) return false;
    for (unsigned i=0;i<6;i++)
        if (!isfinite(c->touch[i]) || fabsf(c->touch[i])>900) return false;
    for (unsigned i=0;i<3;i++)
        if (c->mag_ok && c->mag_span[i]<400) return false;
    return true;
}

static uint32_t crc32(const void *data,size_t n) {
    const uint8_t *p=data;
    uint32_t crc=0xffffffffU;
    while (n--) {
        crc^=*p++;
        for(int i=0;i<8;i++) crc=(crc>>1)^((crc&1)?0xedb88320U:0U);
    }
    return ~crc;
}

static bool valid_record(const Record *r) {
    return r->schema==CONFIG_SCHEMA && r->checksum==crc32(r,offsetof(Record,checksum))
            && valid_config(&r->cfg);
}

void cfg_load(void) {
    sequence=0;
    current=-1;
    defaults(&desk.cfg);
    for (int i=0;i<2;i++) {
        const Record *r=hw_slot((unsigned)i);
        if (!r || (current>=0 && (int32_t)(r->sequence-sequence)<=0)) continue;
        Config restored;
        if (r->schema==0x4C550103UL) {
            /* The previous record ended before qnh_pa. Do not discard touch,
               magnetic calibration or network settings on firmware upgrade. */
            size_t legacy=offsetof(Record,cfg)+offsetof(Config,qnh_pa);
            uint32_t stored=0;
            memcpy(&stored,(const uint8_t*)r+legacy,sizeof stored);
            if (stored!=crc32(r,legacy)) continue;
            defaults(&restored);
            memcpy(&restored,&r->cfg,offsetof(Config,qnh_pa));
            if (!valid_config(&restored)) continue;
        } else if (valid_record(r)) restored=r->cfg;
        else continue;
        desk.cfg=restored;
        current=i;
        sequence=r->sequence;
    }
    desk.saved=current>=0;
}

/* The old slot stays intact until a new record has been programmed and read back. */
bool save_config(const Config *cfg) {
    if (!valid_config(cfg)) return false;
    Image image;
    memset(&image,0,sizeof image);
    image.value.schema=CONFIG_SCHEMA;
    image.value.sequence=sequence+1;
    image.value.cfg=*cfg;
    Config *clean=&image.value.cfg;
    memset(clean->password+strlen(clean->password),0,sizeof clean->password-strlen(clean->password));
    memset(clean->ssid+strlen(clean->ssid),0,sizeof clean->ssid-strlen(clean->ssid));
    memset(clean->name+strlen(clean->name),0,sizeof clean->name-strlen(clean->name));
    if (current>=0 && !memcmp(clean,&desk.cfg,sizeof(Config)) && desk.saved) return true;
    image.value.checksum=crc32(&image.value,offsetof(Record,checksum));
    int slot=(current==0 ? 1 : 0);
    bool ok=hw_store((unsigned)slot,&image,sizeof image);
    const Record *check=hw_slot((unsigned)slot);
    desk.saved=ok && check && valid_record(check) && check->sequence==image.value.sequence;
    if (desk.saved) {
        current=slot;
        sequence++;
        desk.cfg=*clean;
        desk.ui.dirty=true;
    } else hw_log("CFG write/verify failed");
    memset(&image,0,sizeof image);
    return desk.saved;
}
