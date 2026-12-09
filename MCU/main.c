// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/15/2026
// main.c
//////// Each captured frame is summarized on the
//////// debugger terminal. Later, replace with a function
//////// that sends the frame over SPI to the FPGA.


#include <stdio.h>
#include "clock.h"
#include "trigger.h"
#include "button.h"
#include "measure.h"
#include "horizontal_zoom.h"
#include "fpga_spi.h"

// 1 = also print a summary of every frame to the debugger terminal.
// Printing pauses the CPU, so it's done while the ADC is stopped, and it
// slows the frame rate a lot. Leave at 0 for normal use.
#define DEBUG_PRINT  1

// Messages sent to the FPGA per second. Every 1/30 s the newest completed
// frame is sent; at slow sample rates (where one capture takes longer than
// 1/30 s) the previous frame is repeated until a new one is ready.
#define FRAME_RATE_HZ       30u

// Longest to wait for the FPGA's ready flag to drop before skipping a slot.
// The FPGA swaps buffers once per VGA frame (~17.5 ms), so 20 ms is plenty.
#define READY_TIMEOUT_MS    20u

// ADC readings this close to 0 or 4095 mean the front end output is near a
// rail: the input is too big for this range.
#define CLIP_MARGIN_COUNTS  60u    // ~50 mV

static uint16_t packet[FPGA_FRAME_WORDS];   // the 365-word message for the FPGA

// Print the current sample-rate mode, e.g.
//   Rate mode 2 of 4: 100000 Sa/s, frame shows 6400 us of signal (word 4 = 0x0002)
static void print_rate_mode(void) {
    uint32_t fs = trigger_get_sample_rate();
    printf("Rate mode %u of %u: %lu Sa/s, frame shows %lu us of signal (word 4 = 0x%04X)\n",
           (unsigned)(trigger_get_rate_index() + 1u), (unsigned)NUM_RATES,
           (unsigned long)fs,
           (unsigned long)((FRAME_SAMPLES * 1000000ull) / fs),
           (unsigned)(1u << trigger_get_rate_index()));
}

static void print_range_mode(void) {
    printf("Range mode %u of %u: %s\n",
           (unsigned)(range_get_index() + 1u), (unsigned)NUM_RANGES, range_get_name());
}

#if DEBUG_PRINT
static void print_frame_summary(uint32_t frameNum, const frame_stats *st) {
    printf("Frame %lu: %s [%lu Sa/s, %s]  level %ld mV  min %ld mV  max %ld mV  Vpp %ld mV  freq %lu Hz%s\n",
           (unsigned long)frameNum,
           trigger_frame_was_triggered() ? "TRIG" : "AUTO",
           (unsigned long)trigger_get_sample_rate(),
           range_get_name(),
           (long)counts_to_mv(trigger_get_level()),
           (long)counts_to_mv(st->min),
           (long)counts_to_mv(st->max),
           (long)counts_to_mv(st->vpp),
           (unsigned long)st->freq_hz,
           (st->min <= CLIP_MARGIN_COUNTS || st->max >= ADC_MAX - CLIP_MARGIN_COUNTS)
               ? "  CLIPPING: use a larger range" : "");
}
#endif

int main(void) {
    clock_init();
    range_init();        // set the leg switches before sampling starts
    fpga_link_init();    // CS high, SPI1 on, wait 100 ms for the FPGA
    trigger_init();
    button_init();

    print_rate_mode();
    print_range_mode();

    uint32_t frameNum   = 0;     // frames captured
    uint8_t  havePacket = 0;     // 1 once the first frame has been packed

    // 30 Hz schedule: message n is due at startMs + n * 1000 / 30 ms.
    // 1000/30 isn't a whole number of ms, so the gaps go 33, 33, 34 ms,
    // which averages exactly 30 per second.
    uint32_t startMs   = clock_millis();
    uint32_t sendCount = 0;

    while (1) {
        // printf pauses the CPU and can disturb a capture that's running, so
        // after printing, the capture is restarted once more to start clean.
        if (button_was_pressed(BTN_RATE)) {
            trigger_next_rate();             // switch rate
            print_rate_mode();
            trigger_restart();               // fresh frame at the new rate
        }

        if (button_was_pressed(BTN_RANGE)) {
            range_next();                    // switch the resistor legs
            print_range_mode();
            trigger_restart();               // fresh frame with the new range
        }

        // A new capture finished: measure it, pack it, and start the next one.
        // The packet is a copy, so the frame buffer can be refilled right away.
        if (trigger_frame_ready()) {
            frameNum++;

            frame_stats st;
            measure_frame(trigger_get_frame(), FRAME_SAMPLES, trigger_get_sample_rate(), &st);
            fpga_build_packet(packet, trigger_get_frame(), &st);
            havePacket = 1;

#if DEBUG_PRINT
            print_frame_summary(frameNum, &st);   // ADC is stopped here, so printing is safe
#endif

            trigger_rearm();
        }

        // Time for the next message? Send the newest packet.
        uint32_t now = clock_millis();
        uint32_t due = startMs + (uint32_t)(((uint64_t)sendCount * 1000u) / FRAME_RATE_HZ);
        if ((int32_t)(now - due) >= 0) {
            sendCount++;

            if (havePacket) {
                // Wait for the FPGA to swap buffers (ready = 0), but not forever
                uint32_t t0 = clock_millis();
                while (fpga_ready() && (clock_millis() - t0) < READY_TIMEOUT_MS) { }
                if (!fpga_ready()) {
                    fpga_send_frame(packet);
                }
            }

            // If we fell more than one slot behind (e.g. after printf), restart
            // the schedule from now instead of sending a burst to catch up.
            if ((int32_t)(clock_millis() - due) > (int32_t)(1000u / FRAME_RATE_HZ)) {
                startMs   = clock_millis();
                sendCount = 1;
            }
        }
    }
}


////#include <stdio.h>
////#include "clock.h"
////#include "trigger.h"
////#include "button.h"
////#include "measure.h"
////#include "horizontal_zoom.h"
////#include "fpga_spi.h"

////// 1 = also print a summary of every frame to the debugger terminal.
////// Printing pauses the CPU, so it's done while the ADC is stopped, and it
////// slows the frame rate a lot. Leave at 0 for normal use.
////#define DEBUG_PRINT  1

////// Messages sent to the FPGA per second. Every 1/30 s the newest completed
////// frame is sent; at slow sample rates (where one capture takes longer than
////// 1/30 s) the previous frame is repeated until a new one is ready.
////#define FRAME_RATE_HZ       30u

////// Longest to wait for the FPGA's ready flag to drop before skipping a slot.
////// The FPGA swaps buffers once per VGA frame (~17.5 ms), so 20 ms is plenty.
////#define READY_TIMEOUT_MS    20u

////// ADC readings this close to 0 or 4095 mean the front end output is near a
////// rail: the input is too big for this range.
////#define CLIP_MARGIN_COUNTS  60u    // ~50 mV

////static uint16_t packet[FPGA_FRAME_WORDS];   // the 365-word message for the FPGA

////// ---------------- Packet debug printout ----------------
////// 1 = print the message sent to the FPGA (binary + hex + meaning).
////// Printing pauses the CPU, so the 30 frames/s timing breaks while this is on.
////#define DEBUG_PACKET         1
////#define PACKET_PRINT_EVERY   30u   // print 1 of every N captured frames (30 ~ once a second)
////#define PACKET_PRINT_ALL     0     // 1 = also print all 360 sample words (long!)
////#define PACKET_SHOW_SAMPLES  8u    // how many unpacked samples to show

////#if DEBUG_PACKET
////// Segger's printf doesn't support widths like %04X, so these build the text by hand.
////static void word_to_bin(uint16_t w, char *out) {            // "0000 0000 1010 0100"
////    int k = 0;
////    for (int b = 15; b >= 0; b--) {
////        out[k++] = (w & (1u << b)) ? '1' : '0';
////        if (b % 4 == 0 && b != 0) out[k++] = ' ';
////    }
////    out[k] = '\0';
////}

////static void word_to_hex(uint16_t w, char *out) {            // "00A4"
////    const char *digits = "0123456789ABCDEF";
////    for (int i = 0; i < 4; i++) out[i] = digits[(w >> (12 - 4 * i)) & 0xFu];
////    out[4] = '\0';
////}

////// Hundredths of a volt (signed) -> "1.64" / "-0.25"
////static void cv_to_text(uint16_t w, char *out) {
////    int32_t cv = (int16_t)w;
////    const char *sign = (cv < 0) ? "-" : "";
////    if (cv < 0) cv = -cv;
////    sprintf(out, "%s%ld.%ld%ld", sign, (long)(cv / 100), (long)((cv / 10) % 10), (long)(cv % 10));
////}

////// Same unpacking the FPGA does: sample x starts at stream bit 9x, from word 5
////static uint16_t unpack_sample(const uint16_t *w, uint32_t x) {
////    uint32_t bitpos = 9u * x;
////    uint32_t word   = FPGA_HEADER_WORDS + bitpos / 16u;
////    uint32_t off    = bitpos % 16u;
////    if (off <= 7u) return (uint16_t)((w[word] >> (7u - off)) & 0x1FFu);
////    return (uint16_t)(((w[word] << (off - 7u)) | (w[word + 1u] >> (23u - off))) & 0x1FFu);
////}

////static void print_word(uint32_t i, const char *name, uint16_t w, const char *meaning) {
////    char bin[20], hex[5];
////    word_to_bin(w, bin);
////    word_to_hex(w, hex);
////    printf("w%lu %s %s  0x%s  %s\n", (unsigned long)i, name, bin, hex, meaning);
////}

////static void print_packet(uint32_t frameNum, const uint16_t *p) {
////    char text[12];
////    printf("---- Message for frame %lu (365 words) ----\n", (unsigned long)frameNum);

////    cv_to_text(p[0], text);  { char m[48]; sprintf(m, "trigger = %s V", text); print_word(0, "trig  ", p[0], m); }
////    cv_to_text(p[1], text);  { char m[48]; sprintf(m, "max     = %s V", text); print_word(1, "max   ", p[1], m); }
////    cv_to_text(p[2], text);  { char m[48]; sprintf(m, "min     = %s V", text); print_word(2, "min   ", p[2], m); }
////    { char m[48]; sprintf(m, "freq    = %u Hz", p[3]); print_word(3, "freq  ", p[3], m); }
////    { char m[48]; sprintf(m, "hscale  = %lu Sa/s", (unsigned long)trigger_get_sample_rate()); print_word(4, "hscale", p[4], m); }

////    uint32_t lastWord = PACKET_PRINT_ALL ? (FPGA_FRAME_WORDS - 1u) : 7u;   // words 5-7 by default
////    for (uint32_t i = FPGA_HEADER_WORDS; i <= lastWord; i++) print_word(i, "data  ", p[i], "");

////    printf("samples 0-%lu as screen rows:", (unsigned long)(PACKET_SHOW_SAMPLES - 1u));
////    for (uint32_t x = 0; x < PACKET_SHOW_SAMPLES; x++) printf(" %u", unpack_sample(p, x));
////    printf("\n");
////}
////#endif

////// Print the current sample-rate mode, e.g.
//////   Rate mode 2 of 4: 100000 Sa/s, frame shows 6400 us of signal (word 4 = 0x0002)
////static void print_rate_mode(void) {
////    uint32_t fs = trigger_get_sample_rate();
////    printf("Rate mode %u of %u: %lu Sa/s, frame shows %lu us of signal (word 4 = 0x%04X)\n",
////           (unsigned)(trigger_get_rate_index() + 1u), (unsigned)NUM_RATES,
////           (unsigned long)fs,
////           (unsigned long)((FRAME_SAMPLES * 1000000ull) / fs),
////           (unsigned)(1u << trigger_get_rate_index()));
////}

////static void print_range_mode(void) {
////    printf("Range mode %u of %u: %s\n",
////           (unsigned)(range_get_index() + 1u), (unsigned)NUM_RANGES, range_get_name());
////}

////#if DEBUG_PRINT
////static void print_frame_summary(uint32_t frameNum, const frame_stats *st) {
////    printf("Frame %lu: %s [%lu Sa/s, %s]  level %ld mV  min %ld mV  max %ld mV  Vpp %ld mV  freq %lu Hz%s\n",
////           (unsigned long)frameNum,
////           trigger_frame_was_triggered() ? "TRIG" : "AUTO",
////           (unsigned long)trigger_get_sample_rate(),
////           range_get_name(),
////           (long)range_counts_to_input_mv(trigger_get_level()),
////           (long)range_counts_to_input_mv(st->min),
////           (long)range_counts_to_input_mv(st->max),
////           (long)range_diff_to_input_mv(st->vpp),
////           (unsigned long)st->freq_hz,
////           (st->min <= CLIP_MARGIN_COUNTS || st->max >= ADC_MAX - CLIP_MARGIN_COUNTS)
////               ? "  CLIPPING: use a larger range" : "");
////}
////#endif

////int main(void) {
////    clock_init();
////    range_init();        // set the leg switches before sampling starts
////    fpga_link_init();    // CS high, SPI1 on, wait 100 ms for the FPGA
////    trigger_init();
////    button_init();

////    print_rate_mode();
////    print_range_mode();

////    uint32_t frameNum   = 0;     // frames captured
////    uint8_t  havePacket = 0;     // 1 once the first frame has been packed

////    // 30 Hz schedule: message n is due at startMs + n * 1000 / 30 ms.
////    // 1000/30 isn't a whole number of ms, so the gaps go 33, 33, 34 ms,
////    // which averages exactly 30 per second.
////    uint32_t startMs   = clock_millis();
////    uint32_t sendCount = 0;

////    while (1) {
////        // printf pauses the CPU and can disturb a capture that's running, so
////        // after printing, the capture is restarted once more to start clean.
////        if (button_was_pressed(BTN_RATE)) {
////            trigger_next_rate();             // switch rate
////            print_rate_mode();
////            trigger_restart();               // fresh frame at the new rate
////        }

////        if (button_was_pressed(BTN_RANGE)) {
////            range_next();                    // switch the resistor legs
////            print_range_mode();
////            trigger_restart();               // fresh frame with the new range
////        }

////        // A new capture finished: measure it, pack it, and start the next one.
////        // The packet is a copy, so the frame buffer can be refilled right away.
////        if (trigger_frame_ready()) {
////            frameNum++;

////            frame_stats st;
////            measure_frame(trigger_get_frame(), FRAME_SAMPLES, trigger_get_sample_rate(), &st);
////            fpga_build_packet(packet, trigger_get_frame(), &st);
////            havePacket = 1;

////#if DEBUG_PRINT
////            print_frame_summary(frameNum, &st);   // ADC is stopped here, so printing is safe
////#endif
////#if DEBUG_PACKET
////            if (frameNum % PACKET_PRINT_EVERY == 1u) print_packet(frameNum, packet);
////#endif

////            trigger_rearm();
////        }

////        // Time for the next message? Send the newest packet.
////        uint32_t now = clock_millis();
////        uint32_t due = startMs + (uint32_t)(((uint64_t)sendCount * 1000u) / FRAME_RATE_HZ);
////        if ((int32_t)(now - due) >= 0) {
////            sendCount++;

////            if (havePacket) {
////                // Wait for the FPGA to swap buffers (ready = 0), but not forever
////                uint32_t t0 = clock_millis();
////                while (fpga_ready() && (clock_millis() - t0) < READY_TIMEOUT_MS) { }
////                if (!fpga_ready()) {
////                    fpga_send_frame(packet);
////                }
////            }

////            // If we fell more than one slot behind (e.g. after printf), restart
////            // the schedule from now instead of sending a burst to catch up.
////            if ((int32_t)(clock_millis() - due) > (int32_t)(1000u / FRAME_RATE_HZ)) {
////                startMs   = clock_millis();
////                sendCount = 1;
////            }
////        }
////    }
////}