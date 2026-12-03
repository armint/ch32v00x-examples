// Hardware test of the Dma driver. The result goes to the debug serial port and the LED (PD4, on
// CH32V307 PB4): slow blink for PASS, fast blink for FAIL.
//
// 1. Memory to memory: 16 words are copied and compared, on DMA1 channel 1. On CH32V307 also on
//    DMA2 channel 1 and DMA2 channels 8, 9 and 11. The flags of DMA2 channels 8 to 11 are in the
//    extend registers.
// 2. Memory to peripheral: a timer update event is the DMA request. Four values go one by one
//    into the auto-reload register ATRLR of TIM2 (DMA1 channel 2) and, on CH32V307, of TIM6 (DMA2
//    channel 3). The transfer count must reach 0 and ATRLR must hold the last value.
#include <delaybusywait.h>
#include <peripherals/Dma.h>
#include <peripherals/GpioPin.h>
#include <peripherals/Rcc.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#include "BasicDebugSerial.h"
#include "Version.h"

namespace {
bool ok = true;

constexpr uint32_t timeoutTicks = 20; // ms
constexpr uint32_t timerUpdateDmaRequest = 1ul << 8; // TIMx_DMAINTENR.UDE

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

constexpr uint16_t words = 16;
alignas(4) uint32_t source[words];
// One guard word after the destination: the copy must not write it.
alignas(4) uint32_t destination[words + 1];

void checkMemoryToMemory(const char *name, DMA_TypeDef *dma, uint8_t channelNumber) {
   basicDebugSerial.println("%s:", name);
   for(uint16_t i = 0; i < words; ++i) {
      source[i] = 0xA5000000u + i * 0x01010101u;
      destination[i] = 0;
   }
   destination[words] = 0xDEADBEEF;

   const Dma::Channel channel(dma, channelNumber);
   channel.disable();
   channel.clearGlobalInterruptFlag();
   // In memory-to-memory mode the "peripheral" address is the source and the "memory" address is the destination.
   channel.configure(source, destination, Dma::DataSize::Size32Bits, Dma::DataSize::Size32Bits, Dma::Direction::PeripheralToMemory, true, true);
   channel.enableMemoryToMemory();
   channel.setPriority(Dma::ChannelPriority::high);
   channel.setTransferCount(words);
   result("  flag is clear before the start", !channel.isTransferCompleteInterruptFlagSet() && !channel.isGlobalInterruptFlagSet());
   channel.enable();

   result("  transfer complete flag", waitForTransferComplete(channel));
   result("  global flag", channel.isGlobalInterruptFlagSet());
   result("  no transfer error", !channel.isTransferErrorInterruptFlagSet());
   result("  count is 0", channel.getDataCount() == 0);
   bool equal = true;
   for(uint16_t i = 0; i < words; ++i) {
      equal = equal && destination[i] == source[i];
   }
   result("  data is equal", equal);
   result("  guard word is unchanged", destination[words] == 0xDEADBEEF);

   channel.clearGlobalInterruptFlag();
   result("  flags clear after clearGlobalInterruptFlag", !channel.isTransferCompleteInterruptFlagSet() && !channel.isGlobalInterruptFlagSet());
   channel.disable();
   channel.disableMemoryToMemory();
}

constexpr uint16_t timerValues[] = { 0x1001, 0x1002, 0x1003, 0x1004 };

void checkMemoryToPeripheral(const char *name, TIM_TypeDef *timer, DMA_TypeDef *dma, uint8_t channelNumber) {
   basicDebugSerial.println("%s:", name);
   timer->CTLR1 = 0;
   timer->PSC = 0;
   timer->ATRLR = 1000; // an update event every 1000 cycles: 7 us at 144 MHz, 21 us at 48 MHz
   timer->SWEVGR = TIM_UG;
   timer->INTFR = 0;

   const Dma::Channel channel(dma, channelNumber);
   channel.disable();
   channel.clearGlobalInterruptFlag();
   channel.configure(const_cast<uint16_t *>(&timer->ATRLR), const_cast<uint16_t *>(timerValues), Dma::DataSize::Size16Bits,
                     Dma::DataSize::Size16Bits, Dma::Direction::MemoryToPeripheral, true, false);
   channel.setTransferCount(4);
   channel.enable();
   // Set the request after the update event of SWEVGR, so that only the 4 counter overflows count.
   timer->DMAINTENR = timerUpdateDmaRequest;
   timer->CTLR1 = TIM_CEN;

   result("  transfer complete flag", waitForTransferComplete(channel));
   timer->CTLR1 = 0;
   timer->DMAINTENR = 0;
   result("  count is 0", channel.getDataCount() == 0);
   result("  ATRLR holds the last value", timer->ATRLR == timerValues[3]);
   result("  no transfer error", !channel.isTransferErrorInterruptFlagSet());
   channel.clearGlobalInterruptFlag();
   channel.disable();
}
} // namespace

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("Dma example " VERSION_STRING);

#if defined(CH32V30x_D8C)
   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   hw::GpioPin led(GPIOD, 4);
#endif
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);

   checkMemoryToMemory("DMA1 channel 1, memory to memory", DMA1, 1);
#if defined(CH32V30x_D8C)
   checkMemoryToMemory("DMA2 channel 1, memory to memory", DMA2, 1);
   checkMemoryToMemory("DMA2 channel 8, memory to memory (extend flags, bit 0)", DMA2, 8);
   checkMemoryToMemory("DMA2 channel 9, memory to memory (extend flags)", DMA2, 9);
   checkMemoryToMemory("DMA2 channel 11, memory to memory (extend flags)", DMA2, 11);
#endif
   checkMemoryToPeripheral("TIM2 update on DMA1 channel 2, memory to peripheral", TIM2, DMA1, 2);
#if defined(CH32V30x_D8C)
   checkMemoryToPeripheral("TIM6 update on DMA2 channel 3, memory to peripheral", TIM6, DMA2, 3);
#endif

   basicDebugSerial.println(ok ? "PASS" : "FAIL");

   while(true) {
      led.toggle();
      delaymS(ok ? 500 : 100);
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
#if !defined(CH32V30x_D8C)
   SetSysClockTo_48MHz_HSI();
#endif
}

void os_startup_initialize_hardware() {
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
#if defined(CH32V30x_D8C)
   // USART1 on PA9/PA10, LED on PB4
   Rcc::enableGPIOAClock();
   Rcc::enableGPIOBClock();
   Rcc::enableAFIOClock();
   Rcc::enableUSART1Clock();
   Rcc::enableDMA1Clock();
   Rcc::enableDMA2Clock();
   RCC->APB1PCENR |= RCC_TIM2EN | RCC_TIM6EN;
#else
   // USART1 (PD5/PD6 on CH32V00x, PA9/PA10 on CH32V208), LED on PD4
   RCC->APB2PCENR |= RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN;
   Rcc::enableDMA1Clock();
   RCC->APB1PCENR |= RCC_TIM2EN;
#endif
}
