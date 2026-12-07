// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/15/2026
// range.h
// Input range selection for the analog front end.
//
// Front end: input -> switched divider (k) -> op amp 1 gain (G) -> +1.65 V shift -> ADC
//   V_adc = V_mid + A * V_in,  where A = k * G
// so the firmware converts back with
//   V_in = (V_adc - V_mid) / A
//
// Each range turns on at most one divider leg (R2) and at most one gain leg (R_g).
// One output pin per leg: high = that leg's switch closed.

#ifndef HORIZONTAL_ZOOM_H
#define HORIZONTAL_ZOOM_H

#include <stdint.h>

// ---------------- Leg control pins (all on port A) ----------------
#define RANGE_GPIO        GPIOA
#define RANGE_GPIO_EN     RCC_AHB2ENR_GPIOAEN
#define LEG_R2_4K3_PIN    10      // PA0 = Nucleo A0: divider leg 4.3 kOhm  (k = 0.301)
#define LEG_R2_15K_PIN    12      // PA1 = Nucleo A1: divider leg 15 kOhm   (k = 0.600)
#define LEG_RG_10K_PIN    9      // PA3 = Nucleo A2: gain leg 10 kOhm      (G = 2)
#define LEG_RG_2K5_PIN    6      // PA4 = Nucleo A3: gain leg 2.5 kOhm     (G = 5)

#define NUM_RANGES           5u
#define DEFAULT_RANGE_INDEX  0u  // start on +-5 V, the largest range, so nothing clips at power-up

// Set up the leg pins and switch to the default range.
void range_init(void);

// Step to the next range (wraps around) and set the leg pins for it.
void range_next(void);

uint8_t     range_get_index(void);
const char *range_get_name(void);        // e.g. "+-5 V"

// ADC counts -> input voltage in mV (signed), using this range's calibration.
int32_t range_counts_to_input_mv(uint16_t counts);

// A difference in ADC counts (e.g. max - min) -> input mV. No midpoint needed.
int32_t range_diff_to_input_mv(uint16_t diffCounts);

#endif // RANGE_H


