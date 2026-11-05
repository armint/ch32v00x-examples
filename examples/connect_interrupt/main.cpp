#include <wch_device.h>

#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>

#include "DebugSerial.h"
#include "Version.h"
#include "utils/Interrupt.h"
#include <utils/Timekeeping.h>

int main() {
   debugSerial.initialize();
   Interrupt::connectMemberHandler<SerialWritable, &SerialWritable::handleInterrupt>(USART1_IRQn, debugSerial);
   debugSerial.println("Connect Interrupt Example " VERSION_STRING
                       " (GCC " STR(__GNUC__) "." STR(__GNUC_MINOR__) "." STR(__GNUC_PATCHLEVEL__) ")");
   debugSerial.println("System clock: %u Hz", SystemCoreClock);

   hw::GpioPin led(GPIOD, 4);
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::VeryHigh);
   while(true) {
      led.toggle();
      delaymS(1000);
      debugSerial.println("Connect interrupt example");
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