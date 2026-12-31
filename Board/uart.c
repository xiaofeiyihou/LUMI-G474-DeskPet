#include "main.h"
#include <string.h>

#define RX_LEN 4096U
#define TX_LEN 2048U
static volatile uint16_t rx_get,rx_put,tx_get,tx_put;
static uint8_t rx[RX_LEN],tx[TX_LEN];
static volatile bool overflow;

void uart_init(void) {
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_USART3_CLK_ENABLE();
    pin_init(GPIOA,GPIO_PIN_9|GPIO_PIN_10,GPIO_MODE_AF_PP,GPIO_PULLUP,GPIO_AF7_USART1);
    pin_init(GPIOB,GPIO_PIN_10|GPIO_PIN_11,GPIO_MODE_AF_PP,GPIO_PULLUP,GPIO_AF7_USART3);
    USART1->CR1=0;
    USART1->BRR=(HAL_RCC_GetPCLK2Freq()+57600)/115200;
    USART1->CR1=USART_CR1_UE|USART_CR1_TE;
    NVIC_SetPriority(USART3_IRQn,2);
}
void hw_log(const char *s) {
    /* Only status strings are logged. No AT command echo or supplied credentials. */
    while(*s) {
        while(!(USART1->ISR&USART_ISR_TXE)){}
        USART1->TDR=(uint8_t)*s++;
    }
    while(!(USART1->ISR&USART_ISR_TXE)){}
    USART1->TDR='\r';
    while(!(USART1->ISR&USART_ISR_TXE)){}
    USART1->TDR='\n';
}
void hw_baud(uint32_t baud) {
    NVIC_DisableIRQ(USART3_IRQn);
    USART3->CR1=0;
    USART3->CR2=0;
    USART3->CR3=0;
    USART3->BRR=(HAL_RCC_GetPCLK1Freq()+baud/2)/baud;
    USART3->ICR=USART_ICR_ORECF|USART_ICR_FECF|USART_ICR_NECF|USART_ICR_PECF;
    rx_get=rx_put=tx_get=tx_put=0;overflow=false;
    USART3->CR1=USART_CR1_UE|USART_CR1_TE|USART_CR1_RE|USART_CR1_RXNEIE;
    NVIC_ClearPendingIRQ(USART3_IRQn);
    NVIC_EnableIRQ(USART3_IRQn);
}
void USART3_IRQHandler(void) {
    uint32_t flags=USART3->ISR;
    if (flags&(USART_ISR_ORE|USART_ISR_FE|USART_ISR_NE|USART_ISR_PE)) {
        USART3->ICR=USART_ICR_ORECF|USART_ICR_FECF|USART_ICR_NECF|USART_ICR_PECF;
        if (flags&USART_ISR_ORE) overflow=true;
    }
    if (flags&USART_ISR_RXNE) {
        uint8_t ch=(uint8_t)USART3->RDR;
        unsigned next=(rx_put+1)&(RX_LEN-1);
        if (next==rx_get) overflow=true;
        else {rx[rx_put]=ch;__DMB();rx_put=(uint16_t)next;}
    }
    if ((flags&USART_ISR_TXE) && (USART3->CR1&USART_CR1_TXEIE)) {
        if (tx_get==tx_put) USART3->CR1&=~USART_CR1_TXEIE;
        else {USART3->TDR=tx[tx_get];tx_get=(tx_get+1)&(TX_LEN-1);}
    }
}
bool hw_send(const void *p,size_t n) {
    if (n>((tx_get-tx_put-1)&(TX_LEN-1U))) return false;
    unsigned pos=tx_put;
    const uint8_t *s=p;
    while(n--) {tx[pos]=*s++;pos=(pos+1)&(TX_LEN-1);}
    __DMB();
    tx_put=(uint16_t)pos;
    USART3->CR1|=USART_CR1_TXEIE;
    return true;
}
void uart_poll(void) {
    if (overflow) {net_overrun();return;}
    for(unsigned count=0;count<2048 && rx_get!=rx_put;count++) {
        uint8_t ch=rx[rx_get];
        rx_get=(rx_get+1)&(RX_LEN-1);
        net_feed(ch);
    }
}
