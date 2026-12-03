// Hardware test of the Flash driver on CH32V307 (YD-CH32V307VCT6 board). The result goes to
// USART1 (PA9, 115200 baud) and the LED on PB4: slow blink for PASS, fast blink for FAIL.
//
// Two pages at the end of the 256 KB code area are used. The image must stay below them.
// - The log page holds 128 half-word slots, as the settings page of the firmware. Each start
//   programs the next slot with program_halfword(): slot i holds i + 1. When the page is full
//   or does not hold a log, the example erases it first.
// - The page test page is erased each start and programmed with write_buffer(). The pattern
//   holds the number of the start.
//
// Each start first checks the values of the previous start, then the erase, the programming
// and the read-back. Press RESET (or switch the power off and on) to run the check after a reset.
// The first start after a new image shows "no log yet": that is not a failure.
//
// Above 120 MHz, each flash operation halves the USART clock (docs/flash.md of ch32v00x-system).
// Thus the example calls basicDebugSerial.flush() before an operation: no byte is on the line then.
#include <delaybusywait.h>
#include <peripherals/Flash.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#include <array>

#include "BasicDebugSerial.h"
#include "Version.h"

namespace {
// RM 32.5.4 and 32.5.7: an erased half-word reads 0xE339, not 0xFFFF.
constexpr uint16_t erasedHalfword = 0xE339;
constexpr std::size_t pageBytes = 256;
constexpr std::size_t slotCount = pageBytes / sizeof(uint16_t);
constexpr std::size_t wordCount = pageBytes / sizeof(uint32_t);

// Program and erase addresses are in the 0x08000000 range (not the alias at 0).
auto *const logPage = reinterpret_cast<volatile uint16_t *>(0x0803FF00);
auto *const testPage = reinterpret_cast<volatile uint32_t *>(0x0803FE00);

bool ok = true;

void result(const char *what, bool pass) {
   basicDebugSerial.println("%s: %s", what, pass ? "ok" : "FAIL");
   ok = ok && pass;
}

uint32_t patternWord(uint32_t start, std::size_t i) {
   return 0x5A000000u | ((start & 0xFFFFu) << 8) | static_cast<uint32_t>(i);
}

// The number of programmed slots of a valid log, or -1 when the page is not a log.
int readLog() {
   std::size_t count = 0;
   while(count < slotCount && logPage[count] != erasedHalfword) {
      if(logPage[count] != count + 1) {
         return -1;
      }
      ++count;
   }
   for(std::size_t i = count; i < slotCount; ++i) {
      if(logPage[i] != erasedHalfword) {
         return -1;
      }
   }
   return static_cast<int>(count);
}

bool testPageHolds(uint32_t start) {
   for(std::size_t i = 0; i < wordCount; ++i) {
      if(testPage[i] != patternWord(start, i)) {
         basicDebugSerial.println("  word %u: 0x%08X, expected 0x%08X", i, testPage[i], patternWord(start, i));
         return false;
      }
   }
   return true;
}

bool isErased(const volatile uint16_t *page) {
   for(std::size_t i = 0; i < slotCount; ++i) {
      if(page[i] != erasedHalfword) {
         basicDebugSerial.println("  half-word %u after erase: 0x%04X", i, page[i]);
         return false;
      }
   }
   return true;
}

void eraseLog() {
   basicDebugSerial.flush();
   {
      Flash::writable_section unlock;
      Flash::erase_page(const_cast<uint16_t *>(logPage));
   }
   basicDebugSerial.println("Log page erased, first half-word reads 0x%04X", logPage[0]);
   result("erase of the log page", isErased(logPage));
}
} // namespace

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("Flash example " VERSION_STRING);
   basicDebugSerial.println("SystemCoreClock: %u Hz", SystemCoreClock);

   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);

   // 1. The values of the previous start, after the reset.
   int count = readLog();
   if(count <= 0) {
      basicDebugSerial.println("After reset: no log yet (first start, or the page holds other data)");
   } else {
      basicDebugSerial.println("After reset: the log holds %d slots", count);
      result("log after reset", true);
      result("page test pattern after reset", testPageHolds(static_cast<uint32_t>(count)));
   }

   // 2. Erase the log page when it is full or holds no log.
   if(count < 0 || count == static_cast<int>(slotCount)) {
      eraseLog();
      count = 0;
   }

   // 3. One half-word in standard mode.
   const auto slot = static_cast<std::size_t>(count);
   const auto start = static_cast<uint16_t>(count + 1);
   bool programmed;
   basicDebugSerial.flush();
   {
      Flash::writable_section unlock;
      programmed = Flash::program_halfword(const_cast<uint16_t *>(&logPage[slot]), start);
   }
   basicDebugSerial.println("Slot %u programmed with %u, reads %u", slot, start, logPage[slot]);
   result("program_halfword", programmed && logPage[slot] == start);
   result("log after program", readLog() == count + 1);

   // 4. Erase and program a full page in fast mode.
   std::array<uint32_t, wordCount> words{};
   for(std::size_t i = 0; i < wordCount; ++i) {
      words[i] = patternWord(start, i);
   }
   bool written;
   bool erased;
   basicDebugSerial.flush();
   {
      Flash::writable_section unlock;
      Flash::erase_page(const_cast<uint32_t *>(testPage));
      erased = isErased(reinterpret_cast<const volatile uint16_t *>(testPage));
      written = Flash::write_buffer(const_cast<uint32_t *>(testPage),
                                    hw::span<uint8_t>(reinterpret_cast<uint8_t *>(words.data()), pageBytes));
   }
   result("erase_page", erased);
   result("write_buffer", written && testPageHolds(start));

   // 5. The driver halves HCLK during an operation and must set it back.
   result("HCLK prescaler back to SYSCLK / 1", (RCC->CFGR0 & RCC_CFGR0_HPRE_MASK) == 0);

   basicDebugSerial.println(ok ? "PASS" : "FAIL");
   basicDebugSerial.println("Press RESET to check the values after a reset (start %u).", start);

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
   // USART1 on PA9/PA10, LED on PB4
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_AFIOEN | RCC_USART1EN);
}
