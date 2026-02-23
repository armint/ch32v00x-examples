#include <peripherals/GpioPin.h>
#include <peripherals/I2C.h>
#include <peripherals/systick.h>
#include <startup-hooks.h>
#include <wch_device.h>

#include "I2CMemory.h"
#include "utils/delay.h"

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
   GpioPin led(GPIOD, 4);
   led.configureOutput(GpioPin::OutputMode::PushPull, GpioPin::OutputSpeed::Output2MHz);

   GpioPin sda(GPIOC, 1);
   sda.configureOutput(GpioPin::OutputMode::OpenDrain, GpioPin::OutputSpeed::Output10MHz, true);
   GpioPin scl(GPIOC, 2);
   scl.configureOutput(GpioPin::OutputMode::OpenDrain, GpioPin::OutputSpeed::Output10MHz, true);
   I2c i2c(I2C1);

   i2cMemory.emplace(i2c);

   // Configure the i2c
   i2c.setAddress(0x50);
   i2c.setPeripheralFrequency(SystemCoreClock / 1000000); // We do the same as the HAL here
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

void startup_initialize_hardware_early(void) {
   SystemInit();
   SetSysClockTo_48MHz_HSI();
}

void startup_initialize_hardware() {
   SystemCoreClock = 48000000;
   initSysTick(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_AFIOEN | RCC_USART1EN);
   RCC->APB1PCENR |= RCC_I2C1EN;
}