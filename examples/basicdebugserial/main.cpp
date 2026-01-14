#include <utils/delay.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>

#include "BasicDebugSerial.h"
#include "Version.h"
#include "peripherals/systick.h"
#include "utils/macros.h"


int main() {
   debugSerial.initialize();
   debugSerial.println("Basic Debug Serial Example " VERSION_STRING
                       " (GCC " STR(__GNUC__) "." STR(__GNUC_MINOR__) "." STR(__GNUC_PATCHLEVEL__) ")");
   debugSerial.println("System clock: %u Hz", SystemCoreClock);

   GpioPin led(GPIOD, 4);
   led.configureOutput(GpioPin::OutputMode::PushPull, GpioPin::OutputSpeed::Output50MHz);
   while(true) {
      led.toggle();
      delaymS(2000);
      debugSerial.println("Basic debug serial example");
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