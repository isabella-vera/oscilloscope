// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/15/2026
// measure.h
// Measurements on one captured frame: min, max, peak-to-peak and frequency.

#ifndef MEASURE_H
#define MEASURE_H

#include <stdint.h>

typedef struct {
    uint16_t min;       // lowest sample (ADC counts)
    uint16_t max;       // highest sample (ADC counts)
    uint16_t vpp;       // max - min (ADC counts)
    uint32_t freq_hz;   // signal frequency, 0 if it couldn't be measured
    uint16_t edges;     // rising edges found in the frame
} frame_stats;

// Measure a frame of n samples taken at sample_rate samples per second.
void measure_frame(const uint16_t *f, uint32_t n, uint32_t sample_rate, frame_stats *out);

#endif