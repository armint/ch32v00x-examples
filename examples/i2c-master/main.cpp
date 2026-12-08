// I2C master on I2C1: PC1 (SDA) and PC2 (SCL), 100 kHz. SDA and SCL need external pull-up resistors.
// Once a second, the example writes a counter value to memory address 0x00 of the device 0x50. After
// 10 ms, it writes the memory address again, sends a repeated start and reads one byte. It prints the
// value and "Success!" or "Failure!" on USART1 (115200 baud).
// The helper functions poll the status flags with a timeout. The single-byte read shows the order
// that the hardware needs: clear ACK, clear ADDR, set STOP, then read the byte.
// Use a second board with i2c-slave, or an I2C EEPROM with 1-byte memory addresses (for example 24C02).
// On CH32V208, PC1 and PC2 are not I2C1 pins, so the example does not drive the bus (issue #12).
#include <DebugSerial.h>
#include <delaybusywait.h>
#include <peripherals/GpioPin.h>
#include <peripherals/I2C.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>
#include <wch_device.h>

void i2c_init(I2c &i2c) {
   i2c.configure(100000);
   i2c.enable();
}

bool i2c_start(I2c &i2c) {
   i2c.startCondition();
   uint32_t timeout = 100000;
   while(!i2c.startSent()) {
      if(--timeout == 0)
         return false;
   }
   return true;
}

void i2c_stop(I2c &i2c) {
   i2c.stopCondition();
}

bool i2c_send_address(I2c &i2c, uint8_t address, bool isRead, bool clearAddr = true) {
   i2c.setData(address << 1 | (isRead ? 1 : 0));
   uint32_t timeout = 100000;
   while(!i2c.addressMatched()) {
      if(i2c.acknowledgeFailure()) { // NACK
         i2c.clearErrorFlags();
         i2c_stop(i2c);
         return false;
      }
      if(--timeout == 0)
         return false;
   }
   if(clearAddr)
      (void)i2c.getStatus2(); // Clear ADDR flag
   return true;
}

bool i2c_write_byte(I2c &i2c, uint8_t data) {
   i2c.setData(data);
   uint32_t timeout = 100000;
   while(!i2c.txEmpty()) {
      if(i2c.acknowledgeFailure()) { // NACK
         i2c.clearErrorFlags();
         return false;
      }
      if(--timeout == 0)
         return false;
   }
   return true;
}

uint8_t i2c_read_byte(I2c &i2c, bool ack) {
   if(ack)
      i2c.enableAck();
   else
      i2c.disableAck();

   uint32_t timeout = 100000;
   while(!i2c.rxNotEmpty()) {
      if(--timeout == 0)
         return 0xFF;
   }
   return i2c.getData();
}

int main() {
   debugSerial.initialize();
   debugSerial.println("I2C Master Example");

   hw::GpioPin sda(GPIOC, 1);
   sda.configure(hw::GpioPin::Mode::Alternate, hw::GpioPin::OutputType::OpenDrain, hw::GpioPin::Pull::None, hw::GpioPin::Speed::High);
   hw::GpioPin scl(GPIOC, 2);
   scl.configure(hw::GpioPin::Mode::Alternate, hw::GpioPin::OutputType::OpenDrain, hw::GpioPin::Pull::None, hw::GpioPin::Speed::High);

   I2c i2c(I2C1);
   i2c_init(i2c);

   uint8_t slaveAddr = 0x50;
   uint8_t memAddr = 0x00;
   uint8_t counter = 0;

   while(true) {
      debugSerial.println("Writing %d to slave address 0x%02X at mem address 0x%02X", counter, slaveAddr, memAddr);

      // Write sequence
      if(i2c_start(i2c)) {
         if(i2c_send_address(i2c, slaveAddr, false)) {
            i2c_write_byte(i2c, memAddr);
            i2c_write_byte(i2c, counter);
         }
         i2c_stop(i2c);
      }

      delaymS(10);

      // Read sequence
      uint8_t readValue = 0xFF;
      if(i2c_start(i2c)) {
         if(i2c_send_address(i2c, slaveAddr, false)) {
            i2c_write_byte(i2c, memAddr);

            // Re-start for read
            if(i2c_start(i2c)) {
               if(i2c_send_address(i2c, slaveAddr, true, false)) { // Don't clear ADDR yet
                  i2c.disableAck();                                // Clear ACK before clearing ADDR
                  (void)i2c.getStatus2();                          // Now clear ADDR
                  i2c_stop(i2c);                                   // Generate stop
                  readValue = i2c_read_byte(i2c, false);
               }
            }
         } else {
            i2c_stop(i2c);
         }
      }

      debugSerial.println("Read back: %d", readValue);
      if(readValue == counter) {
         debugSerial.println("Success!");
      } else {
         debugSerial.println("Failure!");
      }

      counter++;
      delaymS(1000);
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

void USART1_IRQHandler(void) {
   debugSerial.handleInterrupt();
}
