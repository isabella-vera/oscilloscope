// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/16/2026
// clock.c

#include "stm32l432xx.h"
#include "clock.h"

static volatile uint32_t msTicks = 0;      // milliseconds since clock_init()

void SysTick_Handler(void) {
    msTicks++;
}

uint32_t clock_millis(void) {
    return msTicks;
}

void clock_init(void) {
    // Flash needs 4 wait states at 80 MHz (voltage range 1, the reset default).
    // Also turn on prefetch and the instruction/data caches.
    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_4WS
               | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_4WS);

    // PLL must be off while it's configured
    RCC->CR &= ~RCC_CR_PLLON;
    while (RCC->CR & RCC_CR_PLLRDY);

    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_MSI          // input: MSI (4 MHz)
                 | (0u  << RCC_PLLCFGR_PLLM_Pos)    // M = 1
                 | (40u << RCC_PLLCFGR_PLLN_Pos)    // N = 40  -> VCO 160 MHz
                 | (0u  << RCC_PLLCFGR_PLLR_Pos)    // R = 2   -> 80 MHz
                 | RCC_PLLCFGR_PLLREN;              // enable the R output

    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY));

    // Switch SYSCLK to the PLL
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL);

    // 1 ms tick (used for button debouncing and the 30 Hz frame schedule).
    // Lowest interrupt priority, so it never delays the DMA interrupt.
    SysTick_Config(SYSCLK_HZ / 1000u);
    NVIC_SetPriority(SysTick_IRQn, 3);
}