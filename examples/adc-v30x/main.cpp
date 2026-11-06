// Hardware test of the ADC on CH32V307 (YD-CH32V307VCT6 board): reads the
// internal reference Vrefint (channel 17) and PB0 (channel 8, header P2-29)
// once a second and prints the raw values over USART1 (PA9, 115200 baud).
//
// Expected: Vrefint is about 1.2 V, so about 1490 counts at VDDA = 3.3 V.
// PB0 reads about 4095 with the pin on 3V3 and about 0 with the pin on GND.
// An open pin gives a floating value.
//
// The start-up code runs PCLK2 at 144 MHz. The ADC clock must not exceed
// 14 MHz and the largest prescaler gives 18 MHz. Thus the start-up hook
// divides APB2 by 2 before the USART starts, and Adc::configureClock() then
// selects /6 (ADC clock 12 MHz). Usart reads PPRE2, so the baud rate stays right.
#include <Adc.h>
#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#include "BasicDebugSerial.h"
#include "Version.h"

namespace {
constexpr uint32_t ppre2Div2 = 4ul << 11;

struct Reading {
   uint16_t vref;
   uint16_t pb0;
};

Reading measure(const Adc &adc) {
   Reading r{ 0, 0 };
   if(!adc.convert(Adc::Vrefint, r.vref) || !adc.convert(Adc::PB0, r.pb0)) {
      basicDebugSerial.println("ADC conversion did not end");
   }
   return r;
}
} // namespace

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("ADC example " VERSION_STRING " for CH32V307");

   hw::GpioPin pb0(GPIOB, 0);
   pb0.configure(hw::GpioPin::Mode::Analog);

   Adc::enableClock();
   Adc::reset();
   // PCLK2 is 72 MHz: the smallest divider under 14 MHz is /6, 12 MHz
   basicDebugSerial.println("ADC clock %lu Hz", Adc::configureClock());
   const Adc adc(ADC1);
   adc.setSamplingTime(Adc::Vrefint, Adc::SamplingCycles::Cycles239_5); // at least 17.1 us
   adc.setSamplingTime(Adc::PB0, Adc::SamplingCycles::Cycles239_5);
   adc.enable();
   if(!adc.calibrate()) { // before the internal channels: TSVREFE keeps the input buffer on
      basicDebugSerial.println("ADC calibration failed");
   }
   adc.enableInternalChannels();
   delaymS(1); // start-up time of Vrefint

   while(true) {
      Reading r = measure(adc);
      // VDDA from Vrefint: 1.2 V typical, so VDDA = 1200 mV * 4095 / raw
      uint32_t vddaMv = r.vref ? 1200ul * 4095 / r.vref : 0;
      basicDebugSerial.println("Vref ch17: %u (VDDA about %u mV), PB0 ch8: %u", r.vref, static_cast<unsigned>(vddaMv), r.pb0);
      delaymS(1000);
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
}

void os_startup_initialize_hardware() {
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // APB2 divided by 2: PCLK2 is 72 MHz. Do it before the USART starts.
   RCC->CFGR0 = (RCC->CFGR0 & ~RCC_CFGR0_PPRE2_MASK) | ppre2Div2;
   // USART1 on PA9/PA10, PB0 as analog input
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_AFIOEN | RCC_USART1EN);
}
