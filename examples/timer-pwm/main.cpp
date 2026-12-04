// Hardware test of hw::Timer on CH32V307 (YD-CH32V307VCT6 board) and CH32V208. The result goes to
// USART1 (PA9, 115200 baud) and the LED: slow blink for PASS, fast blink for FAIL (PB4 on CH32V307,
// PD4 on CH32V208). CH32V208 has no TIM10: it uses TIM1 (advanced timer) in its place. No wires.
//
// 1. PWM and a compare DMA request. The timer makes PWM (Pwm1, 25 % high) on a pin. A second
//    channel of the same timer is Frozen (no pin). Its compare event is a DMA request that copies
//    the GPIO input register into a buffer, once in each period. The pin must be high in each
//    sample when the sample point is before the PWM compare value, and low when it is after.
//    - Advanced timer: TIM10 CH4 on PC11 (default map, the one-wire pin of the firmware).
//      Sample channel CH1, DMA2 channel 8. Without enableMainOutput() the pin does not follow.
//    - General timer: TIM3 CH1 on PB4 (partial remap, the LED). Sample channel CH4, DMA1 channel 3.
//    On the YD board PC11 is also a microSD line (P3-21). Do not insert a card for this test.
//    - CH32V208: TIM1 CH1 on PA8 (default map). Sample channel CH4, DMA1 channel 4. TIM3 CH1 on
//      PA6 (default map). Sample channel CH4, DMA1 channel 3.
// 2. Update DMA request: four values go into ATRLR of TIM10 (DMA2 channel 11), or of TIM1 (DMA1
//    channel 5) on CH32V208.
// 3. One-pulse mode: the counter of TIM10 (TIM1 on CH32V208) stops itself after one period.
// 4. Counter set and get.
#include <Afio.h>
#include <delaybusywait.h>
#include <peripherals/Dma.h>
#include <peripherals/GpioPin.h>
#include <peripherals/Rcc.h>
#include <peripherals/Timer.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#include "BasicDebugSerial.h"
#include "Version.h"

namespace {
using Ch = hw::Timer::Channel;

#if defined(CH32V20x_D8W)
TIM_TypeDef *const advancedTimer = TIM1;
DMA_TypeDef *const updateDma = DMA1;
constexpr uint8_t updateDmaChannel = 5; // TIM1 UP
constexpr const char *advancedName = "TIM1";
#else
TIM_TypeDef *const advancedTimer = TIM10;
DMA_TypeDef *const updateDma = DMA2;
constexpr uint8_t updateDmaChannel = 11; // TIM10 UP
constexpr const char *advancedName = "TIM10";
#endif

bool ok = true;

constexpr uint32_t timeoutTicks = 50;     // ms
constexpr uint16_t ticksPerPeriod = 1000; // 1 MHz timer tick: 1 kHz PWM
constexpr uint16_t pwmCompare = 250;      // high for CNT < 250
constexpr uint16_t samples = 8;
alignas(4) uint32_t sampleBuffer[samples];

void result(const char *what, bool pass) {
   basicDebugSerial.println("%s: %s", what, pass ? "ok" : "FAIL");
   ok = ok && pass;
}

// True when the transfer complete flag is set before the timeout.
bool waitForTransferComplete(const Dma::Channel &channel) {
   const auto start = getUptimeTicks();
   while(!channel.isTransferCompleteInterruptFlagSet()) {
      if(getUptimeTicks() - start > timeoutTicks) {
         return false;
      }
   }
   return true;
}

// 1 MHz tick from the timer clock. APB1 and APB2 are not divided after SystemInit().
void configureTimeBase(const hw::Timer &timer) {
   timer.disableCounter();
   timer.setPrescaler(static_cast<uint16_t>(SystemCoreClock / 1000000 - 1));
   timer.setAutoReload(ticksPerPeriod - 1);
   timer.setAutoReloadPreload(true);
   timer.setCounter(0);
}

struct PwmSetup {
   const char *name;
   TIM_TypeDef *timer;
   Ch out;
   Ch sample;
   GPIO_TypeDef *port;
   uint8_t pin;
   DMA_TypeDef *dma;
   uint8_t dmaChannel;
   bool advanced;
};

// Samples the pin at the compare event of the sample channel, once per period. True when all
// samples have the expected level.
bool samplePin(const PwmSetup &setup, uint16_t samplePoint, bool expectHigh, const char *what) {
   const hw::Timer t(setup.timer);
   t.disableCounter();
   t.setCompare(setup.sample, samplePoint);
   t.setCounter(0);
   t.generateUpdate(); // load the preloaded compare values
   t.clearAllStatusFlags();

   const Dma::Channel dma(setup.dma, setup.dmaChannel);
   dma.disable();
   dma.clearGlobalInterruptFlag();
   for(auto &s : sampleBuffer) {
      s = expectHigh ? 0 : 0xFFFFFFFF;
   }
   dma.configure(const_cast<uint32_t *>(&setup.port->INDR), sampleBuffer, Dma::DataSize::Size32Bits,
                 Dma::DataSize::Size32Bits, Dma::Direction::PeripheralToMemory, true, false);
   dma.setTransferCount(samples);
   dma.enable();
   t.enableCcDma(setup.sample);
   t.enableCounter();

   const bool complete = waitForTransferComplete(dma);
   t.disableCounter();
   t.disableCcDma(setup.sample);
   dma.disable();

   bool levels = true;
   for(const auto s : sampleBuffer) {
      levels = levels && (((s >> setup.pin) & 1u) != 0) == expectHigh;
   }
   basicDebugSerial.println("  %s: transfer %s, count %u, first sample 0x%04x", what, complete ? "complete" : "TIMEOUT",
                            static_cast<unsigned>(dma.getDataCount()), static_cast<unsigned>(sampleBuffer[0] & 0xFFFF));
   result(what, complete && dma.getDataCount() == 0 && levels && !dma.isTransferErrorInterruptFlagSet());
   dma.clearGlobalInterruptFlag();
   return levels;
}

void checkPwm(const PwmSetup &setup) {
   basicDebugSerial.println("%s:", setup.name);
   const hw::Timer t(setup.timer);
   configureTimeBase(t);
   t.setOcMode(setup.out, hw::Timer::OcMode::Pwm1);
   t.enableOcPreload(setup.out);
   t.setCompare(setup.out, pwmCompare);
   t.setCaptureComparePolarity(setup.out, hw::Timer::Polarity::High);
   t.enableChannel(setup.out);
   // Frozen: the compare sets the flag and the DMA request, the channel drives no pin.
   t.setOcMode(setup.sample, hw::Timer::OcMode::Frozen);
   t.enableOcPreload(setup.sample);
   if(setup.advanced) {
      t.enableMainOutput();
   }
   samplePin(setup, pwmCompare / 2, true, "  sample before the PWM compare: pin high");
   samplePin(setup, (pwmCompare + ticksPerPeriod) / 2, false, "  sample after the PWM compare: pin low");
}

constexpr uint16_t reloadValues[] = { 501, 502, 503, 504 };

void checkUpdateDma() {
   basicDebugSerial.println("%s update on DMA%d channel %u, memory to ATRLR:", advancedName, updateDma == DMA1 ? 1 : 2,
                            static_cast<unsigned>(updateDmaChannel));
   const hw::Timer t(advancedTimer);
   configureTimeBase(t);
   t.setAutoReloadPreload(false);
   t.setPrescaler(0);
   t.generateUpdate();
   t.clearAllStatusFlags();

   const Dma::Channel dma(updateDma, updateDmaChannel);
   dma.disable();
   dma.clearGlobalInterruptFlag();
   dma.configure(const_cast<uint16_t *>(&advancedTimer->ATRLR), const_cast<uint16_t *>(reloadValues),
                 Dma::DataSize::Size16Bits, Dma::DataSize::Size16Bits, Dma::Direction::MemoryToPeripheral, true, false);
   dma.setTransferCount(4);
   dma.enable();
   // Set the request after generateUpdate(), so that only the counter overflows count.
   t.enableUpdateDma();
   t.enableCounter();

   result("  transfer complete flag", waitForTransferComplete(dma));
   t.disableCounter();
   t.disableUpdateDma();
   result("  count is 0", dma.getDataCount() == 0);
   result("  ATRLR holds the last value", t.getAutoReload() == reloadValues[3]);
   dma.clearGlobalInterruptFlag();
   dma.disable();
}

void checkOnePulseAndCounter() {
   basicDebugSerial.println("%s one-pulse mode and counter:", advancedName);
   const hw::Timer t(advancedTimer);
   configureTimeBase(t);
   t.generateUpdate();
   t.setCounter(1234 % ticksPerPeriod);
   result("  getCounter() returns the setCounter() value", t.getCounter() == 1234 % ticksPerPeriod);

   t.setCounter(0);
   t.clearAllStatusFlags();
   t.setOnePulseMode(true);
   t.enableCounter();
   result("  counter runs after enableCounter()", t.isCounterEnabled());
   delaymS(3); // three periods
   result("  counter stopped itself after one period", !t.isCounterEnabled());
   result("  update flag is set", t.isUpdateFlag());
   const uint32_t stoppedAt = t.getCounter();
   delaymS(1);
   result("  counter does not move", t.getCounter() == stoppedAt);
   t.clearUpdateFlag();
   result("  clearUpdateFlag() clears the flag", !t.isUpdateFlag());
   t.setOnePulseMode(false);
}
} // namespace

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("Timer PWM example " VERSION_STRING);

   const auto alternate = [](hw::GpioPin pin) {
      pin.configure(hw::GpioPin::Mode::Alternate, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None,
                    hw::GpioPin::Speed::VeryHigh);
   };
#if defined(CH32V20x_D8W)
   hw::GpioPin led(GPIOD, 4);
   alternate({ GPIOA, 8 }); // TIM1 CH1
   alternate({ GPIOA, 6 }); // TIM3 CH1

   checkPwm({ "TIM1 (advanced) CH1 PWM on PA8, CH4 compare on DMA1 channel 4", TIM1, Ch::Ch1, Ch::Ch4, GPIOA, 8, DMA1, 4, true });
   checkPwm({ "TIM3 (general) CH1 PWM on PA6, CH4 compare on DMA1 channel 3", TIM3, Ch::Ch1, Ch::Ch4, GPIOA, 6, DMA1, 3, false });
#else
   hw::GpioPin led(GPIOB, 4); // TIM3 CH1 after the partial remap, blue LED of the board
   alternate({ GPIOC, 11 });  // TIM10 CH4
   alternate(led);
   hw::Afio::remapTim3(hw::Afio::Tim3Remap::Partial);

   checkPwm({ "TIM10 (advanced) CH4 PWM on PC11, CH1 compare on DMA2 channel 8", TIM10, Ch::Ch4, Ch::Ch1, GPIOC, 11, DMA2, 8, true });
   checkPwm({ "TIM3 (general) CH1 PWM on PB4, CH4 compare on DMA1 channel 3", TIM3, Ch::Ch1, Ch::Ch4, GPIOB, 4, DMA1, 3, false });
#endif
   checkUpdateDma();
   checkOnePulseAndCounter();

   basicDebugSerial.println(ok ? "PASS" : "FAIL");

   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);
   while(true) {
      led.toggle();
      delaymS(ok ? 500 : 100);
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
}

void os_startup_initialize_hardware() {
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   Rcc::enableGPIOAClock();
   Rcc::enableGPIOBClock();
   Rcc::enableGPIOCClock();
   Rcc::enableAFIOClock();
   Rcc::enableUSART1Clock();
   Rcc::enableDMA1Clock();
   Rcc::enableTIM3Clock();
#if defined(CH32V20x_D8W)
   RCC->APB2PCENR |= RCC_IOPDEN; // Rcc has no enableGPIODClock() on CH32V20X
   Rcc::enableTIM1Clock();
#else
   Rcc::enableDMA2Clock();
   RCC->APB2PCENR |= RCC_TIM10EN; // Rcc has no enableTIM10Clock() yet
#endif
}
