// I2C device on I2C1 with the address 0x50: PC1 (SDA) and PC2 (SCL). I2CMemory is a 256-byte
// memory that the I2C event interrupt operates:
// - The first byte that the master writes is the memory address. The next bytes go into the memory.
// - A read gives the bytes from the current memory address.
// - The memory address increments after each byte and wraps from 255 to 0.
// The error interrupt clears the error flags. The LED on PD4 blinks to show that the program runs.
// The example has no serial output. Connect it to a second board with i2c-master: SDA, SCL and GND,
// with pull-up resistors on SDA and SCL.
// On CH32V208, PC1 and PC2 are not I2C1 pins, so the example does not drive the bus (issue #12).
#include <peripherals/GpioPin.h>
#include <peripherals/I2C.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>
#include <wch_device.h>

#include "I2CMemory.h"
#include <delaybusywait.h>

#include <optional>

std::optional<I2CMemory> i2cMemory;

void I2C1_EV_IRQHandler(void) {
   i2cMemory->handleEvent();
}

void I2C1_ER_IRQHandler(void) {
   // Clear the errors and do nothing for now:
   I2c(I2C1).clearErrorFlags();
}

int main() {
   hw::GpioPin led(GPIOD, 4);
   led.configure(hw::GpioPin::Mode::Output, hw::GpioPin::OutputType::PushPull, hw::GpioPin::Pull::None, hw::GpioPin::Speed::Low);

   hw::GpioPin sda(GPIOC, 1);
   sda.configure(hw::GpioPin::Mode::Alternate, hw::GpioPin::OutputType::OpenDrain, hw::GpioPin::Pull::None, hw::GpioPin::Speed::High);
   hw::GpioPin scl(GPIOC, 2);
   scl.configure(hw::GpioPin::Mode::Alternate, hw::GpioPin::OutputType::OpenDrain, hw::GpioPin::Pull::None, hw::GpioPin::Speed::High);
   I2c i2c(I2C1);

   i2cMemory.emplace(i2c);

   // Configure the i2c
   i2c.setAddress(0x50);
   i2c.configure(100000);
   i2c.enableBufferInterrupt();
   i2c.enableEventInterrupt();
   i2c.enableErrorInterrupt();
   NVIC_EnableIRQ(I2C1_ER_IRQn);
   NVIC_EnableIRQ(I2C1_EV_IRQn);
   i2c.enable();

   while(true) {
      led.toggle();
      delaymS(150);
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
   RCC->APB1PCENR |= RCC_I2C1EN;
}