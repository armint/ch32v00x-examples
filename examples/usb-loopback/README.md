# USBHS loopback test on CH32V307

This program tests `hw::UsbDevice` on a CH32V307 board. It has two parts:

- Enumeration. The device has one vendor interface with the name
  `CMSIS-DAP v2`, one bulk OUT endpoint (`0x01`) and one bulk IN endpoint
  (`0x81`). This is the interface shape of a CMSIS-DAP v2 probe.
- Bulk loopback. The device sends each bulk OUT packet back unchanged on
  the bulk IN endpoint.

The program uses the test ID 1209:0001 of pid.codes. Do not use this ID in
a product. The program has only the standard requests that Linux needs for
enumeration. It has no Microsoft OS descriptors, thus Windows does not bind
WinUSB to it. A real firmware uses a full USB stack, for example the libArT USB stack, instead of this code.

## Requirements

- A CH32V307 board with an 8 MHz crystal on HSE.
- The USB connector on PB6 (D-) and PB7 (D+), the USBHS pins.
- A Linux host with Python 3 and pyusb.
- Read and write access to the device, for example through a udev rule.

## Build

This example builds only for CH32V307. Run these commands from the repository root:

```sh
cmake -DMCU=CH32V307_D8C -DCMAKE_TOOLCHAIN_FILE=dependencies/ch32v00x-system/cmake/gcc_riscv.cmake -B build-v307
cmake --build build-v307
```

The build writes `usb-loopback.elf` and `usb-loopback.hex` to
`build-v307/examples/usb-loopback/`.

## Test

1. Write `usb-loopback.hex` to the board, for example with the WCH-LinkE
   adapter and `dependencies/ch32v00x-system/etc/openocd.cfg`.
2. Connect the USBHS connector to the host.
3. Run `lsusb -v -d 1209:0001`. The output shows the device descriptor and
   the interface string `CMSIS-DAP v2`.
4. Run `python3 examples/usb-loopback/loopback.py`.

The script shows the speed and the bulk packet size. A high-speed port
gives 512 bytes, a full-speed port gives 64 bytes. The script does these
checks in this sequence:

1. It sends a vendor request. The device must answer with STALL.
2. It reads the device descriptor. This read must succeed. It shows that
   EP0 accepts a SETUP packet after a STALL.
3. It sends 200 packets of different sizes. Each packet must come back
   unchanged.
4. It sends CLEAR_FEATURE(ENDPOINT_HALT) to both bulk endpoints. This sets
   the data toggle to DATA0 on the device and on the host.
5. It sends 20 packets again. Each packet must come back unchanged.

The script shows `PASS` when all checks succeed.

## Open points

The test does not check these items. The reasons are in
[USB device driver](../../dependencies/ch32v00x-system/docs/usb.md), section "Known limits".

- A SETUP packet that arrives while a bulk transfer interrupt waits can
  overwrite the global `INT_ST` and `RX_LEN` registers. The bulk event is
  then lost. The time window is too small for this test. If a bulk IN
  transfer stops with no `InComplete` event, look at this limit first.

Do the test on a high-speed port. Then do it again behind a full-speed
hub, if one is available.
