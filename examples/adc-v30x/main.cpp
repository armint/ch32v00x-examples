// Hardware test of the ADC on CH32V307 (YD-CH32V307VCT6 board): reads the
// internal reference Vrefint (channel 17) and PB0 (channel 8, header P2-29)
// once a second and prints the raw values over USART1 (PA9, 115200 baud).
//
// Expected: Vrefint is about 1.2 V, so about 1490 counts at VDDA = 3.3 V.
// PB0 reads about 4095 with the pin on 3V3 and about 0 with the pin on GND.
// An open pin gives a floating value.
//
// The start-up code runs PCLK2 at 144 MHz. The ADC clock must not exceed
// 14 MHz and the largest prescaler gives 18 MHz. Thus the measurement runs
// with APB2 divided by 2 (ADC clock 9 MHz) and APB2 goes back to
// undivided before the print, because Usart assumes PCLK2 = SystemCoreClock.
#include <delaybusywait.h>
#include <peripherals/Adc.h>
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

uint16_t convert(const Adc &adc, Adc::Channel channel) {
   adc.configureRegularChannel(0, channel);
   adc.setRegularConversionCount(1);
   adc.start();
   while(!adc.isConversionComplete()) {
   }
   return adc.value(); // Reading the data register clears the flag
}

Reading measure(const Adc &adc) {
   // Do not divide the bus while a character is in the USART shifter.
   (void)basicDebugSerial.flush();
   RCC->CFGR0 = (RCC->CFGR0 & ~RCC_CFGR0_PPRE2_MASK) | ppre2Div2;
   Reading r{ convert(adc, Adc::Channel::CH17_Vref), convert(adc, Adc::Channel::CH8_PB0) };
   RCC->CFGR0 &= ~RCC_CFGR0_PPRE2_MASK;
   return r;
}
} // namespace

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("ADC example " VERSION_STRING " for CH32V307");

   hw::GpioPin pb0(GPIOB, 0);
   pb0.configure(hw::GpioPin::Mode::Analog);

   Adc adc(ADC1);
   adc.enableClock();
   adc.reset();
   RCC->CFGR0 = (RCC->CFGR0 & ~RCC_CFGR0_PPRE2_MASK) | ppre2Div2;
   Adc::setClockDivider(Adc::ClockDivider::div8);
   adc.setSamplingTime(Adc::Channel::CH17_Vref, Adc::SamplingCycles::ADCSampling239_5); // at least 17.1 us
   adc.setSamplingTime(Adc::Channel::CH8_PB0, Adc::SamplingCycles::ADCSampling239_5);
   adc.setRegularConversionTrigger(Adc::RegularTrigger::SWSTART);
   adc.enable();
   adc.calibrate(); // before the internal channels: TSVREFE keeps the input buffer on
   adc.enableInternalChannels();
   delaymS(1); // start-up time of Vrefint
   RCC->CFGR0 &= ~RCC_CFGR0_PPRE2_MASK;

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
   // USART1 on PA9/PA10, PB0 as analog input
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_AFIOEN | RCC_USART1EN);
}
