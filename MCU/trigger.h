////// Esteban Gonzalez and Isabella Vera
////// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
////// 11/15/2026
////// trigger.h
////// Header file for trigger. Sets all the settings necessary. 

#ifndef TRIGGER_H
#define TRIGGER_H

#include <stdint.h>
// Measurement signal pin
#define TRIG_GPIO        GPIOB
#define TRIG_GPIO_EN     RCC_AHB2ENR_GPIOBEN
#define TRIG_PIN         0
#define TRIG_ADC_CH      15                   // if changed, also change the SMP15 lines in trigger.c

// Trigger Voltage Pin
#define LEVEL_GPIO       GPIOA
#define LEVEL_GPIO_EN    RCC_AHB2ENR_GPIOAEN
#define LEVEL_PIN        5
#define LEVEL_ADC_CH     10                   // if changed, also change the SMP10 lines in trigger.c
#define LEVEL_ADC_SMP    6u
#define LEVEL_AVERAGE    8u

//  Sampling
// The sample rate is chosen from a table in trigger.c (1 MSa/s, 100 kSa/s,
// 10 kSa/s, 1 kSa/s). trigger_next_rate() steps through it (button on PA8).
#define NUM_RATES           4u
#define DEFAULT_RATE_INDEX  1u     // start at 100 kSa/s

//  Frame
#define FRAME_SAMPLES       640u   // one sample per pixel column; packed 9 bits each into the FPGA message
#define PRETRIGGER_SAMPLES  160u   // samples shown before the trigger (1/4 of the frame)
#define AUTO_TIMEOUT_MS     100u   // no trigger this long still send a frame over
                                   // (stretched to at least 2 frames' worth at slow rates)

//  Trigger
#define VREF_MV            3300u   // 4095 counts = 3.3 V
#define ADC_MAX            4095u   // 12-bit ADC
#define HYSTERESIS_MV      150u    // must drop this far below the level to retrigger


//  Functions

// Set up the pin, ADC, DMA and TIM6, then start capturing the first frame
void trigger_init(void);

// 1 when a complete frame is waiting to be sent
uint8_t trigger_frame_ready(void);

// Return the pointer for the array of measured voltages for our frame since
const uint16_t *trigger_get_frame(void);

// 1 if the frame was captured on a trigger, 0 if it came from the auto timeout
uint8_t trigger_frame_was_triggered(void);

// Call after you've finished with the frame to start capturing the next one
void trigger_rearm(void);

// Switch to the next sample rate (wraps around) and restart the capture right away
void trigger_next_rate(void);

// Discard the frame in progress and start a new one now (e.g. after a range change)
void trigger_restart(void);

// Current sample rate in samples per second, and its index in the table (0 = fastest)
uint32_t trigger_get_sample_rate(void);
uint8_t  trigger_get_rate_index(void);

// Trigger level and re-arm level (in ADC counts) used for the current frame
uint16_t trigger_get_level(void);
uint16_t trigger_get_rearm_level(void);

// Convert ADC counts to millivolts
uint32_t counts_to_mv(uint16_t counts);

#endif