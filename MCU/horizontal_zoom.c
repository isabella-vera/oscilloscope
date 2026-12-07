// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/15/2026
// range.c
// Input range selection and ADC-to-input-voltage conversion.

// range.c
// Input range selection and ADC-to-input-voltage conversion.

//#include "stm32l432xx.h"
//#include "trigger.h"            // counts_to_mv()
//#include "horizontal_zoom.h"    // leg pins, NUM_RANGES, function declarations

//// Bits for which legs are switched on
//#define LEG_4K3   (1u << 0)
//#define LEG_15K   (1u << 1)
//#define LEG_RG10K (1u << 2)
//#define LEG_RG2K5 (1u << 3)

//typedef struct {
//    const char *name;
//    uint8_t     legs;        // which leg switches are closed
//    int32_t     vmid_mv;     // ADC voltage with the input shorted to ground (V_mid)
//    int32_t     gain_x1000;  // overall gain A = k * G, times 1000
//} range_setting;

//// Calibration values (nominal). Replace with measured values per range:
////   1. Short the input to ground, read the ADC voltage  -> vmid_mv
////   2. Apply a known DC voltage V_cal (~80% of full scale), read V_adc
////      -> gain_x1000 = 1000 * (V_adc - V_mid) / V_cal
//static range_setting ranges[NUM_RANGES] = {
//    //  name        legs        vmid_mv  gain_x1000      k      G
//    { "+-5 V",    LEG_4K3,      1650,    301 },    // 0.301 x 1
//    { "+-2.5 V",  LEG_15K,      1650,    600 },    // 0.600 x 1
//    { "+-1.5 V",  0,            1650,    990 },    // 0.990 x 1 (all legs open)
//    { "+-0.75 V", LEG_RG10K,    1650,   1980 },    // 0.990 x 2
//    { "+-0.3 V",  LEG_RG2K5,    1650,   4950 },    // 0.990 x 5
//};

//static uint8_t rangeIndex = DEFAULT_RANGE_INDEX;

//static const uint8_t legPins[4] = {
//    LEG_R2_4K3_PIN, LEG_R2_15K_PIN, LEG_RG_10K_PIN, LEG_RG_2K5_PIN
//};

//// Set the leg pins for the current range. All legs are opened first, then the
//// new ones closed ("break before make"), so two legs are never on together.
//static void apply_range(void) {
//    uint32_t allOff = 0, on = 0;
//    for (uint32_t i = 0; i < 4u; i++) {
//        allOff |= 1u << (legPins[i] + 16u);              // BSRR upper half = reset (low)
//        if (ranges[rangeIndex].legs & (1u << i)) {
//            on |= 1u << legPins[i];                       // BSRR lower half = set (high)
//        }
//    }
//    RANGE_GPIO->BSRR = allOff;
//    RANGE_GPIO->BSRR = on;
//}

//void range_init(void) {
//    RCC->AHB2ENR |= RANGE_GPIO_EN;

//    for (uint32_t i = 0; i < 4u; i++) {
//        uint32_t p = legPins[i];
//        RANGE_GPIO->BSRR   = 1u << (p + 16u);                                          // start low (open)
//        RANGE_GPIO->MODER  = (RANGE_GPIO->MODER & ~(3u << (2u * p))) | (1u << (2u * p)); // output
//        RANGE_GPIO->OTYPER &= ~(1u << p);                                              // push-pull
//        RANGE_GPIO->PUPDR  &= ~(3u << (2u * p));                                       // no pull
//    }
//    apply_range();
//}

//void range_next(void) {
//    rangeIndex = (uint8_t)((rangeIndex + 1u) % NUM_RANGES);
//    apply_range();
//}

//uint8_t     range_get_index(void) { return rangeIndex; }
//const char *range_get_name(void)  { return ranges[rangeIndex].name; }

//int32_t range_counts_to_input_mv(uint16_t counts) {
//    int32_t vadc = (int32_t)counts_to_mv(counts);
//    return ((vadc - ranges[rangeIndex].vmid_mv) * 1000) / ranges[rangeIndex].gain_x1000;
//}

//int32_t range_diff_to_input_mv(uint16_t diffCounts) {
//    int32_t vadc = (int32_t)counts_to_mv(diffCounts);
//    return (vadc * 1000) / ranges[rangeIndex].gain_x1000;
//}

#include "stm32l432xx.h"
#include "trigger.h"     // counts_to_mv()
#include "horizontal_zoom.h"

// Bits for which legs are switched on
#define LEG_4K3   (1u << 0)
#define LEG_15K   (1u << 1)
#define LEG_RG10K (1u << 2)
#define LEG_RG2K5 (1u << 3)

typedef struct {
    const char *name;
    uint8_t     legs;        // which leg switches are closed
    int32_t     vmid_mv;     // ADC voltage with the input shorted to ground (V_mid)
    int32_t     gain_x1000;  // overall gain A = k * G, times 1000
} range_setting;

// Calibration values. These are the NOMINAL values from the design
// (V_mid = 1.65 V; the ranges with no divider leg use k = 0.990 because of the
// 1 MOhm pull-down). Replace them with measured values:
//   1. Short the input to ground, read the ADC voltage  -> vmid_mv
//   2. Apply a known DC voltage V_cal (~80% of full scale), read V_adc
//      -> gain_x1000 = 1000 * (V_adc - V_mid) / V_cal
static range_setting ranges[NUM_RANGES] = {
    //  name        legs        vmid_mv  gain_x1000      k      G
    { "+-5 V",    LEG_4K3,      1650,    320 },    // 0.301 x 1
    { "+-2.5 V",  LEG_15K,      1650,    600 },    // 0.600 x 1
    { "+-1.5 V",  0,            1650,    990 },    // 0.990 x 1 (all legs open)
    { "+-0.75 V", LEG_RG10K,    1650,   1980 },    // 0.990 x 2
    { "+-0.3 V",  LEG_RG2K5,    1650,   4950 },    // 0.990 x 5
};

static uint8_t rangeIndex = DEFAULT_RANGE_INDEX;

static const uint8_t legPins[4] = {
    LEG_R2_4K3_PIN, LEG_R2_15K_PIN, LEG_RG_10K_PIN, LEG_RG_2K5_PIN
};

// Set the leg pins for the current range. All legs are opened first, then the
// new ones closed ("break before make"), so two legs are never on together.
static void apply_range(void) {
    uint32_t allOff = 0, on = 0;
    for (uint32_t i = 0; i < 4u; i++) {
        allOff |= 1u << (legPins[i] + 16u);              // BSRR upper half = reset (low)
        if (ranges[rangeIndex].legs & (1u << i)) {
            on |= 1u << legPins[i];                       // BSRR lower half = set (high)
        }
    }
    RANGE_GPIO->BSRR = allOff;
    RANGE_GPIO->BSRR = on;
}

void range_init(void) {
    RCC->AHB2ENR |= RANGE_GPIO_EN;

    for (uint32_t i = 0; i < 4u; i++) {
        uint32_t p = legPins[i];
        RANGE_GPIO->BSRR   = 1u << (p + 16u);                                  // start low (open)
        RANGE_GPIO->MODER  = (RANGE_GPIO->MODER & ~(3u << (2u * p))) | (1u << (2u * p)); // output
        RANGE_GPIO->OTYPER &= ~(1u << p);                                      // push-pull
        RANGE_GPIO->PUPDR  &= ~(3u << (2u * p));                               // no pull
    }
    apply_range();
}

void range_next(void) {
    rangeIndex = (uint8_t)((rangeIndex + 1u) % NUM_RANGES);
    apply_range();
}

uint8_t     range_get_index(void) { return rangeIndex; }
const char *range_get_name(void)  { return ranges[rangeIndex].name; }

int32_t range_counts_to_input_mv(uint16_t counts) {
    int32_t vadc = (int32_t)counts_to_mv(counts);
    return ((vadc - ranges[rangeIndex].vmid_mv) * 1000) / ranges[rangeIndex].gain_x1000;
}

int32_t range_diff_to_input_mv(uint16_t diffCounts) {
    int32_t vadc = (int32_t)counts_to_mv(diffCounts);
    return (vadc * 1000) / ranges[rangeIndex].gain_x1000;
}