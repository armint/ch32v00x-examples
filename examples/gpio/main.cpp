// Hardware test of the GPIO API beyond GpioPin and FastPin: hw::Afio, Exti and
// GpioInterrupt. The result goes to the debug serial port and the two LEDs.
//
// Pins (LEDs active high, the key active low with the internal pull-up):
// - CH32V307 (YD-CH32V307VCT6): LED1 PA15, LED2 PB4, the USR key on PB3.
// - CH32V208: LED1 PD4, LED2 PD5, a key from PB3 to GND on a jumper wire.
// - CH32V002, CH32V003, CH32V006: LED1 PD4, LED2 PD5, a key from PC3 to GND
//   on a jumper wire. PD5 is the default USART1 TX pin, so the example moves
//   USART1 to TX PC0 and RX PC1 with the Afio remap.
//
// 1. Self-check, no action needed. It checks the registers of Afio and Exti,
//    and the interrupt path: it sets a software interrupt on three EXTI lines
//    and counts the handler calls. On CH32V208 and CH32V307, line 12 is on
//    EXTI15_10, and lines 6 and 8 share EXTI9_5. On CH32V00X, lines 2, 6
//    and 7 share EXTI7_0. The serial line shows each check and the result.
//    - FAIL: LED1 and LED2 blink in turn, 100 ms each, without end.
//    - PASS: LED1 and LED2 light together for 0.5 s, then go off for 0.5 s.
// 2. Key test, after PASS. GpioInterrupt calls a handler on both edges of the key.
//    - LED2 is on while you hold the key (the handler reads the pin).
//    - LED1 changes state at each key press (falling edge).
//    No LED is on when the key is not pressed, until the first press.
//
// The test does not turn SWD off (SwjConfig::Disabled), because a debugger
// cannot connect after that. It does not check the pins of the remaps, except
// the USART1 remap on CH32V00X: the serial output shows that it works.

#include <Afio.h>
#include <delaybusywait.h>
#include <initializer_list>
#include <peripherals/Exti.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/GpioInterrupt.h>
#include <utils/Timekeeping.h>

#include "BasicDebugSerial.h"
#include "Usart1Pins.h"
#include "Version.h"

#if defined(CH32V30x_D8C) || defined(CH32V20x_D8W)
#define GPIO_EXTI_V30X 1 // four EXTICR registers, 4 bits for each line
#endif

namespace {

using Pin = hw::GpioPin;

#if defined(CH32V30x_D8C)
Pin led1() {
   return { GPIOA, 15 };
}
Pin led2() {
   return { GPIOB, 4 };
}
#else
Pin led1() {
   return { GPIOD, 4 };
}
Pin led2() {
   return { GPIOD, 5 };
}
#endif

#if defined(GPIO_EXTI_V30X)
constexpr uint8_t keyPinNumber = 3;
GPIO_TypeDef *keyPort() {
   return GPIOB;
}
// A free line for the register checks, and three lines for the interrupt path:
// line 12 is on EXTI15_10, lines 6 and 8 share EXTI9_5.
constexpr uint8_t registerLine = 12;
constexpr uint8_t lineA = 12;
constexpr uint8_t lineB = 6;
constexpr uint8_t lineC = 8;
#else
constexpr uint8_t keyPinNumber = 3;
GPIO_TypeDef *keyPort() {
   return GPIOC;
}
// All lines share EXTI7_0. Line 3 is the key, lines 4 and 5 are the LED pins.
constexpr uint8_t registerLine = 1;
constexpr uint8_t lineA = 2;
constexpr uint8_t lineB = 6;
constexpr uint8_t lineC = 7;
#endif

Pin key() {
   return { keyPort(), keyPinNumber };
}

bool ok = true;

void result(const char *what, bool pass) {
   basicDebugSerial.println("%s: %s", what, pass ? "ok" : "FAIL");
   ok = ok && pass;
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

// The port number in AFIO_EXTICR(x) of line.
uint32_t extiPortOfLine(uint8_t line) {
#if defined(GPIO_EXTI_V30X)
   return (AFIO->EXTICR[line >> 2] >> ((line & 0x3U) * 4U)) & 0xFU;
#else
   return (AFIO->EXTICR >> (line * 2U)) & 0x3U;
#endif
}

#if defined(GPIO_EXTI_V30X)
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
   bool pass = true;
   pass &= remapRoundTrip(hw::Afio::remapSpi1, AFIO_PCFR1_SPI1_REMAP);
#if defined(AFIO_PCFR1_SPI3_REMAP)
   pass &= remapRoundTrip(hw::Afio::remapSpi3, AFIO_PCFR1_SPI3_REMAP);
#endif
   pass &= remapRoundTrip(hw::Afio::remapI2c1, AFIO_PCFR1_I2C1_REMAP);
   // USART1 is the debug serial port: send all bytes before its pins move.
   basicDebugSerial.flush();
   pass &= remapRoundTrip(hw::Afio::remapUsart1, AFIO_PCFR1_USART1_REMAP);
   pass &= remapRoundTrip(hw::Afio::remapUsart2, AFIO_PCFR1_USART2_REMAP);

   const uint32_t usart3Base = pcfr1 & ~AFIO_PCFR1_USART3_REMAP;
   hw::Afio::remapUsart3(hw::Afio::Usart3Remap::Full);
   pass &= AFIO->PCFR1 == (usart3Base | AFIO_PCFR1_USART3_REMAP);
   hw::Afio::remapUsart3(hw::Afio::Usart3Remap::Partial);
   pass &= AFIO->PCFR1 == (usart3Base | (1ul << 4));
   hw::Afio::remapUsart3(hw::Afio::Usart3Remap::None);
   pass &= AFIO->PCFR1 == usart3Base;

   hw::Afio::setSwjConfig(hw::Afio::SwjConfig::SwdOnly);
   pass &= (AFIO->PCFR1 & AFIO_PCFR1_SWJ_CFG) == 0;

   // Put the remap bits of the start value back, then compare.
   hw::Afio::setRemap(~AFIO_PCFR1_SWJ_CFG, pcfr1);
   return pass && AFIO->PCFR1 == (pcfr1 & ~AFIO_PCFR1_SWJ_CFG) && AFIO->PCFR2 == pcfr2;
}
#else
// The USART1 field takes three pin sets that exist on all CH32V00X chips and
// do not use PD1 (SWIO). On CH32V003 they set and clear both bits of the
// field. On CH32V002 and CH32V006 they cover bits 6 and 7 of bits 9:6.
// No other bit changes. At the end, the debug serial pins PC0/PC1 are back.
bool checkAfio() {
   const uint32_t pcfr1 = AFIO->PCFR1;
   const uint32_t others = pcfr1 & ~hw::Afio::usart1RemapMask;
   bool pass = (pcfr1 & hw::Afio::usart1RemapMask) == static_cast<uint32_t>(hw::Afio::Usart1Remap::TxPC0RxPC1);
   // USART1 is the debug serial port: send all bytes before its pins move.
   basicDebugSerial.flush();
   for(auto remap : { hw::Afio::Usart1Remap::Default, hw::Afio::Usart1Remap::TxPD6RxPD5, hw::Afio::Usart1Remap::TxPC0RxPC1 }) {
      hw::Afio::remapUsart1(remap);
      pass &= AFIO->PCFR1 == (others | static_cast<uint32_t>(remap));
   }

   hw::Afio::setSwjConfig(hw::Afio::SwjConfig::SwdOnly);
   pass &= (AFIO->PCFR1 & (7ul << 24)) == 0; // SWCFG
   return pass && AFIO->PCFR1 == (pcfr1 & ~(7ul << 24));
}
#endif

bool checkExtiRegisters() {
   bool pass = true;
   Exti::setPortForExtiLine(registerLine, Exti::Port::D);
   pass &= extiPortOfLine(registerLine) == 3;
   Exti::setPortForExtiLine(registerLine, Exti::Port::A);
   pass &= extiPortOfLine(registerLine) == 0;

   for(auto edge : { Exti::TriggerEdge::Rising, Exti::TriggerEdge::Falling, Exti::TriggerEdge::Both, Exti::TriggerEdge::Disabled }) {
      Exti::setTriggerEdgeForLine(registerLine, edge);
      pass &= Exti::getTriggerEdgeForLine(registerLine) == edge;
   }

   Exti::enableInterrupt(registerLine);
   pass &= !Exti::isInterruptMasked(registerLine);
   Exti::disableInterrupt(registerLine);
   pass &= Exti::isInterruptMasked(registerLine);
   return pass;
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
   bool pass = true;
   // The lines go to ports C, D and A. The pins need not exist: a software
   // interrupt does not read the pin.
   pass &= connect(lineA, GPIOC, hits[0]);
   pass &= connect(lineB, GPIOD, hits[1]);
   pass &= connect(lineC, GPIOA, hits[2]);
   // Same line number on another port: refused.
   pass &= !GpioInterrupt::connectHandler(&countHit, nullptr, GPIOD, lineA, Exti::TriggerEdge::Rising);
   pass &= extiPortOfLine(lineA) == 2 && extiPortOfLine(lineB) == 3 && extiPortOfLine(lineC) == 0;

   trigger(1ul << lineA);
   pass &= hits[0] == 1 && hits[1] == 0 && hits[2] == 0 && !Exti::isInterruptPending(lineA);
   trigger(1ul << lineB);
   pass &= hits[0] == 1 && hits[1] == 1 && hits[2] == 0;
   trigger((1ul << lineB) | (1ul << lineC));
   pass &= hits[0] == 1 && hits[1] == 2 && hits[2] == 1;

   // After the disconnect, a software interrupt does not call the handler.
   pass &= GpioInterrupt::disconnectHandler(GPIOC, lineA);
   pass &= GpioInterrupt::disconnectHandler(GPIOD, lineB);
   pass &= GpioInterrupt::disconnectHandler(GPIOA, lineC);
   trigger((1ul << lineA) | (1ul << lineB) | (1ul << lineC));
   pass &= hits[0] == 1 && hits[1] == 2 && hits[2] == 1;
   for(uint8_t line : { lineA, lineB, lineC }) {
      Exti::clearInterruptPending(line);
   }
   EXTI->SWIEVR = 0;
   return pass;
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
#if !defined(GPIO_EXTI_V30X)
   useUsart1PinsPC0PC1(); // frees PD5 for LED2
#endif
   basicDebugSerial.initialize();
   basicDebugSerial.println("Gpio example " VERSION_STRING);

   for(Pin led : { led1(), led2() }) {
      led.configure(Pin::Mode::Output, Pin::OutputType::PushPull, Pin::Pull::None, Pin::Speed::VeryHigh);
   }
   key().configure(Pin::Mode::Input, Pin::OutputType::PushPull, Pin::Pull::Up);

   // Run all checks: the order is fixed, and a failed check does not skip the others.
   result("Afio remap and debug port", checkAfio());
   result("Exti registers", checkExtiRegisters());
   result("GpioInterrupt with software interrupts", checkInterruptPath());
   basicDebugSerial.println(ok ? "PASS" : "FAIL");
   if(!ok) {
      fail();
   }
   led1().set();
   led2().set();
   delaymS(500);
   led1().clear();
   led2().clear();
   delaymS(500);

   if(!GpioInterrupt::connectHandler(&onKey, nullptr, keyPort(), keyPinNumber, Exti::TriggerEdge::Both)) {
      basicDebugSerial.println("key handler: FAIL");
      fail();
   }
   basicDebugSerial.println("Press the key");
   while(true) {
      asm volatile("wfi");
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
   // Port A, C and D for the EXTI routing and the pins, AFIO, USART1.
   RCC->APB2PCENR |= RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN;
#if defined(RCC_IOPBEN)
   RCC->APB2PCENR |= RCC_IOPBEN; // the LED and the key on CH32V307, the key on CH32V208
#endif
}
