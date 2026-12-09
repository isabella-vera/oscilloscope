// //Esteban Gonzalez and Isabella Vera
// //estgonzalez@g.hmc.edu  ivera@g.hmc.edu
// //11/15/2026
// //trigger.c
// //This file takes care of the trigger. It samples 
// //at a rate decided by user. Four different sampling rates (1 Ms, 100 ks, 10 ks, 1 ks). Uses DMA in circular buffer
// //mode meaning we use a set amount of RAM. The trigger
// //is rising edge and aligns the samples to send over to FPGA. 


//#include "stm32l432xx.h"
//#include "clock.h"
//#include "trigger.h"

//// Math to convert from milivolts to counts for ADC and hysteresis
//#define MV_TO_COUNTS(mv)   (((mv) * ADC_MAX) / VREF_MV)
//#define HYST_COUNTS        MV_TO_COUNTS(HYSTERESIS_MV)

//// ADC settings for the two modes the ADC switches between
//#define ADC_SETTING  ((1u  << ADC_CFGR_EXTEN_Pos) | (13u << ADC_CFGR_EXTSEL_Pos) | (ADC_CFGR_DMAEN) | (ADC_CFGR_DMACFG))

//#define INPUT_SIGNAL        ((uint32_t)TRIG_ADC_CH  << ADC_SQR1_SQ1_Pos)
//#define TRIGGER_LEVEL         ((uint32_t)LEVEL_ADC_CH << ADC_SQR1_SQ1_Pos) // same positions, just swapping which one gets done

//// Sample rates the button steps through.
//// TIM6 counts at 80 MHz / (PSC + 1) and overflows every (ARR + 1) counts,
//// so rate = 80 MHz / ((PSC + 1) * (ARR + 1)). ARR is 16 bits (max 65535),
//// so the slowest rate also needs the prescaler.
//// smp = ADC sample time for the signal channel; it must fit in one sample
//// period (conversion = sample time + 12.5 cycles at 80 MHz):
////   4 = 47.5 cycles (0.75 us total), 5 = 92.5 (1.3 us), 7 = 640.5 (8.2 us)
//typedef struct {
//    uint32_t rate;   // samples per second
//    uint16_t psc;    // TIM6 prescaler
//    uint16_t arr;    // TIM6 auto-reload
//    uint8_t  smp;    // ADC sample time for the signal channel
//} rate_setting;

//static const rate_setting rates[NUM_RATES] = {
//    { 1000000u, 0u,   79u, 4u },   // 1 MSa/s:   80 MHz / 80        -> signals ~3-20 kHz
//    {  100000u, 0u,  799u, 5u },   // 100 kSa/s: 80 MHz / 800       -> ~300 Hz-2 kHz
//    {   10000u, 0u, 7999u, 7u },   // 10 kSa/s:  80 MHz / 8000      -> ~30-200 Hz
//    {    1000u, 9u, 7999u, 7u },   // 1 kSa/s:   80 MHz / 10 / 8000 -> ~3-20 Hz
//};

//// Ring buffer the DMA fills. The DMA interrupts at the half-way point and at
//// the end, so the CPU processes half while the other half fills up, so a ping pong buffer. Helpful if we want to speed 
//// up our sampling rate down the line. 
//#define RING_LEN           2048u
//#define HALF_LEN           (RING_LEN / 2u)

//// helpful debug 
//////#if FRAME_SAMPLES + HALF_LEN >= RING_LEN
//////#error "FRAME_SAMPLES is too large for RING_LEN"
//////#endif
//////#if PRETRIGGER_SAMPLES >= FRAME_SAMPLES
//////#error "PRETRIGGER_SAMPLES must be smaller than FRAME_SAMPLES"
//////#endif

////  Arrays 
//static volatile uint16_t ring[RING_LEN];     // written by DMA length
//static uint16_t          frame[FRAME_SAMPLES]; //our frame samples

//// Capture state / fsm 
//// Doing absolute counts AKA a monotonically increasing counter
//typedef enum { WAITING, CAPTURING, DONE } capture_state;

//static volatile capture_state state = DONE;
//static volatile uint8_t  frameReady     = 0;
//static volatile uint8_t  frameTriggered = 0;

//static uint32_t written;     // samples processed so far in this capture 
//static uint32_t trigAbs;     // absolute sample number of the trigger 
//static uint16_t prev;        // previous sample to compare to current one 
//static uint8_t  armed;       // 1 = signal has been below rearmLevel, so it can trigger again
//static uint16_t triggerLevel; // trigger voltage counts, read from pin each frame
//static uint16_t rearmLevel;   // this ensures there are no false triggers due to noise. Is found by triggerLevel - hysteresis
//static uint8_t  rateIndex = DEFAULT_RATE_INDEX; // which entry of rates[] is in use
//static uint32_t autoSamples;  // auto timeout in samples for the current rate

//// Need to let ADC warm up? stop all functions of cpu for one clock cycle 
//static void delay_loops(volatile uint32_t n) {
//    while (n--) { __NOP(); }
//}
////convert from counts back to millivolts
//uint32_t counts_to_mv(uint16_t counts) {
//    return ((uint32_t)counts * VREF_MV) / ADC_MAX; // need to typecast since if we multiply the counts by VREF_MV, we could get a value greater than a 16 bit integer can hold. This would cause our math to be messed up.
//}

////  Initialization  
//static void gpio_init(void) {
//    RCC->AHB2ENR |= TRIG_GPIO_EN | LEVEL_GPIO_EN;

//    TRIG_GPIO->MODER  |=  (3u << (2u * TRIG_PIN));    // analog mode
//    TRIG_GPIO->PUPDR  &= ~(3u << (2u * TRIG_PIN));    // no pull-up/down
//    LEVEL_GPIO->MODER |=  (3u << (2u * LEVEL_PIN));   // analog mode
//    LEVEL_GPIO->PUPDR &= ~(3u << (2u * LEVEL_PIN));   // no pull-up/down
//}


//static void adc_init(void) {
//    RCC->AHB2ENR |= RCC_AHB2ENR_ADCEN;

//    // ADC clock = HCLK / 1 = 80 MHz (synchronous mode, CKMODE = 01)
//    ADC1_COMMON->CCR &= ~ADC_CCR_CKMODE;
//    ADC1_COMMON->CCR |=  (1u << ADC_CCR_CKMODE_Pos);

//    // turn on the regulator, wait > 20 us
//    ADC1->CR &= ~ADC_CR_DEEPPWD;
//    ADC1->CR |=  ADC_CR_ADVREGEN;
//    delay_loops(4000);

//    // Calibrate (single-ended)
//    ADC1->CR &= ~(ADC_CR_ADEN | ADC_CR_ADCALDIF);
//    ADC1->CR |=  ADC_CR_ADCAL;
//    while (ADC1->CR & ADC_CR_ADCAL);
//    delay_loops(100);

//    // Conversions started by TIM6_TRGO, results sent to DMA in circular mode
//    uint32_t cfgr = ADC1->CFGR;
//             cfgr &= ~(ADC_CFGR_RES | ADC_CFGR_ALIGN | ADC_CFGR_CONT | ADC_CFGR_EXTEN | ADC_CFGR_EXTSEL);
//             cfgr |= ADC_SETTING | ADC_CFGR_OVRMOD;             
//             ADC1->CFGR = cfgr;

//    // One conversion per trigger, on the signal channel
//    ADC1->SQR1 = INPUT_SIGNAL;              // L = 0 -> one conversion

//    ADC1->SMPR2 &= ~(ADC_SMPR2_SMP15 | ADC_SMPR2_SMP10);
//    ADC1->SMPR2 |= (rates[rateIndex].smp << ADC_SMPR2_SMP15_Pos)| (LEVEL_ADC_SMP << ADC_SMPR2_SMP10_Pos);

//    // Enable the ADC
//    ADC1->ISR = ADC_ISR_ADRDY;
//    ADC1->CR |= ADC_CR_ADEN;
//    while (!(ADC1->ISR & ADC_ISR_ADRDY));
//}

//static void dma_init(void) {
//    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;

//    // DMA1 Channel 1, request 0 = ADC1
//    DMA1_CSELR->CSELR &= ~DMA_CSELR_C1S;

//    DMA1_Channel1->CCR  = 0;                         // channel off while configuring
//    DMA1_Channel1->CPAR = (uint32_t)&ADC1->DR;       // from ADC data register
//    DMA1_Channel1->CMAR = (uint32_t)ring;            // to ring buffer
//    DMA1_Channel1->CCR  = DMA_CCR_PSIZE_0 | DMA_CCR_MSIZE_0 | DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_HTIE | DMA_CCR_TCIE | DMA_CCR_PL_1;              

//    NVIC_SetPriority(DMA1_Channel1_IRQn, 0);
//    NVIC_EnableIRQ(DMA1_Channel1_IRQn);
//}

//// Load the current rate into TIM6 and the ADC. Only called while the ADC is
//// stopped (the sample time can't be changed while ADSTART = 1).
//static void apply_rate(void) {
//    const rate_setting *r = &rates[rateIndex];

//    TIM6->PSC = r->psc;
//    TIM6->ARR = r->arr;
//    TIM6->EGR = TIM_EGR_UG;              // load PSC/ARR now and restart the count

//    ADC1->SMPR2 = (ADC1->SMPR2 & ~ADC_SMPR2_SMP15) | ((uint32_t)r->smp << ADC_SMPR2_SMP15_Pos);

//    // Auto timeout: AUTO_TIMEOUT_MS, but never less than 2 frames' worth of
//    // samples (at 1 kSa/s one frame alone takes 640 ms)
//    autoSamples = (r->rate / 1000u) * AUTO_TIMEOUT_MS;
//    if (autoSamples < 2u * FRAME_SAMPLES) autoSamples = 2u * FRAME_SAMPLES;
//}

//static void timer_init(void) {
//    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM6EN;

//    TIM6->CR2 = (2u << TIM_CR2_MMS_Pos); // TRGO on every update
//    apply_rate();                        // PSC/ARR for the starting rate
//    TIM6->CR1 |= TIM_CR1_CEN;            // start counting
//}

//// Swap between looking at measurement signal vs trigger voltage. Need to stop adc first
//static void adc_stop(void) {
//    if (ADC1->CR & ADC_CR_ADSTART) {
//        ADC1->CR |= ADC_CR_ADSTP;
//        while (ADC1->CR & ADC_CR_ADSTP);
//    }
//}

//// Read the trigger-level pin while the ADC is stopped between frames.
//// Temporarily switches the ADC to software-started single conversions with
//// no DMA, takes LEVEL_AVERAGE readings, then restores the capture settings.
//// Takes about 30 us.
//static void read_trigger_level(void) {
//    ADC1->CFGR &= ~ADC_SETTING;
//    ADC1->SQR1  = TRIGGER_LEVEL;
//    ADC1->ISR   = ADC_ISR_EOC | ADC_ISR_EOS | ADC_ISR_OVR;   // clear leftover flags

//    uint32_t sum = 0;
//    for (uint32_t i = 0; i < LEVEL_AVERAGE + 1u; i++) {
//        ADC1->CR |= ADC_CR_ADSTART;
//        while (!(ADC1->ISR & ADC_ISR_EOC));
//        uint16_t v = (uint16_t)ADC1->DR;
//        if (i > 0) sum += v;               // discard first reading (leftover charge from signal channel)
//    }
//    triggerLevel = (uint16_t)(sum / LEVEL_AVERAGE); // another typecast
//    rearmLevel   = (triggerLevel > HYST_COUNTS) ? (uint16_t)(triggerLevel - HYST_COUNTS) : 0u; //usinge a ternary operator to calculate the voltage threshold

//    ADC1->SQR1  = INPUT_SIGNAL;             // back to normal capture settings
//    ADC1->CFGR |= ADC_SETTING;
//}

//static void capture_start(void) {
//    adc_stop();
//    apply_rate();
//    read_trigger_level();

//    // Reset the DMA so the next sample lands at first index
//    DMA1_Channel1->CCR  &= ~DMA_CCR_EN;
//    DMA1_Channel1->CNDTR = RING_LEN;
//    DMA1->IFCR = DMA_IFCR_CGIF1;
//    DMA1_Channel1->CCR  |= DMA_CCR_EN;

//    written        = 0;
//    armed          = 0;
//    frameReady     = 0;
//    frameTriggered = 0;
//    state          = WAITING;

//    ADC1->ISR = ADC_ISR_OVR | ADC_ISR_EOC | ADC_ISR_EOS;
//    ADC1->CR |= ADC_CR_ADSTART;   // when TIM6 overflow starts a conversion
//}

//// Copy fram samples starting at absolute sample number start from the ring.
//// Called from the DMA interrupt right after the samples are complete. The
//// oldest sample needed is at most samples + half length behind the newest.
//static void copy_frame(uint32_t start) {
//    for (uint32_t i = 0; i < FRAME_SAMPLES; i++) {
//        frame[i] = ring[(start + i) % RING_LEN];
//    }
//}

//static void finish_frame(uint8_t triggered) {
//    adc_stop();                 // stop sampling until the frame has been sent
//    frameTriggered = triggered; //was it triggered or auto
//    state          = DONE; //flag
//    frameReady     = 1; //flag
//}

//// Run the trigger logic on one half of the ring 
//static void process_half(uint32_t ringOffset) {
//    if (state == WAITING) {
//        for (uint32_t k = 0; k < HALF_LEN; k++) {
//            uint32_t n = written + k;          // absolute sample number
//            uint16_t s = ring[ringOffset + k];

//            if (n == 0) {                      // very first sample, no previous ones so just save current one
//                prev = s;
//                continue;
//            }

//            if (!armed) {
//                if (s < rearmLevel) armed = 1;
//            } else if (s >= triggerLevel) {
//                if (n >= PRETRIGGER_SAMPLES) {
//                    trigAbs = n;               // rising edge with enough frames to show before it, doesn't matter if we're showing zero frames before trigger but for step responses could play a role.
//                    state   = CAPTURING;
//                    break;
//                }
//                armed = 0;                     // too early for a full frame so it skips this edge. Again, only really matters for step responses
//            }
//            prev = s;
//        }
//    }

//    written += HALF_LEN;

//    if (state == CAPTURING) {
//        uint32_t start = trigAbs - PRETRIGGER_SAMPLES;
//        if (written >= start + FRAME_SAMPLES) {
//            copy_frame(start);
//            finish_frame(1);
//        }
//    } else if (state == WAITING && written >= autoSamples) {
//        copy_frame(written - FRAME_SAMPLES);   // sends over samples if no edge is found
//        finish_frame(0);
//    }
//}

//void DMA1_Channel1_IRQHandler(void) {
//    uint32_t isr = DMA1->ISR;
//    //clears the flag and tells cpu to analyze samples
//    if (isr & DMA_ISR_HTIF1) {                 // first half full
//        DMA1->IFCR = DMA_IFCR_CHTIF1;
//        if (state != DONE) process_half(0);
//    }
//    //clears the flag and tells cpu to analyze second half samples 
//    if (isr & DMA_ISR_TCIF1) {                 // second half full
//        DMA1->IFCR = DMA_IFCR_CTCIF1;
//        if (state != DONE) process_half(HALF_LEN);
//    }
//}

////  Public functions 
//void trigger_init(void) {
//    gpio_init();
//    adc_init();
//    dma_init();
//    timer_init();
//    capture_start();
//}

//uint8_t trigger_frame_ready(void)          { return frameReady; }
//const uint16_t *trigger_get_frame(void)    { return frame; }
//uint8_t trigger_frame_was_triggered(void)  { return frameTriggered; }
//void trigger_rearm(void)                   { capture_start(); }
//uint32_t trigger_get_sample_rate(void)     { return rates[rateIndex].rate; }
//uint8_t  trigger_get_rate_index(void)      { return rateIndex; }

//// Throw away whatever is being captured and start a fresh frame right away.
//// Called from main (not an interrupt). The DMA interrupt is switched off while
//// the capture restarts, so it can't run halfway through the reset.
//void trigger_restart(void) {
//    NVIC_DisableIRQ(DMA1_Channel1_IRQn);

//    capture_start();                       // stops the ADC, applies the rate, restarts

//    NVIC_ClearPendingIRQ(DMA1_Channel1_IRQn);
//    NVIC_EnableIRQ(DMA1_Channel1_IRQn);
//}

//void trigger_next_rate(void) {
//    rateIndex = (uint8_t)((rateIndex + 1u) % NUM_RATES);
//    trigger_restart();
//}
//uint16_t trigger_get_level(void)           { return triggerLevel; }
//uint16_t trigger_get_rearm_level(void)     { return rearmLevel; }



#include "stm32l432xx.h"
#include "clock.h"
#include "trigger.h"

// Math to convert from milivolts to counts for ADC and hysteresis
#define MV_TO_COUNTS(mv)   (((mv) * ADC_MAX) / VREF_MV)
#define HYST_COUNTS        MV_TO_COUNTS(HYSTERESIS_MV)

// ADC settings for the two modes the ADC switches between
#define ADC_SETTING  ((1u  << ADC_CFGR_EXTEN_Pos) | (13u << ADC_CFGR_EXTSEL_Pos) | (ADC_CFGR_DMAEN) | (ADC_CFGR_DMACFG))

#define INPUT_SIGNAL        ((uint32_t)TRIG_ADC_CH  << ADC_SQR1_SQ1_Pos)
#define TRIGGER_LEVEL         ((uint32_t)LEVEL_ADC_CH << ADC_SQR1_SQ1_Pos) // same positions, just swapping which one gets done

// Sample rates the button steps through.
// TIM6 counts at 80 MHz / (PSC + 1) and overflows every (ARR + 1) counts,
// so rate = 80 MHz / ((PSC + 1) * (ARR + 1)). ARR is 16 bits (max 65535),
// so the slowest rate also needs the prescaler.
// smp = ADC sample time for the signal channel (cycles at 80 MHz):
//   4 = 47.5, 5 = 92.5, 6 = 247.5, 7 = 640.5
// ovs = hardware oversampling: each timer tick the ADC does 2^ovs conversions
//   back to back and outputs their average (still 12 bits). Random noise drops
//   by sqrt(2^ovs). 0 = off.
// All the conversions for one sample must finish before the next tick:
//   (sample time + 12.5) * 2^ovs  <  80 MHz / rate
typedef struct {
    uint32_t rate;   // samples per second
    uint16_t psc;    // TIM6 prescaler
    uint16_t arr;    // TIM6 auto-reload
    uint8_t  smp;    // ADC sample time for the signal channel
    uint8_t  ovs;    // log2 of the number of conversions averaged per sample
} rate_setting;

static const rate_setting rates[NUM_RATES] = {
    //  rate      psc   arr  smp ovs      cycles used / available
    { 1000000u, 0u,   79u, 4u, 0u },   //  60 x 1  =     60 /     80  (1 MSa/s, no averaging)
    {  100000u, 0u,  799u, 4u, 3u },   //  60 x 8  =    480 /    800  (100 kSa/s, 8x average)
    {   10000u, 0u, 7999u, 6u, 4u },   // 260 x 16 =  4,160 /  8,000  (10 kSa/s, 16x average)
    {    1000u, 9u, 7999u, 7u, 6u },   // 653 x 64 = 41,792 / 80,000  (1 kSa/s, 64x average)
};

// Samples at the very start of each capture can still carry charge from the
// trigger-level (pot) channel the ADC read just before. Ignore this many.
#define SETTLE_SAMPLES  4u

// Ring buffer the DMA fills. The DMA interrupts at the half-way point and at
// the end, so the CPU processes half while the other half fills up, so a ping pong buffer. Helpful if we want to speed 
// up our sampling rate down the line. 
#define RING_LEN           2048u
#define HALF_LEN           (RING_LEN / 2u)

// helpful debug 
////#if FRAME_SAMPLES + HALF_LEN >= RING_LEN
////#error "FRAME_SAMPLES is too large for RING_LEN"
////#endif
////#if PRETRIGGER_SAMPLES >= FRAME_SAMPLES
////#error "PRETRIGGER_SAMPLES must be smaller than FRAME_SAMPLES"
////#endif

//  Arrays 
static volatile uint16_t ring[RING_LEN];     // written by DMA length
static uint16_t          frame[FRAME_SAMPLES]; //our frame samples

// Capture state / fsm 
// Doing absolute counts AKA a monotonically increasing counter
typedef enum { WAITING, CAPTURING, DONE } capture_state;

static volatile capture_state state = DONE;
static volatile uint8_t  frameReady     = 0;
static volatile uint8_t  frameTriggered = 0;

static uint32_t written;     // samples processed so far in this capture 
static uint32_t trigAbs;     // absolute sample number of the trigger 
static uint16_t prev;        // previous sample to compare to current one 
static uint8_t  armed;       // 1 = signal has been below rearmLevel, so it can trigger again
static uint16_t triggerLevel; // trigger voltage counts, read from pin each frame
static uint16_t rearmLevel;   // this ensures there are no false triggers due to noise. Is found by triggerLevel - hysteresis
static uint8_t  rateIndex = DEFAULT_RATE_INDEX; // which entry of rates[] is in use
static uint32_t autoSamples;  // auto timeout in samples for the current rate

// Need to let ADC warm up? stop all functions of cpu for one clock cycle 
static void delay_loops(volatile uint32_t n) {
    while (n--) { __NOP(); }
}
//convert from counts back to millivolts
uint32_t counts_to_mv(uint16_t counts) {
    return ((uint32_t)counts * VREF_MV) / ADC_MAX; // need to typecast since if we multiply the counts by VREF_MV, we could get a value greater than a 16 bit integer can hold. This would cause our math to be messed up.
}

//  Initialization  
static void gpio_init(void) {
    RCC->AHB2ENR |= TRIG_GPIO_EN | LEVEL_GPIO_EN;

    TRIG_GPIO->MODER  |=  (3u << (2u * TRIG_PIN));    // analog mode
    TRIG_GPIO->PUPDR  &= ~(3u << (2u * TRIG_PIN));    // no pull-up/down
    LEVEL_GPIO->MODER |=  (3u << (2u * LEVEL_PIN));   // analog mode
    LEVEL_GPIO->PUPDR &= ~(3u << (2u * LEVEL_PIN));   // no pull-up/down
}


static void adc_init(void) {
    RCC->AHB2ENR |= RCC_AHB2ENR_ADCEN;

    // ADC clock = HCLK / 1 = 80 MHz (synchronous mode, CKMODE = 01)
    ADC1_COMMON->CCR &= ~ADC_CCR_CKMODE;
    ADC1_COMMON->CCR |=  (1u << ADC_CCR_CKMODE_Pos);

    // turn on the regulator, wait > 20 us
    ADC1->CR &= ~ADC_CR_DEEPPWD;
    ADC1->CR |=  ADC_CR_ADVREGEN;
    delay_loops(4000);

    // Calibrate (single-ended)
    ADC1->CR &= ~(ADC_CR_ADEN | ADC_CR_ADCALDIF);
    ADC1->CR |=  ADC_CR_ADCAL;
    while (ADC1->CR & ADC_CR_ADCAL);
    delay_loops(100);

    // Conversions started by TIM6_TRGO, results sent to DMA in circular mode
    uint32_t cfgr = ADC1->CFGR;
             cfgr &= ~(ADC_CFGR_RES | ADC_CFGR_ALIGN | ADC_CFGR_CONT | ADC_CFGR_EXTEN | ADC_CFGR_EXTSEL);
             cfgr |= ADC_SETTING | ADC_CFGR_OVRMOD;             
             ADC1->CFGR = cfgr;

    // One conversion per trigger, on the signal channel
    ADC1->SQR1 = INPUT_SIGNAL;              // L = 0 -> one conversion

    ADC1->SMPR2 &= ~(ADC_SMPR2_SMP15 | ADC_SMPR2_SMP10);
    ADC1->SMPR2 |= (rates[rateIndex].smp << ADC_SMPR2_SMP15_Pos)| (LEVEL_ADC_SMP << ADC_SMPR2_SMP10_Pos);

    // Enable the ADC
    ADC1->ISR = ADC_ISR_ADRDY;
    ADC1->CR |= ADC_CR_ADEN;
    while (!(ADC1->ISR & ADC_ISR_ADRDY));
}

static void dma_init(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;

    // DMA1 Channel 1, request 0 = ADC1
    DMA1_CSELR->CSELR &= ~DMA_CSELR_C1S;

    DMA1_Channel1->CCR  = 0;                         // channel off while configuring
    DMA1_Channel1->CPAR = (uint32_t)&ADC1->DR;       // from ADC data register
    DMA1_Channel1->CMAR = (uint32_t)ring;            // to ring buffer
    DMA1_Channel1->CCR  = DMA_CCR_PSIZE_0 | DMA_CCR_MSIZE_0 | DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_HTIE | DMA_CCR_TCIE | DMA_CCR_PL_1;              

    NVIC_SetPriority(DMA1_Channel1_IRQn, 0);
    NVIC_EnableIRQ(DMA1_Channel1_IRQn);
}

// Load the current rate into TIM6 and the ADC. Only called while the ADC is
// stopped (the sample time can't be changed while ADSTART = 1).
static void apply_rate(void) {
    const rate_setting *r = &rates[rateIndex];

    TIM6->PSC = r->psc;
    TIM6->ARR = r->arr;
    TIM6->EGR = TIM_EGR_UG;              // load PSC/ARR now and restart the count

    ADC1->SMPR2 = (ADC1->SMPR2 & ~ADC_SMPR2_SMP15) | ((uint32_t)r->smp << ADC_SMPR2_SMP15_Pos);

    // Hardware oversampling: ratio 2^ovs (OVSR = ovs - 1), right-shift by ovs
    // so the average is still a 12-bit value. TROVS = 0: one timer tick runs
    // all the conversions. (Also applies to the pot reading, which is fine.)
    if (r->ovs == 0u) {
        ADC1->CFGR2 &= ~ADC_CFGR2_ROVSE;
    } else {
        ADC1->CFGR2 = ADC_CFGR2_ROVSE
                    | ((uint32_t)(r->ovs - 1u) << ADC_CFGR2_OVSR_Pos)
                    | ((uint32_t)r->ovs        << ADC_CFGR2_OVSS_Pos);
    }

    // Auto timeout: AUTO_TIMEOUT_MS, but never less than 2 frames' worth of
    // samples (at 1 kSa/s one frame alone takes 640 ms)
    autoSamples = (r->rate / 1000u) * AUTO_TIMEOUT_MS;
    if (autoSamples < 2u * FRAME_SAMPLES) autoSamples = 2u * FRAME_SAMPLES;
}

static void timer_init(void) {
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM6EN;

    TIM6->CR2 = (2u << TIM_CR2_MMS_Pos); // TRGO on every update
    apply_rate();                        // PSC/ARR for the starting rate
    TIM6->CR1 |= TIM_CR1_CEN;            // start counting
}

// Swap between looking at measurement signal vs trigger voltage. Need to stop adc first
static void adc_stop(void) {
    if (ADC1->CR & ADC_CR_ADSTART) {
        ADC1->CR |= ADC_CR_ADSTP;
        while (ADC1->CR & ADC_CR_ADSTP);
    }
}

// Read the trigger-level pin while the ADC is stopped between frames.
// Temporarily switches the ADC to software-started single conversions with
// no DMA, takes LEVEL_AVERAGE readings, then restores the capture settings.
// Takes about 0.2-1.9 ms, depending on the rate (oversampling applies here too).
static void read_trigger_level(void) {
    ADC1->CFGR &= ~ADC_SETTING;
    ADC1->SQR1  = TRIGGER_LEVEL;
    ADC1->ISR   = ADC_ISR_EOC | ADC_ISR_EOS | ADC_ISR_OVR;   // clear leftover flags

    uint32_t sum = 0;
    for (uint32_t i = 0; i < LEVEL_AVERAGE + 1u; i++) {
        ADC1->CR |= ADC_CR_ADSTART;
        while (!(ADC1->ISR & ADC_ISR_EOC));
        uint16_t v = (uint16_t)ADC1->DR;
        if (i > 0) sum += v;               // discard first reading (leftover charge from signal channel)
    }
    triggerLevel = (uint16_t)(sum / LEVEL_AVERAGE); // another typecast
    rearmLevel   = (triggerLevel > HYST_COUNTS) ? (uint16_t)(triggerLevel - HYST_COUNTS) : 0u; //usinge a ternary operator to calculate the voltage threshold

    ADC1->SQR1  = INPUT_SIGNAL;             // back to normal capture settings
    ADC1->CFGR |= ADC_SETTING;
}

static void capture_start(void) {
    adc_stop();
    apply_rate();
    read_trigger_level();

    // Reset the DMA so the next sample lands at first index
    DMA1_Channel1->CCR  &= ~DMA_CCR_EN;
    DMA1_Channel1->CNDTR = RING_LEN;
    DMA1->IFCR = DMA_IFCR_CGIF1;
    DMA1_Channel1->CCR  |= DMA_CCR_EN;

    written        = 0;
    armed          = 0;
    frameReady     = 0;
    frameTriggered = 0;
    state          = WAITING;

    ADC1->ISR = ADC_ISR_OVR | ADC_ISR_EOC | ADC_ISR_EOS;
    ADC1->CR |= ADC_CR_ADSTART;   // when TIM6 overflow starts a conversion
}

// Copy fram samples starting at absolute sample number start from the ring.
// Called from the DMA interrupt right after the samples are complete. The
// oldest sample needed is at most samples + half length behind the newest.
static void copy_frame(uint32_t start) {
    for (uint32_t i = 0; i < FRAME_SAMPLES; i++) {
        frame[i] = ring[(start + i) % RING_LEN];
    }
}

static void finish_frame(uint8_t triggered) {
    adc_stop();                 // stop sampling until the frame has been sent
    frameTriggered = triggered; //was it triggered or auto
    state          = DONE; //flag
    frameReady     = 1; //flag
}

// Run the trigger logic on one half of the ring 
static void process_half(uint32_t ringOffset) {
    if (state == WAITING) {
        for (uint32_t k = 0; k < HALF_LEN; k++) {
            uint32_t n = written + k;          // absolute sample number
            uint16_t s = ring[ringOffset + k];

            if (n < SETTLE_SAMPLES) {          // first few samples: may still hold the pot's charge, skip
                prev = s;
                continue;
            }

            if (!armed) {
                if (s < rearmLevel) armed = 1;
            } else if (s >= triggerLevel) {
                if (n >= PRETRIGGER_SAMPLES + SETTLE_SAMPLES) {   // full pre-trigger history, all settled
                    trigAbs = n;               // rising edge with enough frames to show before it
                    state   = CAPTURING;
                    break;
                }
                armed = 0;                     // too early for a full frame so it skips this edge
            }
            prev = s;
        }
    }

    written += HALF_LEN;

    if (state == CAPTURING) {
        uint32_t start = trigAbs - PRETRIGGER_SAMPLES;
        if (written >= start + FRAME_SAMPLES) {
            copy_frame(start);
            finish_frame(1);
        }
    } else if (state == WAITING && written >= autoSamples) {
        copy_frame(written - FRAME_SAMPLES);   // sends over samples if no edge is found
        finish_frame(0);
    }
}

void DMA1_Channel1_IRQHandler(void) {
    uint32_t isr = DMA1->ISR;
    //clears the flag and tells cpu to analyze samples
    if (isr & DMA_ISR_HTIF1) {                 // first half full
        DMA1->IFCR = DMA_IFCR_CHTIF1;
        if (state != DONE) process_half(0);
    }
    //clears the flag and tells cpu to analyze second half samples 
    if (isr & DMA_ISR_TCIF1) {                 // second half full
        DMA1->IFCR = DMA_IFCR_CTCIF1;
        if (state != DONE) process_half(HALF_LEN);
    }
}

//  Public functions 
void trigger_init(void) {
    gpio_init();
    adc_init();
    dma_init();
    timer_init();
    capture_start();
}

uint8_t trigger_frame_ready(void)          { return frameReady; }
const uint16_t *trigger_get_frame(void)    { return frame; }
uint8_t trigger_frame_was_triggered(void)  { return frameTriggered; }
void trigger_rearm(void)                   { capture_start(); }
uint32_t trigger_get_sample_rate(void)     { return rates[rateIndex].rate; }
uint8_t  trigger_get_rate_index(void)      { return rateIndex; }

// Throw away whatever is being captured and start a fresh frame right away.
// Called from main (not an interrupt). The DMA interrupt is switched off while
// the capture restarts, so it can't run halfway through the reset.
void trigger_restart(void) {
    NVIC_DisableIRQ(DMA1_Channel1_IRQn);

    capture_start();                       // stops the ADC, applies the rate, restarts

    NVIC_ClearPendingIRQ(DMA1_Channel1_IRQn);
    NVIC_EnableIRQ(DMA1_Channel1_IRQn);
}

void trigger_next_rate(void) {
    rateIndex = (uint8_t)((rateIndex + 1u) % NUM_RATES);
    trigger_restart();
}
uint16_t trigger_get_level(void)           { return triggerLevel; }
uint16_t trigger_get_rearm_level(void)     { return rearmLevel; }