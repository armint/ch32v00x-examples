#include <peripherals/GpioPin.h>
#include <peripherals/Timer.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

int main() {
   hw::GpioPin led1(GPIOD, 4);
   led1.configure(hw::GpioPin::Mode::Alternate, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None,
                  hw::GpioPin::Speed::VeryHigh);
   hw::GpioPin led2(GPIOD, 5);
   led2.configure(hw::GpioPin::Mode::Alternate, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None,
                  hw::GpioPin::Speed::VeryHigh);
#if defined(CH32V003)
   // Remap TIM2 full
   AFIO->PCFR1 = (AFIO->PCFR1 & ~AFIO_PCFR1_TIM2_REMAP) | AFIO_PCFR1_TIM2_REMAP_PARTIALREMAP1;
#endif

   Timer timer(TIM2);
   timer.disable();
   timer.setPrescaler(48000 - 1);  // 1kHz clock to timer
   timer.setReloadValue(1000 - 1); // Reload every 1000 ticks -> 1 times per second
   timer.setDirection(Timer::Direction::Up);
   timer.setCaptureCompareValue(Timer::OCChannel::Channel3,
                                100); // 100mS on, 900mS off
   timer.disableOutputComparePreload(Timer::OCChannel::Channel3);
   timer.setOutputCompareMode(Timer::OCChannel::Channel3, Timer::OutputCompareMode::PWM1);
   timer.enableCaptureCompare(Timer::OCChannel::Channel3);
   timer.setCaptureComparePolarity(Timer::OCChannel::Channel3, Timer::Polarity::High);

   timer.setCaptureCompareValue(Timer::OCChannel::Channel4,
                                900); // 100mS on, 900mS off
   timer.disableOutputComparePreload(Timer::OCChannel::Channel4);
   timer.setOutputCompareMode(Timer::OCChannel::Channel4, Timer::OutputCompareMode::PWM2);
   timer.enableCaptureCompare(Timer::OCChannel::Channel4);
   timer.setCaptureComparePolarity(Timer::OCChannel::Channel4, Timer::Polarity::High);
   timer.enable();

   while(true) {
      //      led.toggle();
      //      delaymS(150);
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
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN);
   RCC->APB1PCENR |= RCC_TIM2EN;
}