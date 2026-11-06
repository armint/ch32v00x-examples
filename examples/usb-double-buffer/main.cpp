// Hardware test of the double-buffered OUT endpoint of hw::UsbDevice on CH32V307. The device has one
// bulk OUT endpoint (0x02) with two buffers. The host script doublebuffer.py sends numbered packets while the
// device is slow on purpose, and the device checks every packet. See README.md in this directory.
//
// The chapter 9 code is the minimum for enumeration on Linux (test code only, as in usb-loopback).
// The bulk packets are read in the main loop, with a delay that the host sets: during that delay the
// hardware must accept the next packet into the second buffer.

#include <UsbDevice.h>
#include <delaybusywait.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>
#include <cstdint>

namespace {

constexpr uint16_t VendorId = 0x1209;  // pid.codes
constexpr uint16_t ProductId = 0x0002; // pid.codes test PID, not for products
constexpr uint8_t BulkOut = 0x02;      // IN endpoint 2 cannot open at the same time: its buffer register is buffer 1

// Vendor requests (bmRequestType 0x40 for OUT, 0xC0 for IN)
constexpr uint8_t ReqSetDelay = 0x10;   // wValue: milliseconds that the main loop waits before it reads a packet
constexpr uint8_t ReqResetStats = 0x11; // expected sequence number 0, all counters 0
constexpr uint8_t ReqGetStats = 0x12;   // 16 bytes, little endian: packets, errors, first error packet, first error kind

enum ErrorKind : uint32_t {
   ErrNone = 0,
   ErrSequence = 1, // a packet is missing, repeated or in the wrong order
   ErrSize = 2,     // the size in the packet differs from the size that readOut() gave
   ErrPattern = 3,  // the bytes differ: the packet is mixed with another one
   ErrShort = 4,    // less than the 4 bytes of the header
};

const uint8_t deviceDescriptor[18] = {
   18, 1, 0x00, 0x02, // bcdUSB 2.00
   0x00, 0x00, 0x00,  // class at interface level
   64,                // EP0 packet size
   VendorId & 0xFF, VendorId >> 8, ProductId & 0xFF, ProductId >> 8,
   0x00, 0x01, // bcdDevice 1.00
   1, 2, 3,    // manufacturer, product, serial strings
   1,          // one configuration
};

const uint8_t deviceQualifier[10] = { 10, 6, 0x00, 0x02, 0x00, 0x00, 0x00, 64, 1, 0 };

const char *const strings[] = { nullptr, "ch32v00x-system", "CH32V307 USBHS double buffer test", "0002",
                                "Double-buffered OUT" };
constexpr uint8_t StringCount = sizeof(strings) / sizeof(strings[0]);

hw::UsbDevice usb;

// EP0 control transfer state
uint8_t ctrlData[128];
const uint8_t *ctrlNext = nullptr;
uint16_t ctrlLeft = 0;
bool ctrlZlp = false;
bool ctrlInData = false;
int16_t pendingAddress = -1;
uint8_t configuration = 0;
uint8_t packet[hw::UsbDevice::BulkMaxPacketSize];

// Shared between the interrupt callback and the main loop
volatile uint32_t outEvents = 0; // Out events of the bulk endpoint (the callback counts)
volatile uint32_t delayMs = 0;

// Written by the main loop, read by the callback for ReqGetStats
volatile uint32_t statPackets = 0;
volatile uint32_t statErrors = 0;
volatile uint32_t statFirstErrorPacket = 0;
volatile uint32_t statFirstErrorKind = ErrNone;
volatile uint32_t resetRequested = 0; // counts ReqResetStats: the main loop starts a new run

uint16_t bulkPacketSize() {
   return usb.speed() == hw::UsbDevice::Speed::High ? 512 : 64;
}

uint16_t buildConfiguration(uint8_t type) {
   // type 2: configuration of the current speed; 7: of the other speed.
   bool high = (usb.speed() == hw::UsbDevice::Speed::High) == (type == 2);
   const uint8_t mpsLo = high ? 0x00 : 0x40;
   const uint8_t mpsHi = high ? 0x02 : 0x00;
   const uint8_t d[25] = {
      9, type, 25, 0, 1, 1, 0, 0x80, 50,  // configuration: 1 interface, bus powered, 100 mA
      9, 4, 0, 0, 1, 0xFF, 0x00, 0x00, 4, // interface 0: vendor class, 1 endpoint, string 4
      7, 5, BulkOut, 2, mpsLo, mpsHi, 0,   // bulk OUT
   };
   for(uint16_t i = 0; i < sizeof(d); ++i) {
      ctrlData[i] = d[i];
   }
   return sizeof(d);
}

uint16_t buildString(uint8_t index) {
   if(index == 0) {
      ctrlData[0] = 4;
      ctrlData[1] = 3;
      ctrlData[2] = 0x09; // English (United States)
      ctrlData[3] = 0x04;
      return 4;
   }
   uint16_t len = 2;
   for(const char *c = strings[index]; *c != 0 && len + 2u <= sizeof(ctrlData); ++c) {
      ctrlData[len++] = static_cast<uint8_t>(*c);
      ctrlData[len++] = 0;
   }
   ctrlData[0] = static_cast<uint8_t>(len);
   ctrlData[1] = 3;
   return len;
}

void stallEp0() {
   usb.setStall(0x80, true);
   usb.setStall(0x00, true);
}

void sendNextPacket() {
   uint16_t n = ctrlLeft > hw::UsbDevice::Ep0MaxPacketSize ? hw::UsbDevice::Ep0MaxPacketSize : ctrlLeft;
   (void)usb.startIn(0x80, hw::span<const uint8_t>(ctrlNext, n));
   ctrlNext += n;
   ctrlLeft = static_cast<uint16_t>(ctrlLeft - n);
}

void replyIn(const uint8_t *data, uint16_t size, uint16_t wLength) {
   if(size > wLength) {
      size = wLength;
   }
   ctrlNext = data;
   ctrlLeft = size;
   ctrlZlp = size < wLength && size % hw::UsbDevice::Ep0MaxPacketSize == 0;
   ctrlInData = true;
   sendNextPacket();
}

void statusIn() {
   ctrlInData = false;
   (void)usb.startIn(0x80, {});
}

void openBulk() {
   // Opening an open endpoint again is the SET_INTERFACE case: DATA0, and the packets that wait are dropped.
   (void)usb.openEndpoint(BulkOut, hw::usb::EndpointType::Bulk, bulkPacketSize(), true);
   usb.armOut(BulkOut);
}

void setConfiguration(uint8_t value) {
   usb.closeAllEndpoints();
   configuration = value;
   if(value == 1) {
      openBulk();
   }
}

void putU32(uint8_t *to, uint32_t value) {
   for(uint8_t i = 0; i < 4; ++i) {
      to[i] = static_cast<uint8_t>(value >> (8 * i));
   }
}

// Returns true if the request is handled (vendor requests only).
bool handleVendor(uint8_t requestType, uint8_t request, uint16_t value, uint16_t length) {
   if((requestType & 0x60) != 0x40) {
      return false;
   }
   switch(request) {
   case ReqSetDelay:
      delayMs = value;
      statusIn();
      return true;
   case ReqResetStats:
      resetRequested = resetRequested + 1;
      statusIn();
      return true;
   case ReqGetStats:
      putU32(&ctrlData[0], statPackets);
      putU32(&ctrlData[4], statErrors);
      putU32(&ctrlData[8], statFirstErrorPacket);
      putU32(&ctrlData[12], statFirstErrorKind);
      replyIn(ctrlData, 16, length);
      return true;
   default:
      return false;
   }
}

void handleSetup(const uint8_t *s) {
   uint8_t requestType = s[0];
   uint8_t request = s[1];
   uint16_t value = static_cast<uint16_t>(s[2] | (s[3] << 8));
   uint16_t index = static_cast<uint16_t>(s[4] | (s[5] << 8));
   uint16_t length = static_cast<uint16_t>(s[6] | (s[7] << 8));
   ctrlInData = false;

   if((requestType & 0x60) != 0) { // class or vendor request
      if(!handleVendor(requestType, request, value, length)) {
         stallEp0();
      }
      return;
   }
   switch(request) {
   case 0: // GET_STATUS
      ctrlData[0] = ((requestType & 0x1F) == 2 && usb.isStalled(static_cast<uint8_t>(index))) ? 1 : 0;
      ctrlData[1] = 0;
      replyIn(ctrlData, 2, length);
      return;
   case 1: // CLEAR_FEATURE
   case 3: // SET_FEATURE
      if((requestType & 0x1F) == 2 && value == 0 && (index & 0x0F) != 0) { // ENDPOINT_HALT
         usb.setStall(static_cast<uint8_t>(index), request == 3);
         if(request == 1 && index == BulkOut) {
            usb.armOut(BulkOut);
         }
         statusIn();
         return;
      }
      break;
   case 5: // SET_ADDRESS: write the address after the status stage
      pendingAddress = value & 0x7F;
      statusIn();
      return;
   case 6: { // GET_DESCRIPTOR
      uint8_t type = static_cast<uint8_t>(value >> 8);
      uint8_t i = static_cast<uint8_t>(value);
      if(type == 1) {
         replyIn(deviceDescriptor, sizeof(deviceDescriptor), length);
         return;
      }
      if(type == 2 || type == 7) {
         replyIn(ctrlData, buildConfiguration(type), length);
         return;
      }
      if(type == 3 && i < StringCount) {
         replyIn(ctrlData, buildString(i), length);
         return;
      }
      if(type == 6) {
         replyIn(deviceQualifier, sizeof(deviceQualifier), length);
         return;
      }
      break;
   }
   case 8: // GET_CONFIGURATION
      ctrlData[0] = configuration;
      replyIn(ctrlData, 1, length);
      return;
   case 9: // SET_CONFIGURATION
      if(value <= 1) {
         setConfiguration(static_cast<uint8_t>(value));
         statusIn();
         return;
      }
      break;
   case 10: // GET_INTERFACE
      ctrlData[0] = 0;
      replyIn(ctrlData, 1, length);
      return;
   case 11: // SET_INTERFACE: only alternate setting 0. The reopen resets the endpoint.
      if(value == 0) {
         if(configuration == 1) {
            openBulk();
         }
         statusIn();
         return;
      }
      break;
   default:
      break;
   }
   stallEp0();
}

void onEvent(void *, const hw::usb::Event &event) {
   switch(event.type) {
   case hw::usb::EventType::Reset:
      configuration = 0;
      pendingAddress = -1;
      ctrlInData = false;
      break;
   case hw::usb::EventType::Setup:
      handleSetup(event.setup.data());
      break;
   case hw::usb::EventType::InComplete:
      if(event.endpoint == 0x80) {
         if(ctrlInData) {
            if(ctrlLeft > 0) {
               sendNextPacket();
            } else if(ctrlZlp) {
               ctrlZlp = false;
               sendNextPacket(); // zero-length packet: the reply is shorter than wLength
            } else {
               ctrlInData = false;
               usb.armOut(0x00); // status stage
            }
         } else if(pendingAddress >= 0) {
            usb.setAddress(static_cast<uint8_t>(pendingAddress));
            pendingAddress = -1;
         }
      }
      break;
   case hw::usb::EventType::Out:
      if(event.endpoint == (BulkOut & 0x0F)) {
         outEvents = outEvents + 1; // the main loop reads the packet
      }
      break; // EP0: the status stage of a control read. Nothing to do.
   default:
      break;
   }
}

void recordError(uint32_t kind, uint32_t number) {
   if(statErrors == 0) {
      statFirstErrorPacket = number;
      statFirstErrorKind = kind;
   }
   statErrors = statErrors + 1;
}

// Packet layout: bytes 0..1 sequence number, bytes 2..3 size of the packet, then (sequence * 7 + i) & 0xFF.
void checkPacket(uint16_t size, uint16_t &expectedSequence) {
   const uint32_t count = statPackets;
   statPackets = count + 1;
   if(size < 4) {
      recordError(ErrShort, count);
      return;
   }
   const uint16_t sequence = static_cast<uint16_t>(packet[0] | (packet[1] << 8));
   const uint16_t declaredSize = static_cast<uint16_t>(packet[2] | (packet[3] << 8));
   if(sequence != expectedSequence) {
      recordError(ErrSequence, count);
   }
   expectedSequence = static_cast<uint16_t>(sequence + 1); // go on from the packet that arrived
   if(declaredSize != size) {
      recordError(ErrSize, count);
   }
   for(uint16_t i = 4; i < size; ++i) {
      if(packet[i] != static_cast<uint8_t>(sequence * 7 + i)) {
         recordError(ErrPattern, count);
         break;
      }
   }
}

} // namespace

int main() {
   SysTick_Config(SystemCoreClock / 1000); // 1 ms tick for delaymS()
   usb.begin(onEvent, nullptr);
   usb.connect();
   uint32_t handled = 0;
   uint32_t seenReset = 0;
   uint16_t expectedSequence = 0;
   while(true) {
      if(resetRequested != seenReset) {
         seenReset = resetRequested;
         expectedSequence = 0;
         statPackets = 0;
         statErrors = 0;
         statFirstErrorPacket = 0;
         statFirstErrorKind = ErrNone;
      }
      if(handled != outEvents) {
         ++handled;
         // The slow software: the hardware must receive the next packet into the second buffer now.
         if(delayMs != 0) {
            delaymS(delayMs);
         }
         const uint16_t size = usb.readOut(BulkOut, packet);
         checkPacket(size, expectedSequence);
         usb.armOut(BulkOut); // reports the packet that waits in the other buffer, and arms again
      }
   }
}
