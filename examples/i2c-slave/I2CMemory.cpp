
#include "I2CMemory.h"

I2CMemory::I2CMemory(const I2c &i2c)
   : i2c(i2c) {
}

void I2CMemory::handleEvent() {
   if(i2c.addressMatched()) {
      (void)i2c.getStatus2();
      haveMemoryAddress = false;
      i2c.enableAck();
   }

   if(i2c.rxNotEmpty()) {
      uint8_t data = i2c.getData();
      if(!haveMemoryAddress) {
         address = data;
         haveMemoryAddress = true;
      } else {
         buffer[address] = data;
         address++;
      }
   }

   if(i2c.txEmpty()) {
      if(i2c.isTransmitter()) {
         i2c.setData(buffer[address]);
         address++;
      }
   }

   if(i2c.stopDetected()) {
      i2c.clearStopFlag();
   }
}
