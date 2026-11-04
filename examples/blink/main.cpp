#include <utils/delay.h>
#include <peripherals/GpioPin.h>
#include <peripherals/systick.h>
#include <startup-hooks.h>

int main() {
#if defined(CH32V30x_D8C)
   GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   GpioPin led(GPIOD, 4);
#endif
   led.configureOutput(GpioPin::OutputMode::PushPull, GpioPin::OutputSpeed::Output50MHz);
   while(true) {
      led.toggle();
      delaymS(150);
   }
}

void startup_initialize_hardware_early(void) {
   SystemInit();
#if !defined(CH32V30x_D8C)
   SetSysClockTo_48MHz_HSI();
#endif
}

void startup_initialize_hardware() {
#if defined(CH32V30x_D8C)
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   initSysTick(SystemCoreClock / 1000); /* 1ms config */
   RCC->APB2PCENR |= RCC_IOPBEN;
#else
   SystemCoreClock = 48000000;
   initSysTick(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->PB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN);
#endif
}