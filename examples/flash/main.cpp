#include <delaybusywait.h>
#include <peripherals/Flash.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>

#include "DebugSerial.h"
#include "Version.h"
#include <utils/Timekeeping.h>
#include <wch_device.h>

extern "C" void USART1_IRQHandler(void) {
   debugSerial.handleInterrupt();
}

// Define a safe area in flash to write to.
#if defined(CH32V20x_D8W) || defined(CH32V20x_D8) || defined(CH32V20x_D6)
// CH32V208 has 128KB of flash.
// Let's use an address near the end of the 128KB flash.
// Flash start: 0x08000000. 128KB = 0x20000.
// We'll use 0x0801F000.
// Note: Each page is 256 bytes.
void *const FLASH_TARGET_ADDRESS = reinterpret_cast<void *>(0x0801F000);
#else
// CH32V003 has 16KB of flash.
// Let's use an address near the end of the 16KB flash.
// Flash start: 0x08000000. 16KB = 0x4000.
// We'll use 0x08003F00 (last few pages).
// Note: Each page is 64 bytes. 0x08003FC0 is the last page.
void *const FLASH_TARGET_ADDRESS = reinterpret_cast<void *>(0x08003F00);
#endif

int main() {
   debugSerial.initialize();
   debugSerial.println("Flash Write Example " VERSION_STRING
                       " (GCC " STR(__GNUC__) "." STR(__GNUC_MINOR__) "." STR(__GNUC_PATCHLEVEL__) ")");
   debugSerial.println("System clock: %u Hz", SystemCoreClock);

   hw::GpioPin led(GPIOD, 4);
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);

   debugSerial.println("Reading target flash address: %p", FLASH_TARGET_ADDRESS);
   uint32_t current_val = *static_cast<volatile uint32_t *>(FLASH_TARGET_ADDRESS);
   debugSerial.println("Current value: 0x%08X", current_val);

   debugSerial.println("Preparing to write to flash...");

   uint8_t data_to_write[] = { 0xDE, 0xAD, 0xBE, 0xEF, 0xCA, 0xFE, 0xBA, 0xBE,
                               0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0 };

   {
      Flash::writable_section unlock;
      debugSerial.println("Erasing page at %p...", FLASH_TARGET_ADDRESS);
      Flash::erase_page(FLASH_TARGET_ADDRESS);

      debugSerial.println("Writing data...");
      if(Flash::write_buffer(FLASH_TARGET_ADDRESS, std::span(data_to_write))) {
         debugSerial.println("Write successful!");
      } else {
         debugSerial.println("Write failed (alignment issue?)");
      }
   }

   debugSerial.println("Verifying write...");
   bool mismatch = false;
   uint8_t *flash_ptr = static_cast<uint8_t *>(FLASH_TARGET_ADDRESS);
   for(size_t i = 0; i < sizeof(data_to_write); ++i) {
      if(flash_ptr[i] != data_to_write[i]) {
         debugSerial.println("Mismatch at offset %d: expected 0x%02X, found 0x%02X", i, data_to_write[i], flash_ptr[i]);
         mismatch = true;
      }
   }

   if(!mismatch) {
      debugSerial.println("Verification PASSED!");
   } else {
      debugSerial.println("Verification FAILED!");
   }

   while(true) {
      led.toggle();
      delaymS(mismatch ? 100 : 500); // Blink fast if failed, slow if passed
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
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN);
}
