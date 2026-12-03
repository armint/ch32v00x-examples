// Hardware test of hw::CycleCounter on CH32V208 and CH32V307: it counts the core clock cycles of
// delaymS() and prints the measured core clock and PASS or FAIL. The counter is SysTick->CNT, the
// low word of the free-running 64-bit SysTick counter (peripherals/CycleCounter.h).
#include <delaybusywait.h>
#include <peripherals/CycleCounter.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#include "BasicDebugSerial.h"
#include "Version.h"

// The tolerance covers the delay between the tick interrupt and the read of the counter.
constexpr uint32_t toleranceCycles = 2000;

// Waits for the next tick. One tick is 1 ms (SysTick_Config below). delaymS() ends at a tick, so a
// measurement that starts at a tick too gives msec whole ticks.
static void waitForTick() {
   const timestamp_t tick = getUptimeTicks();
   while(getUptimeTicks() == tick) {
   }
}

static uint32_t cycleError(uint32_t elapsed, uint32_t expected) {
   return elapsed > expected ? elapsed - expected : expected - elapsed;
}

// Counts the cycles of delaymS(msec) and compares them with SystemCoreClock.
static bool checkDelay(uint32_t msec) {
   waitForTick();
   const uint32_t start = hw::CycleCounter::count();
   delaymS(msec);
   const uint32_t elapsed = hw::CycleCounter::count() - start;
   const uint32_t expected = msec * (SystemCoreClock / 1000);
   const uint32_t error = cycleError(elapsed, expected);
   const uint32_t measuredHz = static_cast<uint32_t>(static_cast<uint64_t>(elapsed) * 1000u / msec);
   const bool ok = error <= toleranceCycles;
   basicDebugSerial.println("delaymS(%u): %u cycles, expected %u, measured clock %u Hz: %s", msec, elapsed, expected, measuredHz,
                            ok ? "ok" : "FAIL");
   return ok;
}

// start() on a running counter must not stop it, reset it or change its clock.
static bool checkStartKeepsCounter() {
   waitForTick();
   const uint32_t before = hw::CycleCounter::count();
   hw::CycleCounter::start();
   delaymS(1);
   const uint32_t elapsed = hw::CycleCounter::count() - before;
   const bool ok = cycleError(elapsed, SystemCoreClock / 1000) <= toleranceCycles;
   basicDebugSerial.println("start() on a running counter: %u cycles over delaymS(1): %s", elapsed, ok ? "ok" : "FAIL");
   return ok;
}

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("Cycle counter example " VERSION_STRING);
   basicDebugSerial.println("SystemCoreClock: %u Hz", SystemCoreClock);

#if defined(CH32V30x_D8C)
   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   hw::GpioPin led(GPIOD, 4);
#endif
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);

   hw::CycleCounter::start();
   bool ok = checkStartKeepsCounter();
   ok = checkDelay(10) && ok;
   ok = checkDelay(100) && ok;
   ok = checkDelay(1000) && ok;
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
