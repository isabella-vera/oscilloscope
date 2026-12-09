// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/15/2026 
//measure.c
// Frequency is measured by counting rising edges across the frame:
//
//   - Threshold = halfway between min and max, so it works wherever the
//     trigger-level pot is set and whatever the signal's offset is.
//   - Hysteresis = 10% of peak-to-peak (same idea as the trigger): the signal
//     must drop below (mid - hyst) before the next rise above (mid + hyst)
//     counts, so noise near the middle can't add extra edges.
//   - Frequency = (edges - 1) periods / time from first edge to last edge.
//     Averaging over every period in the frame is much more accurate than
//     timing a single period.

#include "measure.h"

#define MIN_VPP_COUNTS  50u   // ~40 mV: below this it's treated as flat (no frequency)

void measure_frame(const uint16_t *f, uint32_t n, uint32_t sample_rate, frame_stats *out) {
    // Min and max
    uint16_t lo = 0xFFFF, hi = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (f[i] < lo) lo = f[i];
        if (f[i] > hi) hi = f[i];
    }
    out->min     = lo;
    out->max     = hi;
    out->vpp     = (uint16_t)(hi - lo);
    out->freq_hz = 0;
    out->edges   = 0;

    if (out->vpp < MIN_VPP_COUNTS) return;      // flat signal: no frequency

    // Thresholds around the middle of the signal  
    uint16_t mid  = (uint16_t)(lo + out->vpp / 2u);
    uint16_t hyst = (uint16_t)(out->vpp / 10u);
    uint16_t high = (uint16_t)(mid + hyst);
    uint16_t low  = (uint16_t)(mid - hyst);

    // Find rising edges
    uint8_t  armed = 0;
    uint16_t edges = 0;
    uint32_t first = 0, last = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (!armed) {
            if (f[i] < low) armed = 1;
        } else if (f[i] >= high) {
            armed = 0;
            if (edges == 0) first = i;
            last = i;
            edges++;
        }
    }
    out->edges = edges;

    // Need at least 2 edges (1 full period) to measure a frequency
    if (edges >= 2u && last > first) {
        uint32_t periods = edges - 1u;
        uint32_t span    = last - first;            // samples covering 'periods' periods
        // freq = periods * sample_rate / span, rounded to the nearest Hz
        out->freq_hz = (uint32_t)(((uint64_t)periods * sample_rate + span / 2u) / span);
    }
}