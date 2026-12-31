#include "main.h"

void SysTick_Handler(void) {HAL_IncTick();}
void Error_Handler(void) {
    __disable_irq();
    __HAL_RCC_GPIOE_CLK_ENABLE();
    GPIOE->MODER=(GPIOE->MODER&~3u)|1u;
    for (;;) {
        GPIOE->ODR^=1u;
        for(volatile unsigned i=0;i<800000;i++) __NOP();
    }
}
void HardFault_Handler(void) {Error_Handler();}
void HAL_MspInit(void) {
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
}
static void clocks(void) {
    if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1_BOOST)!=HAL_OK) Error_Handler();
    RCC_OscInitTypeDef o={0};
    o.OscillatorType=RCC_OSCILLATORTYPE_HSE;
    o.HSEState=RCC_HSE_ON;
    bool external=HAL_RCC_OscConfig(&o)==HAL_OK;
    if (!external) {
        o.OscillatorType=RCC_OSCILLATORTYPE_HSI;
        o.HSIState=RCC_HSI_ON;
        o.HSICalibrationValue=RCC_HSICALIBRATION_DEFAULT;
    }
    o.PLL.PLLState=RCC_PLL_ON;
    o.PLL.PLLSource=external?RCC_PLLSOURCE_HSE:RCC_PLLSOURCE_HSI;
    o.PLL.PLLM=external?RCC_PLLM_DIV2:RCC_PLLM_DIV4;
    o.PLL.PLLN=85;
    o.PLL.PLLP=RCC_PLLP_DIV2;o.PLL.PLLQ=RCC_PLLQ_DIV2;o.PLL.PLLR=RCC_PLLR_DIV2;
    if (HAL_RCC_OscConfig(&o)!=HAL_OK) Error_Handler();
    RCC_ClkInitTypeDef c={0};
    c.ClockType=RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
    c.SYSCLKSource=RCC_SYSCLKSOURCE_PLLCLK;
    c.AHBCLKDivider=RCC_SYSCLK_DIV1;
    c.APB1CLKDivider=c.APB2CLKDivider=RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&c,FLASH_LATENCY_4)!=HAL_OK) Error_Handler();
    SystemCoreClockUpdate();
    __HAL_RCC_GPIOA_CLK_ENABLE();__HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();__HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();__HAL_RCC_GPIOF_CLK_ENABLE();
    CoreDebug->DEMCR|=CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT=0;DWT->CTRL|=DWT_CTRL_CYCCNTENA_Msk;
}
void delay_us(uint32_t us) {
    uint32_t begin=DWT->CYCCNT;
    uint32_t cycles=us*(SystemCoreClock/1000000UL);
    while ((uint32_t)(DWT->CYCCNT-begin)<cycles) __NOP();
}
void pin_init(GPIO_TypeDef *port,uint16_t pins,uint32_t mode,uint32_t pull,uint32_t af) {
    GPIO_InitTypeDef cfg={0};
    cfg.Pin=pins;cfg.Mode=mode;cfg.Pull=pull;cfg.Alternate=af;
    cfg.Speed=GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(port,&cfg);
}
int main(void) {
    HAL_Init();
    clocks();
    set_pin(GPIOE,0,true);set_pin(GPIOE,1,true);
    pin_init(GPIOE,GPIO_PIN_0|GPIO_PIN_1,GPIO_MODE_OUTPUT_PP,GPIO_NOPULL,0);
    /* PA0 also controls ESP GPIO0. Leave this boot strap low on the STM32 side. */
    pin_init(GPIOA,GPIO_PIN_0,GPIO_MODE_INPUT,GPIO_PULLDOWN,0);
    uart_init();
    hw_log("LUMI / ST-12 / STM32G474VET6 170MHz");
    backup_start();
    panel_init();
    input_init();
    backup_poll();
    desk_init(HAL_GetTick());
    gy87_init();
    render();
    hw_light(true);
    hw_log("Ready. K1 hold: touch calibration. K2 hold: setup AP.");
    for (;;) {
        desk.ms=HAL_GetTick();
        uart_poll();
        input_poll();
        gy87_poll();
        backup_poll();
        desk_tick(HAL_GetTick());
        set_pin(GPIOE,0,!desk.net.online);
        set_pin(GPIOE,1,!(desk.net.setup && (desk.ms%1000)<160));
        __WFI();
    }
}
