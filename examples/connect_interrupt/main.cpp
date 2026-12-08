// Connects a member function to an interrupt at run time. The source has no USART1_IRQHandler()
// function: Interrupt::connectMemberHandler() binds debugSerial.handleInterrupt() to USART1_IRQn.
// Use this when the interrupt handler belongs to a driver object, or when the handler must change at
// run time. The output is the same as in debugserial: a line on USART1 (115200 baud) every 1 s, and
// the LED toggles at each line.
#include <wch_device.h>

#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>

#include "DebugSerial.h"
#include "Version.h"
#include "utils/Interrupt.h"
#include <utils/Timekeeping.h>

int main() {
   debugSerial.initialize();
   Interrupt::connectMemberHandler<SerialWritable, &SerialWritable::handleInterrupt>(USART1_IRQn, debugSerial);
   debugSerial.println("Connect Interrupt Example " VERSION_STRING
                       " (GCC " STR(__GNUC__) "." STR(__GNUC_MINOR__) "." STR(__GNUC_PATCHLEVEL__) ")");
   debugSerial.println("System clock: %u Hz", SystemCoreClock);

#if defined(CH32V30x_D8C)
   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   hw::GpioPin led(GPIOD, 4);
#endif
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);
   while(true) {
      led.toggle();
      delaymS(1000);
      debugSerial.println("Connect interrupt example");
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