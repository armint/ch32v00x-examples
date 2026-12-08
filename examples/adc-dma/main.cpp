// ADC with DMA: the ADC scans two channels without end, and DMA1 channel 1 copies each result into a
// buffer of two 16-bit values in circular mode. After one software start, the CPU only reads the buffer.
// The main loop prints values[0] (the pin) and values[1] (Vrefint) on USART1 (115200 baud) every 500 ms.
// - CH32V002, CH32V006: PC4 and Vrefint. ADC clock 48 MHz / 4 = 12 MHz (the limit is 48 MHz).
// - CH32V003: PC4 and Vrefint. ADC clock 48 MHz / 4 = 12 MHz. This needs VDD >= 3.2 V (6 MHz at 2.8 V).
// - CH32V208: PB0 and Vrefint. ADC clock PCLK2 48 MHz / 4 = 12 MHz (the limit is 14 MHz).
// - CH32V307 (YD-CH32V307VCT6 board): PB0 (header P2-29) and Vrefint. The start-up hook divides APB2
//   by 2 (PCLK2 72 MHz), and the ADC clock is 72 MHz / 8 = 9 MHz (the limit is 14 MHz).
// calibrate() runs before the DMA channel and the conversion start. CH32V002 and CH32V006 have no
// calibration: the call only checks that the ADC is on. On CH32V208 and CH32V307, Vrefint is enabled
// after the calibration.
#include "DebugSerial.h"
#include "Version.h"
#include <Adc.h>
#include <delaybusywait.h>
#include <peripherals/Dma.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

namespace {
#if defined(CH32V30x_D8C)
// YD-CH32V307VCT6 board: PB0 (header P2-29) and the internal reference Vrefint.
// Expect about 1490 counts for Vrefint at VDDA = 3.3 V.
GPIO_TypeDef *const adcPort = GPIOB;
constexpr uint8_t adcPin = 0;
constexpr Adc::Channel pinChannel = Adc::Channel::PB0;
constexpr Adc::Channel vrefChannel = Adc::Channel::Vrefint;
// Vrefint needs at least 17.1 us
constexpr Adc::SamplingCycles samplingTime = Adc::SamplingCycles::Cycles239_5;
// PCLK2 is 72 MHz (see os_startup_initialize_hardware), div 8 -> 9 MHz. The limit is 14 MHz.
constexpr Adc::ClockDivider adcClockDivider = Adc::ClockDivider::div8;
// APB2 prescaler value "divide by 2" in RCC_CFGR0.PPRE2
constexpr uint32_t ppre2Div2 = 4ul << 11;
#elif defined(CH32V20x_D8W)
// CH32V208: PB0 (channel 8) and the internal reference Vrefint (channel 17).
// Expect about 1490 counts for Vrefint at VDDA = 3.3 V.
GPIO_TypeDef *const adcPort = GPIOB;
constexpr uint8_t adcPin = 0;
constexpr Adc::Channel pinChannel = Adc::Channel::PB0;
constexpr Adc::Channel vrefChannel = Adc::Channel::Vrefint;
// Vrefint needs at least 17.1 us
constexpr Adc::SamplingCycles samplingTime = Adc::SamplingCycles::Cycles239_5;
// PCLK2 is 48 MHz, div 4 -> 12 MHz. The limit is 14 MHz.
constexpr Adc::ClockDivider adcClockDivider = Adc::ClockDivider::div4;
#else
GPIO_TypeDef *const adcPort = GPIOC;
constexpr uint8_t adcPin = 4;
constexpr Adc::Channel pinChannel = Adc::Channel::PC4;
constexpr Adc::Channel vrefChannel = Adc::Channel::Vrefint;
constexpr Adc::SamplingCycles samplingTime = Adc::SamplingCycles::Cycles241;
// Main clock div 4 -> 12MHz
constexpr Adc::ClockDivider adcClockDivider = Adc::ClockDivider::div4;
#endif
} // namespace

void USART1_IRQHandler(void) {
   debugSerial.handleInterrupt();
}

int main() {
   debugSerial.initialize();
   debugSerial.println("ADC DMA Example " VERSION_STRING
                       " (GCC " STR(__GNUC__) "." STR(__GNUC_MINOR__) "." STR(__GNUC_PATCHLEVEL__) ")");
   debugSerial.println("System clock: %u Hz", SystemCoreClock);
   debugSerial.flush();
   volatile uint16_t values[2]{};


   // Configure the IO for analog input
   hw::GpioPin adcIO(adcPort, adcPin);
   adcIO.configure(hw::GpioPin::Mode::Analog);

   // DMA configuration
   // Channel 1 is for the ADC
   Dma::Channel adcDmaChannel(DMA1, 1);
   // Disable before configuration
   adcDmaChannel.disable();
   // High priority
   adcDmaChannel.setPriority(Dma::ChannelPriority::high);
   // Configure the channel to copy 16 bit words from the adc to the memory, increasing the memory address after the conversion
   adcDmaChannel.configure(const_cast<uint32_t *>(&(ADC1->RDATAR)), const_cast<uint16_t *>(values), Dma::DataSize::Size16Bits,
                           Dma::DataSize::Size16Bits, Dma::Direction::PeripheralToMemory, true, false);
   // Memory block is 2 words large
   adcDmaChannel.setTransferCount(2);
   // Circular conversion -> keep going
   adcDmaChannel.setCircular(true);

   // ADC configuration

   // Configure the ADC clock divider
   Adc::setClockDivider(adcClockDivider);
   Adc adc(ADC1);
   // Reset the ADC to the default state
   adc.reset();
   // Add the 2 channels
   adc.configureRegularChannel(0, pinChannel);
   adc.configureRegularChannel(1, vrefChannel);
   // Use 2 channels for regular conversion
   adc.setRegularConversionCount(2);
   // Set the sampling time for the 2 channels
   adc.setSamplingTime(pinChannel, samplingTime);
   adc.setSamplingTime(vrefChannel, samplingTime);
   // Enable ADC DMA triggering
   adc.enableDMA();
   // Enable scan conversion
   adc.enableScanConversion();
   // Enable continuous conversion
   adc.enableContinuousConversion();
   // Set software conversion trigger
   adc.setRegularConversionTrigger(Adc::RegularTrigger::SWSTART);
   // Enable before calibration
   adc.enable();
   // Calibrate the ADC
   adc.calibrate();
#if defined(CH32V30x_D8C) || defined(CH32V20x_D8W)
   // After the calibration: TSVREFE keeps the input buffer on and spoils the calibration
   adc.enableInternalChannels();
   delaymS(1); // start-up time of Vrefint
#endif

   // Enable the DMA channel
   adcDmaChannel.enable();

   // Start the conversion
   adc.start();
   while(true) {
      debugSerial.println("ADC values: %lu, %lu", static_cast<uint32_t>(values[0]), static_cast<uint32_t>(values[1]));
      delaymS(500);
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
#if !defined(CH32V30x_D8C)
   SetSysClockTo_48MHz_HSI();
#endif
}

void os_startup_initialize_hardware() {
#if defined(CH32V30x_D8C)
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // APB2 divided by 2: PCLK2 is 72 MHz, for the ADC clock limit. Do it before the USART starts.
   RCC->CFGR0 = (RCC->CFGR0 & ~RCC_PPRE2) | ppre2Div2;
   // USART1 on PA9/PA10, PB0 as analog input
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_ADC1EN | RCC_AFIOEN | RCC_USART1EN);
   RCC->AHBPCENR |= RCC_DMA1EN;
#else
   SystemCoreClock = 48000000;
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_ADC1EN | RCC_AFIOEN | RCC_USART1EN);
#if defined(CH32V20x_D8W)
   RCC->APB2PCENR |= RCC_IOPBEN; // PB0 is the ADC input
#endif
   RCC->AHBPCENR |= RCC_DMA1EN;
#endif
}