// Hardware test of hw::FastPin: the pin writes, the read and the direction
// switch (setOutput(), setInput(), setConfig<>()).
//
// The LED must light when its pin is high. One cycle of the LED:
// - 3 short flashes: FastPin set() and clear() on an output.
// - 0.5 s on, 0.5 s off, 0.5 s on: the pin stays high (OUTDR = 1). Only
//   the direction changes: output, floating input, output. If the LED stays
//   on for 1.5 s, setInput() did not change the pin.
// - 1 s off.
// The LED is on without a pause when a self-check fails: the read of the
// pin level, or the CNF/MODE field in CFGLR or CFGHR.

#include <delaybusywait.h>
#include <peripherals/FastPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#if defined(CH32V30x_D8C)
using Led = hw::FastPin<GPIOB_BASE, 4>; // blue LED of the YD-CH32V307VCT6 board
#else
using Led = hw::FastPin<GPIOD_BASE, 4>;
#endif

#if !defined(CH32V003) && !defined(CH32V002) && !defined(CH32V006)
// A pin of CFGHR (pins 8-15), set to an input only: the check drives no level.
using HighPin = hw::FastPin<GPIOB_BASE, 8>;
#define HAS_HIGH_PINS 1
#endif

namespace {

template <typename P>
uint8_t configField() {
   const volatile uint32_t *cfg = &P::port()->CFGLR;
   const uint8_t pin = P::pin().pin;
   return (cfg[pin / 8] >> ((pin % 8) * 4)) & 0xF;
}

// The 4-bit field of the pin has the value, and the other fields of the
// register keep their values.
template <typename P, uint8_t Config>
bool checkSetConfig() {
   const volatile uint32_t *cfg = &P::port()->CFGLR;
   const uint8_t pin = P::pin().pin;
   const uint32_t own = 0xFUL << ((pin % 8) * 4);
   const uint32_t before = cfg[pin / 8] & ~own;
   P::template setConfig<Config>();
   return configField<P>() == Config && (cfg[pin / 8] & ~own) == before;
}

[[noreturn]] void fail() {
   Led::set();
   Led::setOutput();
   while(true) {
   }
}

void check(bool ok) {
   if(!ok) {
      fail();
   }
}

void selfCheck() {
   // Input with pull. setConfig() does not write OUTDR, and OUTDR is 0, so the pull is down.
   constexpr uint8_t pullInput = hw::gpio_f1::pinConfig(hw::GpioPin::Mode::Input, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::Down);
   check(checkSetConfig<Led, Led::InputConfig>());
   check(checkSetConfig<Led, pullInput>());
   check(checkSetConfig<Led, Led::OutputConfig>());
#if HAS_HIGH_PINS
   check(checkSetConfig<HighPin, pullInput>());
   // Ends at the reset value of the pin: floating input.
   check(checkSetConfig<HighPin, HighPin::InputConfig>());
#endif
}

} // namespace

int main() {
   Led::clear();
   selfCheck(); // leaves the LED pin an output
   while(true) {
      for(int i = 0; i < 3; i = i + 1) {
         Led::set();
         delaymS(1);
         check(Led::read());
         delaymS(99);
         Led::clear();
         delaymS(1);
         check(!Led::read());
         delaymS(199);
      }
      Led::write(true);
      delaymS(500);
      Led::setInput();
      delaymS(500);
      Led::setOutput();
      delaymS(500);
      Led::write(false);
      delaymS(1000);
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
}

void os_startup_initialize_hardware() {
#if defined(CH32V30x_D8C)
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   RCC->APB2PCENR |= RCC_IOPBEN;
#else
   SystemCoreClock = 48000000;
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->PB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN);
#if HAS_HIGH_PINS
   RCC->PB2PCENR |= RCC_IOPBEN;
#endif
#endif
}
