# Double-buffered OUT endpoint test on CH32V307

This program tests the double-buffered bulk OUT endpoint of `hw::UsbDevice`
on a CH32V307 board. The host script `doublebuffer.py` does the checks. The
test finds two things that the host tests cannot find:

- The bit of the endpoint in `UEP_BUF_MOD`. The RM does not show the bit
  numbers, and the driver uses bit n for endpoint n.
- The buffer order: buffer 0 is `UEPn_RX_DMA` and buffer 1 is `UEPn_TX_DMA`.

The device has one vendor interface with one bulk OUT endpoint (`0x02`) that
has two buffers. It uses the test ID 1209:0002 of pid.codes. Do not use this
ID in a product. IN endpoint 2 cannot be open at the same time (its buffer
register is buffer 1), thus the device has no bulk IN endpoint.

## How it works

The host sends numbered packets. Each packet has a sequence number, its own
size, and a byte pattern. The main loop of the device reads each packet and
checks these three items. Before it reads a packet, it waits for a time that
the host sets with a vendor request. During this time the hardware must
receive the next packet into the second buffer. If the bit in `UEP_BUF_MOD`
or the buffer order is wrong, the packets are lost, repeated or mixed. The
device counts these errors, and the host reads the counters with a vendor
request.

## Requirements

Same as [usb-loopback](../usb-loopback/README.md): a CH32V307 board with an 8 MHz crystal, the USBHS connector on PB6 and PB7, a Linux host with Python 3 and pyusb, and access to the device.

## Build

This example builds only for CH32V307. Run these commands from the repository root:

```sh
cmake -DMCU=CH32V307_D8C -DCMAKE_TOOLCHAIN_FILE=dependencies/ch32v00x-system/cmake/gcc_riscv.cmake -B build-v307
cmake --build build-v307 --target usb-double-buffer.elf
```

The build writes `usb-double-buffer.hex` to `build-v307/examples/usb-double-buffer/`.

## Test

1. Write the hex file to the board.
2. Connect the USBHS connector to the host.
3. Run `python3 examples/usb-double-buffer/doublebuffer.py`.

The script shows the speed and the packet size. It does these checks:

1. 300 packets of different sizes, with no delay on the device.
2. 100 packets, with 5 ms delay on the device.
3. A timing check with 100 ms delay on the device. The second packet must be
   accepted at once, while the device holds the first packet. The third packet
   must wait until the device has read the first packet.
4. CLEAR_FEATURE(ENDPOINT_HALT) in the middle of a run (after an odd number
   of packets, so that the toggle and the buffer are not at the start value).
5. SET_INTERFACE in the middle of a run (the endpoint opens again).

The script shows `PASS` when all checks succeed.

## If a check fails

- Errors from packet 1 on in the first run (kind `sequence`): the bit in
  `UEP_BUF_MOD` is wrong, and the endpoint has one buffer. Try the other bit
  positions in `ch32v30x.h` (`USBHS_UEP_BUF_MOD`). Errors of the kind `size`
  from packet 0: the buffer order is wrong.
- The timing check says that the second packet waited: the driver set NAK
  after the first packet.
- Errors of the kind `pattern` or `size`: the buffers are in the wrong
  order, or the two packets share a buffer.
- Errors of the kind `sequence` in the 5 ms run only: a packet is lost or
  repeated when both buffers are full. Check the NAK in the interrupt handler.
- Errors only after CLEAR_FEATURE or SET_INTERFACE: the reset of the data
  toggle or of the buffer selection fails.
