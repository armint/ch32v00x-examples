// Hardware test of the CH32V30X GPIO API beyond GpioPin and FastPin: hw::Afio,
// Exti and GpioInterrupt. Board: YD-CH32V307VCT6.
//
// LED1 (red) on PA15 and LED2 (green) on PB4 are active high. The USR key
// on PB3 is active low (on-board pull-up).
//
// 1. Self-check, no action needed. It checks the registers of Afio and Exti,
//    and the interrupt path: it sets a software interrupt on the EXTI lines
//    12 (own interrupt), and 6 and 8 (shared interrupt EXTI9_5), and counts
//    the handler calls.
//    - FAIL: LED1 and LED2 blink in turn, 100 ms each, without end.
//    - PASS: LED1 and LED2 light together for 0.5 s, then go off for 0.5 s.
// 2. Key test, after PASS. GpioInterrupt calls a handler on both edges of PB3.
//    - LED2 is on while you hold the key (the handler reads the pin).
//    - LED1 changes state at each key press (falling edge).
//    No LED is on when the key is not pressed, until the first press.
//
// The test does not turn SWD off (SwjConfig::Disabled), because a debugger
// cannot connect after that. It does not check the pins of the remaps: the
// peripherals that use them are not enabled.

#include <Afio.h>
#include <delaybusywait.h>
#include <initializer_list>
#include <peripherals/Exti.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/GpioInterrupt.h>
#include <utils/Timekeeping.h>

namespace {

using Pin = hw::GpioPin;

Pin led1() {
   return { GPIOA, 15 };
}

Pin led2() {
   return { GPIOB, 4 };
}

Pin key() {
   return { GPIOB, 3 };
}

volatile uint32_t hits[3];

void countHit(void *arg) {
   *static_cast<volatile uint32_t *>(arg) += 1;
}

void onKey(void *) {
   const bool pressed = !key().read();
   led2().write(pressed);
   if(pressed) {
      led1().toggle();
   }
}

// Switches the remap on and off. Only the bit of the remap may change.
bool remapRoundTrip(void (*remap)(bool), uint32_t bit) {
   const uint32_t before = AFIO->PCFR1;
   remap(true);
   const bool on = AFIO->PCFR1 == (before | bit);
   remap(false);
   const bool off = AFIO->PCFR1 == (before & ~bit);
   remap(before & bit); // back to the start value
   return on && off && AFIO->PCFR1 == before;
}

bool checkAfio() {
   const uint32_t pcfr1 = AFIO->PCFR1;
   const uint32_t pcfr2 = AFIO->PCFR2;
   bool ok = true;
   ok &= remapRoundTrip(hw::Afio::remapSpi1, AFIO_PCFR1_SPI1_RM);
   ok &= remapRoundTrip(hw::Afio::remapSpi3, AFIO_PCFR1_SPI3_RM);
   ok &= remapRoundTrip(hw::Afio::remapI2c1, AFIO_PCFR1_I2C1_RM);
   ok &= remapRoundTrip(hw::Afio::remapUsart1, AFIO_PCFR1_USART1_RM);
   ok &= remapRoundTrip(hw::Afio::remapUsart2, AFIO_PCFR1_USART2_RM);

   const uint32_t usart3Base = pcfr1 & ~AFIO_PCFR1_USART3_RM_MASK;
   hw::Afio::remapUsart3(hw::Afio::Usart3Remap::Full);
   ok &= AFIO->PCFR1 == (usart3Base | AFIO_PCFR1_USART3_RM_MASK);
   hw::Afio::remapUsart3(hw::Afio::Usart3Remap::Partial);
   ok &= AFIO->PCFR1 == (usart3Base | (1ul << 4));
   hw::Afio::remapUsart3(hw::Afio::Usart3Remap::None);
   ok &= AFIO->PCFR1 == usart3Base;

   hw::Afio::setSwjConfig(hw::Afio::SwjConfig::SwdOnly);
   ok &= (AFIO->PCFR1 & AFIO_PCFR1_SW_CFG_MASK) == 0;

   // Put the remap bits of the start value back, then compare.
   hw::Afio::setRemap(~AFIO_PCFR1_SW_CFG_MASK, pcfr1);
   return ok && AFIO->PCFR1 == (pcfr1 & ~AFIO_PCFR1_SW_CFG_MASK) && AFIO->PCFR2 == pcfr2;
}

// Line 12 is unused: it is free for the register checks.
bool checkExtiRegisters() {
   bool ok = true;
   Exti::setPortForExtiLine(12, Exti::Port::D);
   ok &= (AFIO->EXTICR[3] & 0xF) == 3;
   Exti::setPortForExtiLine(12, Exti::Port::A);
   ok &= (AFIO->EXTICR[3] & 0xF) == 0;

   for(auto edge : { Exti::TriggerEdge::Rising, Exti::TriggerEdge::Falling, Exti::TriggerEdge::Both, Exti::TriggerEdge::Disabled }) {
      Exti::setTriggerEdgeForLine(12, edge);
      ok &= Exti::getTriggerEdgeForLine(12) == edge;
   }

   Exti::enableInterrupt(12);
   ok &= !Exti::isInterruptMasked(12);
   Exti::disableInterrupt(12);
   ok &= Exti::isInterruptMasked(12);
   return ok;
}

bool connect(uint8_t pin, GPIO_TypeDef *port, volatile uint32_t &counter) {
   return GpioInterrupt::connectHandler(&countHit, const_cast<uint32_t *>(&counter), port, pin, Exti::TriggerEdge::Rising);
}

// Sets the software interrupt of the lines in mask, and waits for the handler.
void trigger(uint32_t mask) {
   EXTI->SWIEVR = 0;
   EXTI->SWIEVR = mask;
   delaymS(2);
}

bool checkInterruptPath() {
   bool ok = true;
   ok &= connect(12, GPIOB, hits[0]);
   ok &= connect(6, GPIOC, hits[1]);
   ok &= connect(8, GPIOD, hits[2]);
   // Same line number on another port: refused.
   ok &= !GpioInterrupt::connectHandler(&countHit, nullptr, GPIOA, 12, Exti::TriggerEdge::Rising);
   ok &= (AFIO->EXTICR[3] & 0xF) == 1 && ((AFIO->EXTICR[1] >> 8) & 0xF) == 2 && (AFIO->EXTICR[2] & 0xF) == 3;

   trigger(1ul << 12);
   ok &= hits[0] == 1 && hits[1] == 0 && hits[2] == 0 && !Exti::isInterruptPending(12);
   trigger(1ul << 6);
   ok &= hits[0] == 1 && hits[1] == 1 && hits[2] == 0;
   trigger((1ul << 6) | (1ul << 8));
   ok &= hits[0] == 1 && hits[1] == 2 && hits[2] == 1;

   // After the disconnect, a software interrupt does not call the handler.
   ok &= GpioInterrupt::disconnectHandler(GPIOB, 12);
   ok &= GpioInterrupt::disconnectHandler(GPIOC, 6);
   ok &= GpioInterrupt::disconnectHandler(GPIOD, 8);
   trigger((1ul << 12) | (1ul << 6) | (1ul << 8));
   ok &= hits[0] == 1 && hits[1] == 2 && hits[2] == 1;
   for(uint8_t line : { 12, 6, 8 }) {
      Exti::clearInterruptPending(line);
   }
   EXTI->SWIEVR = 0;
   return ok;
}

[[noreturn]] void fail() {
   led1().clear();
   led2().set();
   while(true) {
      led1().toggle();
      led2().toggle();
      delaymS(100);
   }
}

} // namespace

int main() {
   for(Pin led : { led1(), led2() }) {
      led.configure(Pin::Mode::Output, Pin::OutputType::PushPull, Pin::Pull::None, Pin::Speed::VeryHigh);
   }
   key().configure(Pin::Mode::Input, Pin::OutputType::PushPull, Pin::Pull::Up);

   // Run all checks: the order is fixed, and a failed check does not skip the others.
   bool ok = checkAfio();
   ok = checkExtiRegisters() && ok;
   ok = checkInterruptPath() && ok;
   if(!ok) {
      fail();
   }
   led1().set();
   led2().set();
   delaymS(500);
   led1().clear();
   led2().clear();
   delaymS(500);

   if(!GpioInterrupt::connectHandler(&onKey, nullptr, GPIOB, 3, Exti::TriggerEdge::Both)) {
      fail();
   }
   while(true) {
      asm volatile("wfi");
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
}

void os_startup_initialize_hardware() {
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   RCC->APB2PCENR |= RCC_IOPAEN | RCC_IOPBEN | RCC_IOPCEN;
}
