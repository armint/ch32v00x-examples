// Blocking serial output: basicDebugSerial (BasicDebugSerial) writes each byte to USART1 (115200 baud)
// and waits until the USART accepts it. It uses no interrupt and no buffer, so the program needs no
// USART1 interrupt handler. The CPU waits for the line, so use it for start-up messages and tests.
// The example prints the version and the system clock, then a line every 2 s. The LED toggles at each line.
#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>

#include "BasicDebugSerial.h"
#include "Version.h"
#include <utils/Timekeeping.h>


int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("Basic Debug Serial Example " VERSION_STRING
                            " (GCC " STR(__GNUC__) "." STR(__GNUC_MINOR__) "." STR(__GNUC_PATCHLEVEL__) ")");
   basicDebugSerial.println("System clock: %u Hz", SystemCoreClock);

#if defined(CH32V30x_D8C)
   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   hw::GpioPin led(GPIOD, 4);
#endif
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);
   while(true) {
      led.toggle();
      delaymS(2000);
      basicDebugSerial.println("Basic debug serial example");
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
#if !defined(CH32V30x_D8C)
   SetSysClockTo_48MHz_HSI();
#endif
}

void os_startup_initialize_hardware() {
#if defined(CH32V30x_D8C)
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // USART1 on PA9/PA10, LED on PB4
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_AFIOEN | RCC_USART1EN);
#else
   SystemCoreClock = 48000000;
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN);
#endif
}