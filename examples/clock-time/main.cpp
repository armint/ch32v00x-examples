// Hardware test of the clock and the time base on CH32V307: the clock source,
// SystemCoreClock, and getUptimeTicks() against delaymS().
#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#include "BasicDebugSerial.h"
#include "Version.h"

// One tick is 1 ms (SysTick_Config below). delaymS(n) waits until n more ticks passed,
// so it may overshoot by one tick, never undershoot.
static bool checkDelay(duration_t msec) {
   timestamp_t start = getUptimeTicks();
   delaymS(msec);
   timestamp_t elapsed = getUptimeTicks() - start;
   bool ok = elapsed >= msec && elapsed <= msec + 1;
   basicDebugSerial.println("delaymS(%u): %u ticks, %s", msec, static_cast<unsigned>(elapsed), ok ? "ok" : "FAIL");
   return ok;
}

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("Clock and time example " VERSION_STRING);

   // The PLL runs at 144 MHz from the 8 MHz crystal. SystemInit() stays on HSI (8 MHz) when HSE or the PLL does not start.
   bool pll = (RCC->CFGR0 & RCC_CFGR0_SWS_MASK) == RCC_CFGR0_SWS_PLL;
   basicDebugSerial.println("Clock source: %s", pll ? "PLL (HSE x18)" : "HSI fallback");
   basicDebugSerial.println("SystemCoreClock: %u Hz", SystemCoreClock);

   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);

   bool ok = pll && checkDelay(10) && checkDelay(100) && checkDelay(1000);
   basicDebugSerial.println(ok ? "PASS" : "FAIL");

   // The LED shows the result: slow blink for PASS, fast blink for FAIL.
   while(true) {
      led.toggle();
      delaymS(ok ? 500 : 100);
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
}

void os_startup_initialize_hardware() {
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // USART1 on PA9/PA10, LED on PB4
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_AFIOEN | RCC_USART1EN);
}
