// PWM on two LEDs from timer output compare channels, without CPU work in the loop.
// One period is 1 s. The first LED is on for the first 100 ms (PWM1), the
// second LED for the last 100 ms (PWM2).
//
// CH32V307 (YD-CH32V307VCT6 board): the LEDs on PA15 and PB4. No timer has
// both pins, so TIM2 CH1 drives PA15 (partial remap 1) and TIM3 CH1 drives
// PB4 (partial remap).
// Other chips: TIM2 CH3 on PD4 and TIM2 CH4 on PD5.
#include <peripherals/GpioPin.h>
#include <peripherals/Timer.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>
#if defined(CH32V30x_D8C)
#include <Afio.h>
#endif

namespace {
#if defined(CH32V30x_D8C)
// APB1 is not divided, so the timer clock is 144 MHz. Divide by 14400 -> 10 kHz.
constexpr uint16_t prescaler = 14400 - 1;
constexpr uint16_t ticksPerPeriod = 10000;
#else
// 48 MHz timer clock, divide by 48000 -> 1 kHz.
constexpr uint16_t prescaler = 48000 - 1;
constexpr uint16_t ticksPerPeriod = 1000;
#endif

/// Count up with the prescaler above and reload once per period (1 s).
void configureTimeBase(const Timer &timer) {
   timer.disable();
   timer.setPrescaler(prescaler);
   timer.setReloadValue(ticksPerPeriod - 1);
   timer.setDirection(Timer::Direction::Up);
}

/// Drive a channel output with the given PWM mode and compare value.
void configurePwm(const Timer &timer, Timer::OCChannel channel, Timer::OutputCompareMode mode, uint16_t compareValue) {
   timer.setCaptureCompareValue(channel, compareValue);
   timer.disableOutputComparePreload(channel);
   timer.setOutputCompareMode(channel, mode);
   timer.enableCaptureCompare(channel);
   timer.setCaptureComparePolarity(channel, Timer::Polarity::High);
}
} // namespace

int main() {
#if defined(CH32V30x_D8C)
   hw::GpioPin led1(GPIOA, 15);
   hw::GpioPin led2(GPIOB, 4);                         // blue LED
   hw::Afio::remapTim2(hw::Afio::Tim2Remap::Partial1); // TIM2 CH1 on PA15
   hw::Afio::remapTim3(hw::Afio::Tim3Remap::Partial);  // TIM3 CH1 on PB4
   Timer timer1(TIM2);
   Timer timer2(TIM3);
   constexpr Timer::OCChannel led1Channel = Timer::OCChannel::Channel1;
   constexpr Timer::OCChannel led2Channel = Timer::OCChannel::Channel1;
#else
   hw::GpioPin led1(GPIOD, 4);
   hw::GpioPin led2(GPIOD, 5);
#if defined(CH32V003)
   // Remap TIM2 full
   AFIO->PCFR1 = (AFIO->PCFR1 & ~AFIO_PCFR1_TIM2_REMAP) | AFIO_PCFR1_TIM2_REMAP_PARTIALREMAP1;
#endif
   // Both LEDs are on channels of TIM2
   Timer timer1(TIM2);
   Timer timer2(TIM2);
   constexpr Timer::OCChannel led1Channel = Timer::OCChannel::Channel3;
   constexpr Timer::OCChannel led2Channel = Timer::OCChannel::Channel4;
#endif
   led1.configure(hw::GpioPin::Mode::Alternate, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None,
                  hw::GpioPin::Speed::VeryHigh);
   led2.configure(hw::GpioPin::Mode::Alternate, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None,
                  hw::GpioPin::Speed::VeryHigh);

   configureTimeBase(timer1);
   configureTimeBase(timer2); // the same timer again on the chips with one timer: no change
   configurePwm(timer1, led1Channel, Timer::OutputCompareMode::PWM1, ticksPerPeriod / 10); // on for the first 100 ms
   configurePwm(timer2, led2Channel, Timer::OutputCompareMode::PWM2, ticksPerPeriod * 9 / 10); // on for the last 100 ms
   timer1.enable();
   timer2.enable();

   while(true) {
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
   // LEDs on PA15 and PB4
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_AFIOEN);
   RCC->APB1PCENR |= (RCC_TIM2EN | RCC_TIM3EN);
#else
   SystemCoreClock = 48000000;
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN);
   RCC->APB1PCENR |= RCC_TIM2EN;
#endif
}
