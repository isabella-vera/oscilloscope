//// button.c
//// Debounced push button on PA8 using EXTI line 8 and a 1 ms SysTick counter.
////
//// Debouncing was attempted


#include "stm32l432xx.h"
#include "clock.h"
#include "button.h"

static const uint8_t btnPin[NUM_BUTTONS] = { BTN_RATE_PIN, BTN_RANGE_PIN };

static volatile uint32_t lastEdge[NUM_BUTTONS];     // clock_millis() at each button's last edge
static volatile uint8_t  pressed[NUM_BUTTONS];      // set by interrupt, cleared by button_was_pressed()

// Shared edge handling for one button
static void handle_edge(button_id b) {
    uint32_t now   = clock_millis();
    uint32_t quiet = now - lastEdge[b];     // time since this button's previous edge
    lastEdge[b] = now;

    uint8_t pinLow = !(BTN_GPIO->IDR & (1u << btnPin[b]));
    if (pinLow && quiet >= BTN_QUIET_MS) {
        pressed[b] = 1;
    }
}

void EXTI9_5_IRQHandler(void) {               // lines 5-9: rate button on line 8
    if (EXTI->PR1 & (1u << BTN_RATE_PIN)) {
        EXTI->PR1 = 1u << BTN_RATE_PIN;       // clear the flag (write 1)
        handle_edge(BTN_RATE);
    }
}

void EXTI15_10_IRQHandler(void) {             // lines 10-15: range button on line 10
    if (EXTI->PR1 & (1u << BTN_RANGE_PIN)) {
        EXTI->PR1 = 1u << BTN_RANGE_PIN;
        handle_edge(BTN_RANGE);
    }
}

void button_init(void) {
    // Clocks: GPIOA for the pins, SYSCFG to route them to the EXTI lines
    RCC->AHB2ENR |= BTN_GPIO_EN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;

    for (uint32_t b = 0; b < NUM_BUTTONS; b++) {
        uint32_t p = btnPin[b];

        // Input mode (MODER = 00) with pull-up (PUPDR = 01)
        BTN_GPIO->MODER &= ~(3u << (2u * p));
        BTN_GPIO->PUPDR  = (BTN_GPIO->PUPDR & ~(3u << (2u * p))) | (1u << (2u * p));

        // EXTI line p comes from port A: its 4-bit field in EXTICR[p/4] = 0000
        SYSCFG->EXTICR[p / 4u] &= ~(0xFu << (4u * (p % 4u)));

        // Interrupt on both edges, clear anything pending, unmask
        EXTI->RTSR1 |= 1u << p;
        EXTI->FTSR1 |= 1u << p;
        EXTI->PR1    = 1u << p;
        EXTI->IMR1  |= 1u << p;

        pressed[b]  = 0;
    }

    // Lower priority than the DMA interrupt (0), so sampling always wins
    NVIC_SetPriority(EXTI9_5_IRQn, 2);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
    NVIC_SetPriority(EXTI15_10_IRQn, 2);
    NVIC_EnableIRQ(EXTI15_10_IRQn);

    // Start the debounce timers from "now" (clock_init() runs the 1 ms tick)
    for (uint32_t b = 0; b < NUM_BUTTONS; b++) lastEdge[b] = clock_millis();
}

uint8_t button_was_pressed(button_id b) {
    if (pressed[b]) {
        pressed[b] = 0;
        return 1;
    }
    return 0;
}