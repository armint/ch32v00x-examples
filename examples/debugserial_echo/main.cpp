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

   hw::GpioPin led(GPIOD, 4);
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
   SetSysClockTo_48MHz_HSI();
}

void os_startup_initialize_hardware() {
   SystemCoreClock = 48000000;
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN);
}
