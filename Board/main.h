#ifndef LUMI_BOARD_H
#define LUMI_BOARD_H
#include "stm32g4xx_hal.h"
#include "platform.h"

void Error_Handler(void);
void SysTick_Handler(void);
void HardFault_Handler(void);
void USART3_IRQHandler(void);
void delay_us(uint32_t us);
void panel_init(void);
void input_init(void);
void input_poll(void);
void gy87_init(void);
void gy87_poll(void);
void backup_start(void);
void backup_poll(void);
void uart_init(void);
void uart_poll(void);
void pin_init(GPIO_TypeDef *port,uint16_t pins,uint32_t mode,uint32_t pull,uint32_t af);
static inline void set_pin(GPIO_TypeDef *port,unsigned bit,bool high) {
    port->BSRR=1UL<<(bit+(high?0:16));
}
static inline bool read_pin(GPIO_TypeDef *port,unsigned bit) {
    return (port->IDR&(1UL<<bit))!=0;
}

#endif
