// spi.c
// SPI1 controller, 16-bit words, MSB first.

#include "stm32l432xx.h"
#include "spi.h"

// Put one pin into alternate-function mode with the given AF number
static void set_af(GPIO_TypeDef *gpio, uint32_t pin, uint32_t af) {
    gpio->MODER   = (gpio->MODER & ~(3u << (2u * pin))) | (2u << (2u * pin));   // 10 = alternate function
    gpio->OSPEEDR = (gpio->OSPEEDR & ~(3u << (2u * pin))) | (2u << (2u * pin)); // high speed
    if (pin < 8u) {
        gpio->AFR[0] = (gpio->AFR[0] & ~(0xFu << (4u * pin))) | (af << (4u * pin));
    } else {
        gpio->AFR[1] = (gpio->AFR[1] & ~(0xFu << (4u * (pin - 8u)))) | (af << (4u * (pin - 8u)));
    }
}

  // Initialize SPI1

void initSPI(int br, int cpol, int cpha) {
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN;

    // Set pins
    set_af(SPI1_SCK_GPIO,  SPI1_SCK_PIN,  SPI1_AF);
    set_af(SPI1_MISO_GPIO, SPI1_MISO_PIN, SPI1_AF);
    set_af(SPI1_MOSI_GPIO, SPI1_MOSI_PIN, SPI1_AF);

    SPI1->CR1 &= ~SPI_CR1_SPE;

    SPI1->CR1  = 0;
    SPI1->CR1 |= ((uint32_t)br   << SPI_CR1_BR_Pos);
    SPI1->CR1 |= ((uint32_t)cpol << SPI_CR1_CPOL_Pos);
    SPI1->CR1 |= ((uint32_t)cpha << SPI_CR1_CPHA_Pos);
    SPI1->CR1 |= SPI_CR1_MSTR;
    SPI1->CR1 |= SPI_CR1_SSM;
    SPI1->CR1 |= SPI_CR1_SSI;
    // LSBFIRST stays 0 -> MSB first
    SPI1->CR2 = 0;
    SPI1->CR2 |= (0xFU << SPI_CR2_DS_Pos);   // 16-bit data size
    // FRXTH stays 0 -> RXNE is set once 16 bits have been received

    // Enable SPI last
    SPI1->CR1 |= SPI_CR1_SPE;
}

uint16_t spiSendReceive16(uint16_t send) {
    // Wait until the transmit buffer is empty
    while (!(SPI1->SR & SPI_SR_TXE));
    SPI1->DR = send;
    // Wait until a received word is ready
    while (!(SPI1->SR & SPI_SR_RXNE));
    return (uint16_t)SPI1->DR;
}

void spiWaitNotBusy(void) {
    while (SPI1->SR & SPI_SR_FTLVL);          // transmit FIFO empty
    while (SPI1->SR & SPI_SR_BSY);            // last bit shifted out
}