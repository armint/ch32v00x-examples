// Hardware test of hw::Spi on CH32V307 (YD-CH32V307VCT6 board) and CH32V208. SPI2 is the master.
// The slave is SPI3 (remap) on CH32V307 and SPI1 on CH32V208, with the settings of the JTAG fast path of the firmware:
// SCK idles high, sample on the second edge, LSB first, 8-bit frames, software NSS. The result goes to USART1 (PA9,
// 115200 baud) and the LED: slow blink for PASS, fast blink for FAIL (PB4 on CH32V307, PD4 on CH32V208).
//
// CH32V307: add three wires (YD header P3):
//   SCK:  PB13 (P3-45, SPI2 SCK)  -> PC10 (P3-22, SPI3 SCK)
//   MISO: PC11 (P3-21, SPI3 MISO) -> PB14 (P3-44, SPI2 MISO)
//   MOSI: PB15 (P3-43, SPI2 MOSI) -> PC12 (P3-20, SPI3 MOSI)
// PC10 to PC12 are also microSD lines of the board. Do not insert a card.
// CH32V208: add three wires:
//   SCK:  PB13 (SPI2 SCK)  -> PA5 (SPI1 SCK)
//   MISO: PA6 (SPI1 MISO)  -> PB14 (SPI2 MISO)
//   MOSI: PB15 (SPI2 MOSI) -> PA7 (SPI1 MOSI)
//
// 1. Polling: one frame at a time with transfer() on the master, write() and read() on the slave.
// 2. DMA: a block in both directions at three speeds. CH32V307: SPI2 RX/TX on DMA1 channels 4/5,
//    SPI3 RX/TX on DMA2 channels 1/2 (RM tables 11-2 and 11-3). CH32V208: SPI2 RX/TX on DMA1
//    channels 4/5, SPI1 RX/TX on DMA1 channels 2/3.
#include <Afio.h>
#include <delaybusywait.h>
#include <peripherals/Dma.h>
#include <peripherals/GpioPin.h>
#include <peripherals/Rcc.h>
#include <peripherals/Spi.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#include "BasicDebugSerial.h"
#include "Version.h"

#if defined(CH32V20x_D8W)
constexpr uint32_t RCC_SPI2EN_V20X = 0x00004000; // RM CH32V20x: RCC_APB1PCENR bit 14
#endif

namespace {
using hw::Spi;
using Prescaler = Spi::BaudRatePrescaler;

bool ok = true;

constexpr uint32_t timeoutTicks = 50; // ms
constexpr uint16_t blockSize = 64;
uint8_t masterTx[blockSize];
uint8_t masterRx[blockSize];
uint8_t slaveTx[blockSize];
uint8_t slaveRx[blockSize];

#if defined(CH32V20x_D8W)
SPI_TypeDef *const slaveRegisters = SPI1;
DMA_TypeDef *const slaveDma = DMA1;
constexpr uint8_t slaveRxChannel = 2;
constexpr uint8_t slaveTxChannel = 3;
#else
SPI_TypeDef *const slaveRegisters = SPI3;
DMA_TypeDef *const slaveDma = DMA2;
constexpr uint8_t slaveRxChannel = 1;
constexpr uint8_t slaveTxChannel = 2;
#endif

const Spi master(SPI2);
const Spi slave(slaveRegisters);

void result(const char *what, bool pass) {
   basicDebugSerial.println("%s: %s", what, pass ? "ok" : "FAIL");
   ok = ok && pass;
}

void configurePins() {
   using hw::GpioPin;
   const auto out = [](GPIO_TypeDef *port, uint8_t pin) {
      GpioPin(port, pin).configure(GpioPin::Mode::Alternate, GpioPin::OutputType::PushPull, GpioPin::Pull::None,
                                   GpioPin::Speed::VeryHigh);
   };
   // A pull-up on the inputs: a missing wire reads 0xFF, not a random value.
   const auto in = [](GPIO_TypeDef *port, uint8_t pin) {
      GpioPin(port, pin).configure(GpioPin::Mode::Input, GpioPin::OutputType::PushPull, GpioPin::Pull::Up, GpioPin::Speed::VeryHigh);
   };
   out(GPIOB, 13); // SPI2 SCK
   out(GPIOB, 15); // SPI2 MOSI
   in(GPIOB, 14);  // SPI2 MISO
#if defined(CH32V20x_D8W)
   in(GPIOA, 5);  // SPI1 SCK
   in(GPIOA, 7);  // SPI1 MOSI
   out(GPIOA, 6); // SPI1 MISO
#else
   in(GPIOC, 10);  // SPI3 SCK (remap)
   in(GPIOC, 12);  // SPI3 MOSI (remap)
   out(GPIOC, 11); // SPI3 MISO (remap)
   hw::Afio::remapSpi3(true);
#endif
}

// Both SPIs from reset, with the settings of the firmware. The slave ignores its prescaler.
void configureSpis(Prescaler prescaler) {
#if defined(CH32V20x_D8W)
   Rcc::resetSPI1();
#else
   Rcc::resetSPI3();
#endif
   master.disable();
   slave.configure(Prescaler::Div2, Spi::Mode::Slave, Spi::ClockPolarity::High, Spi::ClockPhase::TwoEdge,
                   Spi::DataSize::Bits8, Spi::FirstBit::Lsb, Spi::NssMode::Soft);
   master.configure(prescaler, Spi::Mode::Master, Spi::ClockPolarity::High, Spi::ClockPhase::TwoEdge,
                    Spi::DataSize::Bits8, Spi::FirstBit::Lsb, Spi::NssMode::Soft);
   slave.enable();
   master.enable();
   master.clearOverrun();
   slave.clearOverrun();
}

// Two different patterns. 0x01 and 0x80 show a wrong bit order (LSB first against MSB first).
void fillPatterns() {
   for(uint16_t i = 0; i < blockSize; ++i) {
      masterTx[i] = static_cast<uint8_t>(i * 7 + 1);
      slaveTx[i] = static_cast<uint8_t>(0x80 ^ (i * 13));
      masterRx[i] = 0;
      slaveRx[i] = 0;
   }
}

// Prints the first difference. True when both directions match.
bool compare(const char *what) {
   for(uint16_t i = 0; i < blockSize; ++i) {
      if(masterRx[i] != slaveTx[i] || slaveRx[i] != masterTx[i]) {
         basicDebugSerial.println("  %s: byte %u: master got 0x%02x (sent by slave 0x%02x), slave got 0x%02x (sent by "
                                  "master 0x%02x)",
                                  what, i, masterRx[i], slaveTx[i], slaveRx[i], masterTx[i]);
         return false;
      }
   }
   return true;
}

void checkPolling() {
   basicDebugSerial.println("Polling, SPI2 clock %lu Hz / 64:", static_cast<unsigned long>(master.getClockFrequency()));
   configureSpis(Prescaler::Div64);
   fillPatterns();
   bool frames = true;
   for(uint16_t i = 0; i < blockSize && frames; ++i) {
      // The slave must have its frame in DATAR before the first SCK edge.
      slave.write(slaveTx[i]);
      const auto received = master.transfer(masterTx[i]);
      frames = received.has_value();
      masterRx[i] = static_cast<uint8_t>(received.value_or(0));
      uint32_t loops = Spi::defaultTimeoutLoops;
      while(!slave.isRxNotEmpty() && loops != 0) {
         --loops;
      }
      frames = frames && loops != 0;
      slaveRx[i] = static_cast<uint8_t>(slave.read());
   }
   result("  transfer() returns a frame each time", frames);
   result("  master waitUntilIdle()", master.waitUntilIdle());
   result("  data in both directions", compare("polling"));
   result("  no overrun, no mode fault", !master.isOverrun() && !slave.isOverrun() && !master.isModeFault() && !slave.isModeFault());
}

void startChannel(const Dma::Channel &channel, volatile uint16_t &dataRegister, uint8_t *buffer, Dma::Direction direction) {
   channel.disable();
   channel.clearGlobalInterruptFlag();
   channel.configure(const_cast<uint16_t *>(&dataRegister), buffer, Dma::DataSize::Size8Bits, direction, true, false);
   channel.setTransferCount(blockSize);
   channel.enable();
}

bool waitForTransferComplete(const Dma::Channel &channel) {
   const auto start = getUptimeTicks();
   while(!channel.isTransferCompleteInterruptFlagSet()) {
      if(getUptimeTicks() - start > timeoutTicks) {
         return false;
      }
   }
   return true;
}

void checkDma(Prescaler prescaler, uint32_t divider) {
   basicDebugSerial.println("DMA, SCK %lu Hz (/%lu):", static_cast<unsigned long>(master.getClockFrequency() / divider),
                            static_cast<unsigned long>(divider));
   configureSpis(prescaler);
   fillPatterns();
   const Dma::Channel masterRxDma(DMA1, 4);
   const Dma::Channel masterTxDma(DMA1, 5);
   const Dma::Channel slaveRxDma(slaveDma, slaveRxChannel);
   const Dma::Channel slaveTxDma(slaveDma, slaveTxChannel);

   // Slave first: its TX request loads the first frame at once. The master TX starts the clock.
   startChannel(slaveRxDma, slaveRegisters->DATAR, slaveRx, Dma::Direction::PeripheralToMemory);
   startChannel(slaveTxDma, slaveRegisters->DATAR, slaveTx, Dma::Direction::MemoryToPeripheral);
   slave.enableRxDma();
   slave.enableTxDma();
   startChannel(masterRxDma, SPI2->DATAR, masterRx, Dma::Direction::PeripheralToMemory);
   startChannel(masterTxDma, SPI2->DATAR, masterTx, Dma::Direction::MemoryToPeripheral);
   master.enableRxDma();
   master.enableTxDma();

   const bool masterDone = waitForTransferComplete(masterRxDma);
   const bool slaveDone = waitForTransferComplete(slaveRxDma);
   result("  master RX transfer complete", masterDone);
   result("  slave RX transfer complete", slaveDone);
   result("  data in both directions", compare("DMA"));
   result("  no overrun", !master.isOverrun() && !slave.isOverrun());

   for(const auto &channel : { masterRxDma, masterTxDma, slaveRxDma, slaveTxDma }) {
      channel.disable();
      channel.clearGlobalInterruptFlag();
   }
   // A disabled SPI with TXDMAEN still requests DMA (TXE is set).
   master.disableTxDma();
   master.disableRxDma();
   slave.disableTxDma();
   slave.disableRxDma();
}
} // namespace

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("SPI example " VERSION_STRING);
#if defined(CH32V20x_D8W)
   basicDebugSerial.println("Wires: PB13 to PA5, PA6 to PB14, PB15 to PA7.");
#else
   basicDebugSerial.println(
   "Wires: PB13 (P3-45) to PC10 (P3-22), PC11 (P3-21) to PB14 (P3-44), PB15 (P3-43) to PC12 (P3-20).");
   basicDebugSerial.println("No microSD card in the slot.");
#endif

   configurePins();
   checkPolling();
   checkDma(Prescaler::Div64, 64);
   checkDma(Prescaler::Div16, 16);
   checkDma(Prescaler::Div8, 8);
   master.disable();
   slave.disable();

   basicDebugSerial.println(ok ? "PASS" : "FAIL");

#if defined(CH32V20x_D8W)
   hw::GpioPin led(GPIOD, 4);
#else
   hw::GpioPin led(GPIOB, 4); // blue LED of the board
#endif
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
#if defined(CH32V20x_D8W)
   RCC->APB2PCENR |= RCC_IOPDEN; // Rcc has no enableGPIODClock() on CH32V20X
   Rcc::enableSPI1Clock();
   RCC->APB1PCENR |= RCC_SPI2EN_V20X; // the CH32V20X device header has no SPI2 enable bit
#else
   Rcc::enableDMA2Clock();
   Rcc::enableSPI2Clock();
   Rcc::enableSPI3Clock();
#endif
}
