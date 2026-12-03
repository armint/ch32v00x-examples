// Hardware test of the clock and the time base on CH32V208 and CH32V307: the clock source,
// SystemCoreClock, getUptimeTicks() against delaymS(), and the tick count against the
// core-clock cycle counter (SysTick->CNT) until the counter wrapped two times
// (70 s at 144 MHz, 190 s at 48 MHz).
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

// SysTick->CNT is the free-running 32-bit core-clock cycle counter (utils/Timekeeping.h).
static uint32_t cycles() {
   return SysTick->CNT;
}

// Compares the tick count with the cycle count. Each interval is about 1000 ticks, from the tick
// that the previous interval ended with. Its cycle count must be the tick difference times the core
// clock per tick: a tick that the compare value lost or counted twice changes the interval by one
// tick (144000 cycles at 144 MHz), and a compare value that is moved wrong shows at the carry of the
// low word. The test crosses the wrap of the 32-bit cycle counter (2^32 cycles, 29.8 s at 144 MHz,
// 89.5 s at 48 MHz) two times. The tolerance covers the delay between the tick interrupt and the read
// of the counter.
static bool checkCycleCounter() {
   // Two wraps plus 10 s: 69 intervals at 144 MHz, 188 at 48 MHz.
   const auto intervals = static_cast<unsigned>(2ull * 4294967296ull / SystemCoreClock) + 10;
   constexpr uint32_t toleranceCycles = 2000;
   const uint32_t cyclesPerTick = SystemCoreClock / 1000;
   unsigned failed = 0;
   uint32_t worst = 0;

   timestamp_t tick = getUptimeTicks();
   while(getUptimeTicks() == tick) {
   }
   const timestamp_t firstTick = tick = getUptimeTicks();
   uint32_t start = cycles();
   for(unsigned i = 0; i < intervals; ++i) {
      timestamp_t now;
      // A tick that stops (a compare value that the counter has passed) must end in FAIL and not in a hang:
      // the wait ends after two intervals of cycles (below 2^32 at 144 MHz).
      while((now = getUptimeTicks()) < tick + 1000) {
         if(cycles() - start > 2u * 1000u * cyclesPerTick) {
            basicDebugSerial.println("interval %u: tick stopped at %u: FAIL", i, static_cast<unsigned>(now - tick));
            return false;
         }
      }
      const uint32_t cyclesNow = cycles();
      const uint32_t elapsed = cyclesNow - start; // modulo 2^32
      const uint32_t expected = static_cast<uint32_t>(now - tick) * cyclesPerTick;
      const uint32_t error = elapsed > expected ? elapsed - expected : expected - elapsed;
      if(error > worst) {
         worst = error;
      }
      if(error > toleranceCycles) {
         ++failed;
         basicDebugSerial.println("interval %u: %u cycles, expected %u: FAIL", i, elapsed, expected);
      }
      tick = now;
      start = cyclesNow;
      if(i % 10 == 9) {
         basicDebugSerial.println("%u s, worst error %u cycles", i + 1, worst);
      }
   }
   const uint64_t ticks = static_cast<uint64_t>(tick - firstTick);
   const bool ok = failed == 0;
   basicDebugSerial.println("%u ticks, %u intervals out of tolerance, worst error %u cycles: %s", static_cast<unsigned>(ticks), failed,
                            worst, ok ? "ok" : "FAIL");
   return ok;
}

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("Clock and time example " VERSION_STRING);

#if defined(CH32V30x_D8C)
   // The PLL runs at 144 MHz from the 8 MHz crystal. SystemInit() stays on HSI (8 MHz) when HSE or the PLL does not start.
   constexpr const char *pllSource = "PLL (HSE x18)";
#else
   // SystemInit() sets the PLL to 48 MHz from HSI (SetSysClockTo_48MHz_HSI).
   constexpr const char *pllSource = "PLL (HSI x6)";
#endif
   bool pll = (RCC->CFGR0 & RCC_SWS) == RCC_SWS_PLL;
   basicDebugSerial.println("Clock source: %s", pll ? pllSource : "HSI fallback");
   basicDebugSerial.println("SystemCoreClock: %u Hz", SystemCoreClock);

#if defined(CH32V30x_D8C)
   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   hw::GpioPin led(GPIOD, 4);
#endif
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);

   bool ok = pll && checkDelay(10) && checkDelay(100) && checkDelay(1000);
   ok = ok && checkCycleCounter();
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
#if defined(CH32V30x_D8C)
   // USART1 on PA9/PA10, LED on PB4
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_AFIOEN | RCC_USART1EN);
#else
   // USART1 on PA9/PA10, LED on PD4
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN);
#endif
}
