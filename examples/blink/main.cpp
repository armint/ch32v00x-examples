#include <utils/delay.h>
#include <peripherals/GpioPin.h>
#include <peripherals/systick.h>
#include <startup-hooks.h>

int main() {
   GpioPin led(GPIOD, 4);
   led.configureOutput(GpioPin::OutputMode::PushPull, GpioPin::OutputSpeed::Output50MHz);
   while(true) {
      led.toggle();
      delaymS(150);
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
   RCC->PB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN);
}