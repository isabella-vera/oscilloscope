// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/15/2026
// button.h
// Push buttons, each wired from a pin to GND. The pins use their internal
// pull-ups, so they read high when released and low when pressed.
// Presses are detected with EXTI interrupts and debounced with the 1 ms tick
// from clock.c. Both buttons must be on port A. Call clock_init() first.

#ifndef BUTTON_H
#define BUTTON_H

#include <stdint.h>

#define BTN_GPIO          GPIOA
#define BTN_GPIO_EN       RCC_AHB2ENR_GPIOAEN
#define BTN_RATE_PIN      4        // PA8  = Nucleo D9: sample rate
#define BTN_RANGE_PIN     7       // PA10 = Nucleo D0: input range
#define BTN_QUIET_MS      20u      // pin must be quiet this long before a press counts

typedef enum { BTN_RATE = 0, BTN_RANGE = 1, NUM_BUTTONS } button_id;

// Set up both pins and their interrupts.
void button_init(void);

// Returns 1 once for each press of that button, 0 otherwise.
uint8_t button_was_pressed(button_id b);

#endif

