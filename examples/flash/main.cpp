// Hardware test of the Flash driver. The result goes to the debug serial port and the LED:
// slow blink for PASS, fast blink for FAIL.
//
// Two pages at the end of the code area are used. The image must stay below them.
// - The log page holds one half-word slot per start, as a settings page. Each start programs
//   the next slot with program_halfword(): slot i holds i + 1. When the page is full or does
//   not hold a log, the example erases it first. CH32V002 and CH32V006 have no standard
//   (half-word) programming: there, the example does not use the log page and reads the number
//   of the previous start from the test page.
// - The page test page is erased each start and programmed with write_buffer(). The pattern
//   holds the number of the start.
//
// Each start first checks the values of the previous start, then the erase, the programming
// and the read-back. Press RESET (or switch the power off and on) to run the check after a reset.
// The first start after a new image shows "no log yet": that is not a failure.
//
// On CH32V307 above 120 MHz, each flash operation halves the USART clock (docs/flash.md of
// ch32v00x-system). Thus the example calls basicDebugSerial.flush() before an operation: no
// byte is on the line then.
#include <delaybusywait.h>
#include <peripherals/Flash.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

#include <array>

#include "BasicDebugSerial.h"
#include "Version.h"

namespace {
// Program and erase addresses are in the 0x08000000 range (not the alias at 0).
#if defined(CH32V30x_D8C)
// The last two 256-byte pages of the 256 KB code area.
// RM 32.5.4 and 32.5.7: an erased half-word reads 0xE339, not 0xFFFF.
constexpr uint16_t erasedHalfword = 0xE339;
constexpr std::size_t pageBytes = 256;
constexpr uintptr_t logPageAddress = 0x0803FF00;
constexpr uintptr_t testPageAddress = 0x0803FE00;
#elif defined(CH32V20x_D8W)
// The last two 256-byte pages of the 128 KB code area. Same erased value as CH32V30x.
constexpr uint16_t erasedHalfword = 0xE339;
constexpr std::size_t pageBytes = 256;
constexpr uintptr_t logPageAddress = 0x0801FF00;
constexpr uintptr_t testPageAddress = 0x0801FE00;
#else
// The last two 64-byte pages of 16 KB, the smallest code area of the CH32V00x family.
// CH32V00x RM: an erased word reads 0xFF bytes.
constexpr uint16_t erasedHalfword = 0xFFFF;
constexpr std::size_t pageBytes = 64;
constexpr uintptr_t logPageAddress = 0x08003FC0;
constexpr uintptr_t testPageAddress = 0x08003F80;
#endif
constexpr std::size_t slotCount = pageBytes / sizeof(uint16_t);
constexpr std::size_t wordCount = pageBytes / sizeof(uint32_t);

auto *const logPage = reinterpret_cast<volatile uint16_t *>(logPageAddress);
auto *const testPage = reinterpret_cast<volatile uint32_t *>(testPageAddress);

bool ok = true;

void result(const char *what, bool pass) {
   basicDebugSerial.println("%s: %s", what, pass ? "ok" : "FAIL");
   ok = ok && pass;
}

uint32_t patternWord(uint32_t start, std::size_t i) {
   return 0x5A000000u | ((start & 0xFFFFu) << 8) | static_cast<uint32_t>(i);
}

#if defined(FLASH_CTLR_PG)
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
#else
// The number of the previous start from the first word of the test page, or -1 when the page
// does not hold the pattern.
int readStartFromTestPage() {
   const uint32_t first = testPage[0];
   if((first & 0xFF0000FFu) != patternWord(0, 0)) {
      return -1;
   }
   return static_cast<int>((first >> 8) & 0xFFFFu);
}
#endif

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

#if defined(FLASH_CTLR_PG)
void eraseLog() {
   basicDebugSerial.flush();
   {
      Flash::writable_section unlock;
      Flash::erase_page(const_cast<uint16_t *>(logPage));
   }
   basicDebugSerial.println("Log page erased, first half-word reads 0x%04X", logPage[0]);
   result("erase of the log page", isErased(logPage));
}
#endif
} // namespace

int main() {
   basicDebugSerial.initialize();
   basicDebugSerial.println("Flash example " VERSION_STRING);
   basicDebugSerial.println("SystemCoreClock: %u Hz", SystemCoreClock);

#if defined(CH32V30x_D8C)
   hw::GpioPin led(GPIOB, 4); // blue LED of the YD-CH32V307VCT6 board
#else
   hw::GpioPin led(GPIOD, 4);
#endif
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);

   // 1. The values of the previous start, after the reset.
#if defined(FLASH_CTLR_PG)
   int count = readLog();
#else
   int count = readStartFromTestPage();
#endif
   if(count <= 0) {
      basicDebugSerial.println("After reset: no log yet (first start, or the page holds other data)");
   } else {
      basicDebugSerial.println("After reset: previous start %d", count);
      result("page test pattern after reset", testPageHolds(static_cast<uint32_t>(count)));
   }

#if defined(FLASH_CTLR_PG)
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
#else
   const auto start = static_cast<uint16_t>(count < 0 ? 1 : count + 1);
#endif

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

#if defined(CH32V30x_D8C)
   // 5. The driver halves HCLK during an operation and must set it back.
   result("HCLK prescaler back to SYSCLK / 1", (RCC->CFGR0 & RCC_HPRE) == 0);
#endif

   basicDebugSerial.println(ok ? "PASS" : "FAIL");
   basicDebugSerial.println("Press RESET to check the values after a reset (start %u).", start);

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
#if defined(CH32V30x_D8C)
   // SystemInit ran before .data was copied, so read the clock back.
   SystemCoreClockUpdate();
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // USART1 on PA9/PA10, LED on PB4
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPBEN | RCC_AFIOEN | RCC_USART1EN);
#else
   SystemCoreClock = 48000000;
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // USART1 and the LED on PD4
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN);
#endif
}
