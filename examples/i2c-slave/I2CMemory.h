#pragma once

#include <cstdint>
#include <peripherals/I2C.h>

class I2CMemory {
   const I2c &i2c;
   bool haveMemoryAddress = false;
   volatile uint8_t buffer[256]{};
   uint8_t address = 0;

   public:
   I2CMemory(const I2c &i2c);
   void handleEvent();
};
