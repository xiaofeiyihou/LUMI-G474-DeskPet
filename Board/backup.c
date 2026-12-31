#include "main.h"
#include <string.h>

#define RTC_TAG 0x4C554D49UL
#define SLOT_START 0x0807E000UL
static RTC_HandleTypeDef hrtc;
static bool enabled,starting;
static uint32_t began;

void backup_start(void) {
    HAL_PWR_EnableBkUpAccess();
    __HAL_RCC_RTCAPB_CLK_ENABLE();
    __HAL_RCC_HSI48_ENABLE();
    __HAL_RCC_RNG_CONFIG(RCC_RNGCLKSOURCE_HSI48);
    __HAL_RCC_RNG_CLK_ENABLE();
    uint32_t sel=RCC->BDCR&RCC_BDCR_RTCSEL;
    /* Preserve an existing backup domain with another clock source. */
    if (sel && sel!=RCC_RTCCLKSOURCE_LSE) {hw_log("RTC source busy: using software clock");return;}
    if (!(RCC->BDCR&RCC_BDCR_LSEON)) {
        __HAL_RCC_LSEDRIVE_CONFIG(RCC_LSEDRIVE_MEDIUMHIGH);
        __HAL_RCC_LSE_CONFIG(RCC_LSE_ON);
    }
    starting=true;began=HAL_GetTick();
}
void backup_poll(void) {
    if (!starting) return;
    if (!(RCC->BDCR&RCC_BDCR_LSERDY)) {
        if (HAL_GetTick()-began>6000U) {starting=false;hw_log("LSE not ready: software clock");}
        return;
    }
    starting=false;
    __HAL_RCC_RTC_CONFIG(RCC_RTCCLKSOURCE_LSE);
    __HAL_RCC_RTC_ENABLE();
    hrtc.Instance=RTC;
    hrtc.Init.HourFormat=RTC_HOURFORMAT_24;
    hrtc.Init.AsynchPrediv=127;
    hrtc.Init.SynchPrediv=255;
    hrtc.Init.OutPut=RTC_OUTPUT_DISABLE;
    hrtc.Init.OutPutType=RTC_OUTPUT_TYPE_OPENDRAIN;
    hrtc.Init.OutPutPolarity=RTC_OUTPUT_POLARITY_HIGH;
    enabled=HAL_RTC_Init(&hrtc)==HAL_OK;
    if (enabled && desk.clock_valid) hw_set_time(&desk.clock);
    hw_log(enabled?"RTC LSE ready":"RTC init failed");
}
bool hw_read_time(Date *out) {
    if (!enabled || TAMP->BKP0R!=RTC_TAG) return false;
    RTC_TimeTypeDef t={0};
    RTC_DateTypeDef d={0};
    if (HAL_RTC_GetTime(&hrtc,&t,RTC_FORMAT_BIN)!=HAL_OK ||
        HAL_RTC_GetDate(&hrtc,&d,RTC_FORMAT_BIN)!=HAL_OK) return false;
    *out=(Date){d.Year+2000,d.Month,d.Date,t.Hours,t.Minutes,t.Seconds};
    return clock_valid(out);
}
bool hw_set_time(const Date *date) {
    if (!enabled || !clock_valid(date)) return false;
    RTC_DateTypeDef d={0};RTC_TimeTypeDef t={0};
    d.Year=(uint8_t)(date->year-2000);
    d.Month=(uint8_t)date->month;d.Date=(uint8_t)date->day;
    int dow=weekday(date);
    d.WeekDay=(uint8_t)(dow?dow:7);
    t.Hours=(uint8_t)date->hour;t.Minutes=(uint8_t)date->minute;t.Seconds=(uint8_t)date->second;
    t.DayLightSaving=RTC_DAYLIGHTSAVING_NONE;t.StoreOperation=RTC_STOREOPERATION_RESET;
    TAMP->BKP0R=0;
    if (HAL_RTC_SetDate(&hrtc,&d,RTC_FORMAT_BIN)!=HAL_OK ||
        HAL_RTC_SetTime(&hrtc,&t,RTC_FORMAT_BIN)!=HAL_OK) return false;
    TAMP->BKP0R=RTC_TAG;
    return true;
}

bool hw_entropy(uint32_t *out) {
    static uint32_t previous;
    if (!(RCC->CRRCR&RCC_CRRCR_HSI48RDY)) return false;
    if (!(RNG->CR&RNG_CR_RNGEN)) RNG->CR=RNG_CR_RNGEN;
    uint32_t start=HAL_GetTick();
    do {
        uint32_t sr=RNG->SR;
        if (sr&(RNG_SR_CECS|RNG_SR_SECS|RNG_SR_SEIS|RNG_SR_CEIS)) {
            RNG->CR=0;RNG->SR=0;return false;
        }
        if (sr&RNG_SR_DRDY) {
            uint32_t v=RNG->DR;
            if (!v || v==previous) continue;
            previous=v;*out=v;return true;
        }
    }while(HAL_GetTick()-start<15);
    return false;
}
const void *hw_slot(unsigned slot) {
    if (slot>1 || *(const volatile uint16_t*)FLASHSIZE_BASE!=512) return NULL;
    return (const void *)(SLOT_START+slot*SLOT_LEN);
}

bool hw_store(unsigned slot,const void *p,size_t len) {
    const uint8_t *target=hw_slot(slot);
    if (!target || len>2048 || (len&7) || !len) return false;
    const uint32_t addr=(uint32_t)target;
    const bool dual=(FLASH->OPTR&FLASH_OPTR_DBANK)!=0;
    if (dual && (SYSCFG->MEMRMP&SYSCFG_MEMRMP_FB_MODE)) return false;
    FLASH_EraseInitTypeDef e={0};
    e.TypeErase=FLASH_TYPEERASE_PAGES;
    e.Banks=dual?FLASH_BANK_2:FLASH_BANK_1;
    e.Page=dual?(addr-0x08040000UL)/2048UL:(addr-FLASH_BASE)/4096UL;
    e.NbPages=1;
    if (HAL_FLASH_Unlock()!=HAL_OK) return false;
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_SR_ERRORS|FLASH_FLAG_EOP);
    uint32_t failed=0;
    bool ok=HAL_FLASHEx_Erase(&e,&failed)==HAL_OK;
    for(size_t i=0;i<len && ok;i+=8) {
        uint64_t v;
        memcpy(&v,(const uint8_t*)p+i,sizeof v);
        ok=HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,addr+i,v)==HAL_OK;
    }
    HAL_FLASH_Lock();
    return ok && !memcmp(target,p,len);
}
