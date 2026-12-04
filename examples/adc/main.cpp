// Hardware test of the Adc driver: reads the internal reference Vrefint and one
// input pin once a second and prints the raw values and the VDD estimate over
// USART1 (115200 baud). It uses the functions that all families share:
// Adc::enableClock(), Adc::configureClock(), enable(), calibrate(),
// enableInternalChannels() and convert().
//
// Input pin and expected Vrefint (1.2 V typical) at VDD = 3.3 V:
// - CH32V307 (YD-CH32V307VCT6): PB0 (channel 8, header P2-29), Vrefint channel 17,
//   12-bit: about 1490 counts.
// - CH32V208: PB0 (channel 8), Vrefint channel 17, 12-bit: about 1490 counts.
// - CH32V002, CH32V006: PC4 (channel 2), Vrefint channel 8, 12-bit: about 1490 counts.
// - CH32V003: PC4 (channel 2), Vrefint channel 8, 10-bit: about 372 counts.
// The pin reads the full scale (4095, or 1023 on CH32V003) on 3V3 and about 0 on
// GND. An open pin gives a floating value.
//
// ADC clock:
// - CH32V307: the start-up code runs PCLK2 at 144 MHz. The ADC clock must not
//   exceed 14 MHz and the largest prescaler gives 18 MHz. Thus the start-up hook
//   divides APB2 by 2 before the USART starts, and Adc::configureClock() then
//   selects /6 (12 MHz). Usart reads PPRE2, so the baud rate stays right.
// - CH32V208: PCLK2 is 48 MHz, so configureClock() selects /4 (12 MHz).
// - CH32V002, CH32V006: HCLK is 48 MHz, so configureClock() selects /4 (12 MHz).
// - CH32V003: HCLK is 48 MHz, so configureClock() selects /8 (6 MHz).
#include <Adc.h>
#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#include "BasicDebugSerial.h"
#include "Version.h"

namespace {
#if defined(CH32V30x_D8C) || defined(CH32V20x_D8W)
GPIO_TypeDef *const inputPort = GPIOB;
constexpr uint8_t inputPin = 0;
constexpr Adc::Channel inputChannel = Adc::PB0;
constexpr Adc::SamplingCycles samplingTime = Adc::SamplingCycles::Cycles239_5; // Vrefint: at least 17.1 us
constexpr uint32_t fullScale = 4095;
#else
GPIO_TypeDef *const inputPort = GPIOC;
constexpr uint8_t inputPin = 4;
constexpr Adc::Channel inputChannel = Adc::PC4;
constexpr Adc::SamplingCycles samplingTime = Adc::SamplingCycles::Cycles241; // the longest: slow sampling for Vrefint
#if defined(CH32V003)
constexpr uint32_t fullScale = 1023; // 10-bit ADC
#else
constexpr uint32_t fullScale = 4095;
#endif
#endif
#if defined(CH32V30x_D8C)
constexpr uint32_t ppre2Div2 = 4ul << 11;
#endif

struct Reading {
   uint16_t vref;
   uint16_t input;
};

Reading measure(const Adc &adc) {
   Reading r{ 0, 0 };
   if(!adc.convert(Adc::Vrefint, r.vref) || !adc.convert(inputChannel, r.input)) {
      basicDebugSerial.println("ADC conversion did not end");
   }
   return r;
}
} // namespace

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("ADC example " VERSION_STRING);

   hw::GpioPin input(inputPort, inputPin);
   input.configure(hw::GpioPin::Mode::Analog);

   Adc::enableClock();
   Adc::reset();
   basicDebugSerial.println("ADC clock %lu Hz", Adc::configureClock());
   const Adc adc(ADC1);
   adc.setSamplingTime(Adc::Vrefint, samplingTime);
   adc.setSamplingTime(inputChannel, samplingTime);
   adc.enable();
   if(!adc.calibrate()) { // before the internal channels: on CH32V20X and CH32V30X, TSVREFE keeps the input buffer on
      basicDebugSerial.println("ADC calibration failed");
   }
   adc.enableInternalChannels();
   delaymS(1); // start-up time of Vrefint

   while(true) {
      Reading r = measure(adc);
      // VDD from Vrefint: 1.2 V typical, so VDD = 1200 mV * full scale / raw
      uint32_t vddMv = r.vref ? 1200ul * fullScale / r.vref : 0;
      basicDebugSerial.println("Vref ch%u: %u (VDD about %u mV), input ch%u: %u", static_cast<unsigned>(Adc::Vrefint), r.vref,
                               static_cast<unsigned>(vddMv), static_cast<unsigned>(inputChannel), r.input);
      delaymS(1000);
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
#if !defined(CH32V30x_D8C)
   SetSysClockTo_48MHz_HSI();
#endif
}

void os_startup_initialize_hardware() {
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
#if defined(CH32V30x_D8C)
   // APB2 divided by 2: PCLK2 is 72 MHz. Do it before the USART starts.
   RCC->CFGR0 = (RCC->CFGR0 & ~RCC_PPRE2) | ppre2Div2;
#endif
   // USART1 (PA9/PA10, on CH32V00X PD5/PD6) and the input port
#if defined(CH32V30x_D8C) || defined(CH32V20x_D8W)
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_AFIOEN | RCC_USART1EN);
#else
   RCC->APB2PCENR |= (RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN);
#endif
}
