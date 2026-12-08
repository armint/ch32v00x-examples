// The smallest program: hw::GpioPin sets the LED pin to a push-pull output, and the main loop toggles it
// every 150 ms with delaymS(). The LED is on PD4, or on PB4 on CH32V307 (YD-CH32V307VCT6 board).
// It also shows the minimum start-up hooks: os_startup_initialize_hardware_early() calls SystemInit(),
// and os_startup_initialize_hardware() starts the 1 ms SysTick tick that delaymS() needs and enables
// the clocks of the GPIO ports.
#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

int main() {
#if defined(CH32V30x_D8C)
   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   hw::GpioPin led(GPIOD, 4);
#endif
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);
   while(true) {
      led.toggle();
      delaymS(150);
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
}

void os_startup_initialize_hardware() {
#if defined(CH32V30x_D8C)
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   RCC->APB2PCENR |= RCC_IOPBEN;
#else
   SystemCoreClock = 48000000;
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->PB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN);
#endif
}