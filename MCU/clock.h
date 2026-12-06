// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/16/2026
//clock.h
// Sets the STM32L432KC system clock to 80 MHz (MSI 4 MHz -> PLL).

#ifndef CLOCK_H
#define CLOCK_H

#define SYSCLK_HZ  80000000u   // core, AHB, APB1, APB2, timers and ADC all run at this

#include <stdint.h>

// Set the 80 MHz clock and start a 1 ms tick.
void clock_init(void);

// Milliseconds since clock_init() (wraps after ~49 days).
uint32_t clock_millis(void);

#endif // CLOCK_H