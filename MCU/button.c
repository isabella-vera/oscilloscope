// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/15/2026
// button.c
// Debouncing was attempted


 //button.c
 //Debounced push buttons on any port-A pins (set in button.h), using EXTI
 //interrupts and the 1 ms tick from clock.c (clock_millis()).

 //A press is only accepted when the pin is low now AND there were no edges
 //for at least BTN_QUIET_MS before it, so contact bounce is ignored.

 //EXTI lines 0-4 each have their own interrupt; lines 5-9 share EXTI9_5 and
 //lines 10-15 share EXTI15_10. Every handler checks all the buttons and clears
 //their flags, so any port-A pins work without editing this file.

#include "stm32l432xx.h"
#include "clock.h"
#include "button.h"

static const uint8_t btnPin[NUM_BUTTONS] = { BTN_RATE_PIN, BTN_RANGE_PIN };

static volatile uint32_t lastEdge[NUM_BUTTONS];     // clock_millis() at each button's last edge
static volatile uint8_t  pressed[NUM_BUTTONS];      // set by interrupt, cleared by button_was_pressed()

// Check every button whose EXTI flag is set
static void handle_buttons(void) {
    for (uint32_t b = 0; b < NUM_BUTTONS; b++) {
        uint32_t mask = 1u << btnPin[b];
        if (EXTI->PR1 & mask) {
            EXTI->PR1 = mask;                       // clear the flag (write 1)

            uint32_t now   = clock_millis();
            uint32_t quiet = now - lastEdge[b];     // time since this button's previous edge
            lastEdge[b] = now;

            uint8_t pinLow = !(BTN_GPIO->IDR & mask);
            if (pinLow && quiet >= BTN_QUIET_MS) {
                pressed[b] = 1;
            }
        }
    }
}

// All the EXTI interrupts that a port-A pin can use
void EXTI0_IRQHandler(void)     { handle_buttons(); }
void EXTI1_IRQHandler(void)     { handle_buttons(); }
void EXTI2_IRQHandler(void)     { handle_buttons(); }
void EXTI3_IRQHandler(void)     { handle_buttons(); }
void EXTI4_IRQHandler(void)     { handle_buttons(); }
void EXTI9_5_IRQHandler(void)   { handle_buttons(); }
void EXTI15_10_IRQHandler(void) { handle_buttons(); }

// Which interrupt serves EXTI line p
static IRQn_Type irq_for_pin(uint32_t p) {
    switch (p) {
        case 0:  return EXTI0_IRQn;
        case 1:  return EXTI1_IRQn;
        case 2:  return EXTI2_IRQn;
        case 3:  return EXTI3_IRQn;
        case 4:  return EXTI4_IRQn;
        default: return (p <= 9u) ? EXTI9_5_IRQn : EXTI15_10_IRQn;
    }
}

void button_init(void) {
    // Clocks: GPIOA for the pins, SYSCFG to route them to the EXTI lines
    RCC->AHB2ENR |= BTN_GPIO_EN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;

    for (uint32_t b = 0; b < NUM_BUTTONS; b++) {
        uint32_t p = btnPin[b];

        // Input mode (MODER = 00) with internal pull-up (PUPDR = 01)
        BTN_GPIO->MODER &= ~(3u << (2u * p));
        BTN_GPIO->PUPDR  = (BTN_GPIO->PUPDR & ~(3u << (2u * p))) | (1u << (2u * p));

        // EXTI line p comes from port A: its 4-bit field in EXTICR[p/4] = 0000
        SYSCFG->EXTICR[p / 4u] &= ~(0xFu << (4u * (p % 4u)));

        // Interrupt on both edges, clear anything pending, unmask
        EXTI->RTSR1 |= 1u << p;
        EXTI->FTSR1 |= 1u << p;
        EXTI->PR1    = 1u << p;
        EXTI->IMR1  |= 1u << p;

        // Lower priority than the DMA interrupt (0), so sampling always wins
        NVIC_SetPriority(irq_for_pin(p), 2);
        NVIC_EnableIRQ(irq_for_pin(p));

        pressed[b]  = 0;
        lastEdge[b] = clock_millis();
    }
}

uint8_t button_was_pressed(button_id b) {
    if (pressed[b]) {
        pressed[b] = 0;
        return 1;
    }
    return 0;
}

