// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/15/2026
// fpga.h
// MCU -> FPGA frame link, following "Oscilloscope MCU <-> FPGA SPI Interface":
//   - one message = exactly 365 16-bit words, CS held low for the whole message
//   - words 0-4: header
//   - words 5-364: 640 waveform samples, 9 bits each, packed back to back
//     (640 x 9 = 5760 bits = 360 words exactly)
//   - MISO is the FPGA's ready flag: 1 = frame waiting, don't send; 0 = send
//
// Sample packing: treat words 5-364 as one 5760-bit stream, MSB of word 5
// first. Sample x occupies stream bits 9x .. 9x+8, MSB first. So:
//   bitpos = 9 * x
//   word   = 5 + bitpos / 16,  off = bitpos % 16   (0 = MSB of that word)
//   off <= 7: sample = (w[word] >> (7 - off)) & 0x1FF
//   off >= 8: sample = ((w[word] << (off - 7)) | (w[word + 1] >> (23 - off))) & 0x1FF
// The pattern repeats every 16 samples (= 9 words).

#ifndef FPGA_H
#define FPGA_H

#include <stdint.h>
#include "measure.h"

#define FPGA_FRAME_WORDS    366u
#define FPGA_HEADER_WORDS   6u
#define FPGA_SAMPLE_WORDS   (FPGA_FRAME_WORDS - FPGA_HEADER_WORDS)   // 360
#define FPGA_SAMPLE_BITS    9u                                       // bits per packed sample

// Chip select: a plain GPIO output, active low.
// Also fit an external ~10 kOhm pull-up from this pin to 3.3 V, so CS stays
// high while the MCU boots, before this pin is configured.
#define FPGA_CS_GPIO      GPIOA
#define FPGA_CS_GPIO_EN   RCC_AHB2ENR_GPIOAEN
#define FPGA_CS_PIN       11        // PA11 = Nucleo D10

// Set up CS and SPI1, then wait 100 ms so the FPGA is out of reset.
void fpga_link_init(void);

// 1 = the FPGA still has a frame waiting to be displayed (don't send), 0 = free.
uint8_t fpga_ready(void);

// Fill the 365-word message from a captured frame and its measurements.
void fpga_build_packet(uint16_t *packet, const uint16_t *frame, const frame_stats *st);

// Send one 365-word message (call only when fpga_ready() == 0).
void fpga_send_frame(const uint16_t *packet);

#endif // FPGA_H   