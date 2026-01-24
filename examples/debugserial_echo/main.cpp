#include <utils/delay.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>

#include "FullDuplexSerial.h"
#include "Version.h"
#include "peripherals/systick.h"
#include <utils/macros.h>
#include <wch_device.h>

void USART1_IRQHandler(void) {
   fullDuplexSerial.handleInterrupt();
}

int main() {
   fullDuplexSerial.initialize();
   fullDuplexSerial.println("Debug Serial Echo Example " VERSION_STRING
                       " (GCC " STR(__GNUC__) "." STR(__GNUC_MINOR__) "." STR(__GNUC_PATCHLEVEL__) ")");
   fullDuplexSerial.println("System clock: %u Hz", SystemCoreClock);
   fullDuplexSerial.println("Type something to see it echoed back:");

   GpioPin led(GPIOD, 4);
   led.configureOutput(GpioPin::OutputMode::PushPull, GpioPin::OutputSpeed::Output50MHz);

   while(true) {
      if(fullDuplexSerial.available()) {
         auto res = fullDuplexSerial.read();
         if(res) {
            char c = *res;
            // Echo back
            fullDuplexSerial.write(static_cast<uint8_t>(c));
            
            // Toggle LED on each character
            led.toggle();
         }
      }
   }
}

void startup_initialize_hardware_early(void) {
   SystemInit();
   SetSysClockTo_48MHz_HSI();
}

void startup_initialize_hardware() {
   SystemCoreClock = 48000000;
   initSysTick(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN);
}
