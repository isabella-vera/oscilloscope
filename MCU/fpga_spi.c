// fpga.c
// Packs captured frames into the 365-word message and sends them over SPI1.

#include "stm32l432xx.h"
#include "clock.h"
#include "spi.h"
#include "trigger.h"
#include "horizontal_zoom.h"
#include "fpga_spi.h"

#if FRAME_SAMPLES * FPGA_SAMPLE_BITS != FPGA_SAMPLE_WORDS * 16u
#error "FRAME_SAMPLES x 9 bits must exactly fill the 360 sample words (640 samples)"
#endif

// ---------------- Microsecond delay (DWT cycle counter) ----------------
static void delay_init(void) {
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   // enable the trace/debug block
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;             // start counting CPU cycles
}

static void delay_us(uint32_t us) {
    uint32_t start  = DWT->CYCCNT;
    uint32_t cycles = us * (SYSCLK_HZ / 1000000u);    // 80 cycles per us
    while ((DWT->CYCCNT - start) < cycles);
}

// ---------------- Chip select ----------------
static void cs_high(void) { FPGA_CS_GPIO->BSRR = 1u << FPGA_CS_PIN; }
static void cs_low(void)  { FPGA_CS_GPIO->BSRR = 1u << (FPGA_CS_PIN + 16u); }

void fpga_link_init(void) {
    delay_init();

    // CS: drive high (inactive) BEFORE making it an output, so it never glitches low
    RCC->AHB2ENR |= FPGA_CS_GPIO_EN;
    cs_high();
    FPGA_CS_GPIO->PUPDR  = (FPGA_CS_GPIO->PUPDR & ~(3u << (2u * FPGA_CS_PIN))) | (1u << (2u * FPGA_CS_PIN)); // pull-up
    FPGA_CS_GPIO->OTYPER &= ~(1u << FPGA_CS_PIN);                                                           // push-pull
    FPGA_CS_GPIO->MODER  = (FPGA_CS_GPIO->MODER & ~(3u << (2u * FPGA_CS_PIN))) | (1u << (2u * FPGA_CS_PIN)); // output

    // Mode 0 (CPOL = 0: SCK idles low, CPHA = 0), 1.25 MHz
    initSPI(SPI_BR_1MHZ, 0, 0);

    delay_us(100000);              // let the FPGA finish configuring / leave reset
}

// MISO is a level, not data. The input register still shows the pin's level
// while it's in SPI (alternate function) mode, so just read it.
uint8_t fpga_ready(void) {
    return (SPI1_MISO_GPIO->IDR & (1u << SPI1_MISO_PIN)) ? 1u : 0u;
}

// ---------------- Packet ----------------
// mV -> hundredths of a volt, rounded, clamped to the display's +-5.00 V
static uint16_t to_centivolts(int32_t mv) {
    int32_t cv = (mv >= 0) ? (mv + 5) / 10 : (mv - 5) / 10;
    if (cv >  500) cv =  500;
    if (cv < -500) cv = -500;
    return (uint16_t)(int16_t)cv;              // two's complement
}

// 12-bit ADC count (0-4095) -> 9-bit sample (0-511): drop the 3 lowest bits.
// If the FPGA wants screen rows instead (e.g. 0-479), change this one line,
// e.g. return (uint16_t)((count * 480u) / 4096u);
static uint16_t sample_to_9bit(uint16_t count) {
    return (uint16_t)(479u - (count * 480u) / 4096u);   // 0 V at the bottom row, 3.3 V at the top
}

void fpga_build_packet(uint16_t *packet, const uint16_t *frame, const frame_stats *st) {
    // Header (words 0-4)
    //packet[0] = to_centivolts(range_counts_to_input_mv(trigger_get_level()));  // trigger level
    //packet[1] = to_centivolts(range_counts_to_input_mv(st->max));              // max voltage
    //packet[2] = to_centivolts(range_counts_to_input_mv(st->min));              // min voltage
    //packet[3] = (uint16_t)(st->freq_hz > 10000u ? 10000u : st->freq_hz);       // frequency, Hz
    packet[0] = to_centivolts((int32_t)counts_to_mv(trigger_get_level()));  // trigger level
    packet[1] = to_centivolts((int32_t)counts_to_mv(st->max));              // max voltage
    packet[2] = to_centivolts((int32_t)counts_to_mv(st->min));              // min voltage
    packet[3] = (uint16_t)(st->freq_hz > 10000u ? 10000u : st->freq_hz);       // frequency, Hz
    packet[4] = (uint16_t)(1u << trigger_get_rate_index());                    // horizontal scale, one-hot:
                                                                               // bit 0 = 1 MSa/s ... bit 3 = 1 kSa/s
    // Samples (words 5-364): 640 samples x 9 bits, packed back to back, MSB first.
    // Bits are added to 'acc' 9 at a time; whenever it holds 16 or more,
    // the top 16 go out as the next word.
    uint32_t acc   = 0;       // bit accumulator (never holds more than 24 bits)
    uint32_t nbits = 0;       // how many bits are in acc
    uint32_t w     = FPGA_HEADER_WORDS;
    for (uint32_t i = 0; i < FRAME_SAMPLES; i++) {
        acc    = (acc << FPGA_SAMPLE_BITS) | sample_to_9bit(frame[i]);
        nbits += FPGA_SAMPLE_BITS;
        if (nbits >= 16u) {
            nbits -= 16u;
            packet[w++] = (uint16_t)(acc >> nbits);   // top 16 bits
            acc &= (1u << nbits) - 1u;                // keep the leftover bits
        }
    }
    // 640 x 9 = 5760 bits = 360 words, so nbits ends at 0 and w at 365
}

void fpga_send_frame(const uint16_t *packet) {
    cs_low();
    delay_us(1);                                 // CS low -> first SCK edge
    for (uint32_t i = 0; i < FPGA_FRAME_WORDS; i++) {
        (void)spiSendReceive16(packet[i]);       // reading RX avoids overrun; MISO is just 'ready'
    }
    spiWaitNotBusy();                            // last bit fully shifted out
    delay_us(1);                                 // last SCK edge -> CS high
    cs_high();
    delay_us(1);                                 // give the FPGA time to raise ready
}


