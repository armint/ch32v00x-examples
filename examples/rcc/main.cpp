// Hardware test of the Rcc driver on CH32V208 and CH32V307 (on CH32V307 the YD-CH32V307VCT6
// board). The result goes to USART1 (PA9, 115200 baud) and the LED (PD4, on CH32V307 PB4): slow
// blink for PASS, fast blink for FAIL.
//
// 1. Prints the bus clocks. The start-up sets all prescalers to /1, so all clocks are SystemCoreClock.
// 2. Sets PPRE1 to /2 and checks that only getAPBClock() halves. USART1 is on APB2, so the
//    serial output does not change.
// 3. For TIM3 (APB1) and TIM1 (APB2): a write to the prescaler register PSC has no effect while
//    the clock is off. After the enable the write stays. After the reset PSC has its reset value 0
//    and the clock stays on.
#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <peripherals/Rcc.h>
#include <startup-hooks.h>

#include "BasicDebugSerial.h"
#include "Version.h"

namespace {
bool ok = true;

void result(const char *what, bool pass) {
   basicDebugSerial.println("%s: %s", what, pass ? "ok" : "FAIL");
   ok = ok && pass;
}

void printBusClocks() {
   basicDebugSerial.println("HCLK %u Hz, PCLK1 %u Hz, PCLK2 %u Hz", Rcc::getAHBClock(), Rcc::getAPBClock(), Rcc::getAPB2Clock());
}

void checkBusClocks() {
   basicDebugSerial.println("SystemCoreClock: %u Hz", SystemCoreClock);
   printBusClocks();
   result("HCLK is SystemCoreClock", Rcc::getAHBClock() == SystemCoreClock);
   result("PCLK1 and PCLK2 are HCLK", Rcc::getAPBClock() == SystemCoreClock && Rcc::getAPB2Clock() == SystemCoreClock);

   // Rcc has no prescaler setter yet: write PPRE1 (CFGR0 bits 10:8) directly. 100 is /2.
   const uint32_t saved = RCC->CFGR0;
   RCC->CFGR0 = (saved & ~RCC_PPRE1) | (4ul << 8);
   basicDebugSerial.println("PPRE1 = /2:");
   printBusClocks();
   result("PCLK1 is HCLK / 2", Rcc::getAPBClock() == Rcc::getAHBClock() / 2);
   result("PCLK2 does not change", Rcc::getAPB2Clock() == Rcc::getAHBClock());
   RCC->CFGR0 = saved;
}

// The clock enable and the reset of one timer, seen through its PSC register.
void checkTimer(const char *name, TIM_TypeDef *timer, void (*enableClock)(), void (*reset)(), const volatile uint32_t &enableRegister, uint32_t enableBit) {
   constexpr uint32_t pattern = 0x1234;
   basicDebugSerial.println("%s:", name);

   timer->PSC = pattern;
   const uint32_t clockOff = timer->PSC;
   basicDebugSerial.println("  clock off: PSC reads 0x%04X after a write of 0x%04X", clockOff, pattern);
   result("  write without clock has no effect", clockOff != pattern);

   enableClock();
   timer->PSC = pattern;
   const uint32_t clockOn = timer->PSC;
   basicDebugSerial.println("  clock on: PSC reads 0x%04X", clockOn);
   result("  enable", clockOn == pattern && (enableRegister & enableBit) != 0);

   reset();
   const uint32_t afterReset = timer->PSC;
   basicDebugSerial.println("  after reset: PSC reads 0x%04X", afterReset);
   result("  reset", afterReset == 0);
   result("  clock stays on after the reset", (enableRegister & enableBit) != 0);
}
} // namespace

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("Rcc example " VERSION_STRING);

#if defined(CH32V30x_D8C)
   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   hw::GpioPin led(GPIOD, 4);
#endif
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);

   checkBusClocks();
   checkTimer("TIM3 (APB1)", TIM3, Rcc::enableTIM3Clock, Rcc::resetTIM3, RCC->APB1PCENR, RCC_TIM3EN);
   checkTimer("TIM1 (APB2)", TIM1, Rcc::enableTIM1Clock, Rcc::resetTIM1, RCC->APB2PCENR, RCC_TIM1EN);

   basicDebugSerial.println(ok ? "PASS" : "FAIL");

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
#if !defined(CH32V30x_D8C)
   // SystemInit() of CH32V20x sets PPRE1 to /2. Step 1 expects all prescalers at /1.
   RCC->CFGR0 &= ~RCC_PPRE1;
#endif
   // USART1 on PA9/PA10, LED on PB4 (CH32V307) or PD4
   Rcc::enableGPIOAClock();
#if defined(CH32V30x_D8C)
   Rcc::enableGPIOBClock();
#else
   RCC->APB2PCENR |= RCC_IOPDEN;
#endif
   Rcc::enableAFIOClock();
   Rcc::enableUSART1Clock();
}
