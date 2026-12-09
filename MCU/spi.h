// Esteban Gonzalez and Isabella Vera
// estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// 11/15/2026
// spi.h
// SPI1 as controller for the MCU -> FPGA link.
// Mode 0, MSB first, 16-bit words (see the "Oscilloscope MCU <-> FPGA SPI Interface" doc).

#ifndef SPI_H
#define SPI_H

#include <stdint.h>

#define SPI1_AF   5u     // alternate function number for SPI1 on these pins

// SPI pins (port, pin). SCK is on PB3, not PA5: PA5 is the trigger-level pot.
#define SPI1_SCK_GPIO    GPIOB
#define SPI1_SCK_PIN     3        // PB3 = Nucleo D13 (also drives the green LED)
#define SPI1_MISO_GPIO   GPIOB
#define SPI1_MISO_PIN    4        // PA6 = Nucleo A5 (tied to D5/PB6 on the board: leave PB6 unused)
#define SPI1_MOSI_GPIO   GPIOB
#define SPI1_MOSI_PIN    5        // PB5 = Nucleo D11

// Baud rate field: SCK = 80 MHz / 2^(br + 1)
//   br = 5 -> 1.25 MHz (used here), br = 6 -> 625 kHz
#define SPI_BR_1MHZ      5

// Initialize SPI1 as controller, MSB first, 16-bit data.
void initSPI(int br, int cpol, int cpha);

// Send one 16-bit word and return the word received at the same time.
uint16_t spiSendReceive16(uint16_t send);

// Wait until the last word has fully left the shift register.
void spiWaitNotBusy(void);

#endif // SPI_H