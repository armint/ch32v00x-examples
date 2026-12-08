// Serial echo: serial (Serial) has a 128-byte transmit and a 32-byte receive ring buffer, and the
// USART1 interrupt fills and empties them. The main loop reads each received character, sends it back
// and toggles the LED. When the receive buffer is full, the interrupt drops the new byte.
// Connect a terminal to USART1 at 115200 baud and type.
#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>

#include "Serial.h"
#include "Version.h"
#include <utils/Timekeeping.h>
#include <wch_device.h>

void USART1_IRQHandler(void) {
   serial.handleInterrupt();
}

int main() {
   serial.initialize();
   serial.println("Debug Serial Echo Example " VERSION_STRING
                  " (GCC " STR(__GNUC__) "." STR(__GNUC_MINOR__) "." STR(__GNUC_PATCHLEVEL__) ")");
   serial.println("System clock: %u Hz", SystemCoreClock);
   serial.println("Type something to see it echoed back:");

#if defined(CH32V30x_D8C)
   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   hw::GpioPin led(GPIOD, 4);
#endif
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);

   while(true) {
      if(serial.available()) {
         auto res = serial.read();
         if(res) {
            char c = *res;
            // Echo back
            serial.write(static_cast<uint8_t>(c));

            // Toggle LED on each character
            led.toggle();
         }
      }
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
