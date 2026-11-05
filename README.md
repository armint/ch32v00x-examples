# Ch32v00x Examples

This repository contains examples and a system library for the WCH CH32V00X series of RISC-V microcontrollers.

## Project Structure

The project is organized into several directories:

- **`dependencies/`**: External libraries and system support.
    - **`ch32v00x-system/`**: Provides the hardware abstraction layer (HAL), peripheral drivers, and startup code for the CH32V00X MCUs.
    - **`libArT/`**: A core utility library providing features like:
        - Logging system
        - Modbus Master/Slave implementation
        - Stream abstractions (Readable/Writable)
        - Settings management
        - Various utility functions (JSON, CRC, etc.)
    - **`ch32v00x-art/`**: Bridge library implementing `libArT` interfaces (like `SerialWritable`) using `ch32v00x-system`.
- **`examples/`**: Demonstration projects showing how to use the system and libraries.
    - `adc-dma`: Analog-to-Digital Converter example using DMA. DMA1 channel 1 copies two ADC channels into memory in a loop. The program prints the two values on USART1 every 500 ms. On CH32V307, the channels are PB0 (channel 8, header P2-29) and Vrefint (channel 17). Expect about 1490 counts for Vrefint at 3.3 V.
    - `adc-v30x`: Hardware test of the `Adc` driver on CH32V307. It reads Vrefint (channel 17) and PB0 (channel 8, header P2-29) once a second and prints the ADC clock at start-up, then the raw values and the VDDA estimate on USART1. It uses `Adc::convert()` and `Adc::configureClock()`. Expect about 1490 counts for Vrefint at 3.3 V. PB0 reads about 4095 on 3V3 and about 0 on GND. This example builds only for CH32V307_D8C.
    - `basicdebugserial`: Simple serial communication for debugging.
    - `blink`: Basic LED blinking example.
    - `clock-time`: Hardware test of the clock and time base on CH32V307. It prints the clock source (PLL or HSI fallback) and `SystemCoreClock` on USART1, then checks `getUptimeTicks()` against `delaymS()` for 10, 100 and 1000 ms. It then compares the tick count with the core-clock cycle counter (`SysTick->CNT`) in 70 intervals of 1000 ticks, which takes 70 s and crosses the wrap of the 32-bit counter (29.8 s) two times. It prints the worst error every 10 s. The serial line shows `PASS` or `FAIL`. The LED blinks slowly for PASS and quickly for FAIL. This example builds only for CH32V307_D8C.
    - `cycle-counter`: Hardware test of `hw::CycleCounter` on CH32V307. It counts the core clock cycles of `delaymS()` for 10, 100 and 1000 ms, from the start of a tick. It prints the cycles and the measured core clock on USART1, and checks them against `SystemCoreClock` (tolerance 2000 cycles). It also checks that `start()` does not stop or reset a running counter. The counter and the 1 ms tick come from the same SysTick counter. Thus the example does not find a wrong `SystemCoreClock`: `clock-time` checks the clock source. The serial line shows `PASS` or `FAIL`. The LED blinks slowly for PASS and quickly for FAIL. This example builds only for CH32V307_D8C.
    - `connect_interrupt`: Example how to connect a method to an interrupt at runtime.
    - `debugserial`: Advanced serial communication with two ring buffers to reduce the processor load.
    - `dma`: Hardware test of the `Dma` driver on CH32V307. It copies 16 words from memory to memory on DMA1 channel 1 and on DMA2 channels 1, 8, 9 and 11, and compares them. The flags of DMA2 channels 8 to 11 are in the extend registers. It then sends four values to the auto-reload register of TIM2 (DMA1 channel 2) and of TIM6 (DMA2 channel 3), with the timer update event as the DMA request. The serial line shows each check and then `PASS` or `FAIL`. The LED blinks slowly for PASS and quickly for FAIL. This example builds only for CH32V307_D8C.
    - `fastpin`: Hardware test of `hw::FastPin`: pin writes, pin reads and the direction switch. The LED shows the result. The LED must light when its pin is high. One cycle is 3 short flashes, then 0.5 s on, 0.5 s off, 0.5 s on, then 1 s off. In the 0.5 s off phase, the pin is a floating input. If the LED stays on for 1.5 s, the direction switch does not work. If the LED stays on without a pause, a self-check failed: the read of the pin level, or the CNF/MODE field of the pin. If the LED stays off, the test also fails: the program does not run, or the pin does not go high. On CH32V208 and CH32V307, the self-check also sets PB8 to an input with pull-down and back to a floating input. This checks the CFGHR register (pins 8-15).
    - `flash`: Flash memory writing example. It does not build for CH32V307_D8C.
    - `flash-v30x`: Hardware test of the `Flash` driver on CH32V307. It uses the last two 256-byte pages of the 256 KB code area. The log page holds 128 half-word slots, as the settings page of the firmware. Each start programs the next slot with `program_halfword()`. The example erases the log page when it is full. Each start also erases the second page and programs it with `write_buffer()`. The serial line shows each check and then `PASS` or `FAIL`. The LED blinks slowly for PASS and quickly for FAIL. Press RESET to check the values of the previous start after a reset. The first start after a new image shows `no log yet`. That is not a failure. An erased half-word reads `0xE339`, not `0xFFFF` (RM 32.5.4). This example builds only for CH32V307_D8C.
    - `gpio-v30x`: Hardware test of `hw::Afio`, `Exti` and `GpioInterrupt` on CH32V307. A self-check tests the AFIO and EXTI registers and the interrupt path with software interrupts. Both LEDs blink in turn for a failure. Both LEDs light together for 0.5 s for PASS. After PASS, LED2 (PB4) follows the USR key (PB3) and LED1 (PA15) toggles at each key press. This example builds only for CH32V307_D8C.
    - `rcc`: Hardware test of the `Rcc` driver on CH32V307. It prints the bus clocks (HCLK, PCLK1 and PCLK2) on USART1. It sets PPRE1 to /2 and checks that only PCLK1 halves. For TIM3 (APB1) and TIM1 (APB2), it writes the PSC register before and after the clock enable. Then it resets the timer and reads PSC again. The serial line shows each check and then `PASS` or `FAIL`. The LED blinks slowly for PASS and quickly for FAIL. This example builds only for CH32V307_D8C.
    - `spi`: Hardware test of the `hw::Spi` driver on CH32V307. SPI2 is the master on PB13 (SCK), PB14 (MISO) and PB15 (MOSI). SPI3 is the slave with the remap on PC10 (SCK), PC11 (MISO) and PC12 (MOSI). Both use the settings of the JTAG fast path of the firmware: SCK idles high, data is sampled on the second edge, LSB first, 8-bit frames and software NSS. Add three wires on header P3: PB13 (P3-45) to PC10 (P3-22), PC11 (P3-21) to PB14 (P3-44), and PB15 (P3-43) to PC12 (P3-20). PC10 to PC12 are also microSD lines of the YD-CH32V307VCT6 board: keep the card slot empty. The example sends 64 bytes in both directions, first with polling (`transfer()`) at PCLK1/64, then with DMA at PCLK1/64, /16 and /8. The DMA channels are DMA1 channels 4 and 5 (SPI2) and DMA2 channels 1 and 2 (SPI3). The serial line shows the wires, each check and then `PASS` or `FAIL`. A missing wire gives a FAIL with the first wrong byte. The LED blinks slowly for PASS and quickly for FAIL. This example builds only for CH32V307_D8C.
    - `timer-pwm`: Hardware test of the `hw::Timer` driver on CH32V307. TIM10 (advanced timer) makes PWM on PC11 (channel 4), and TIM3 (general timer) makes PWM on PB4 (channel 1). A second channel of each timer samples the pin with a compare DMA request (TIM10 on DMA2 channel 8, TIM3 on DMA1 channel 3). The pin must be high before the PWM compare value and low after it. The example also checks the update DMA request of TIM10 (DMA2 channel 11), the one-pulse mode and the counter set and get. PC11 is also a microSD line of the YD-CH32V307VCT6 board: do not insert a card. The serial line shows each check and then `PASS` or `FAIL`. The LED blinks slowly for PASS and quickly for FAIL. This example builds only for CH32V307_D8C.
    - `timer`: Timer peripheral usage example. Two timer channels drive two LEDs with PWM, without code in the main loop. One period is 1 s. The first LED is on for the first 100 ms, and the second LED is on for the last 100 ms. On CH32V307, TIM2 channel 1 drives the LED on PA15 and TIM3 channel 1 drives the blue LED on PB4. CH32V002, CH32V003 and CH32V006 use TIM2 channels 3 and 4 on PD4 and PD5.
    - `usb-loopback`: Hardware test of `hw::UsbDevice` on CH32V307 (USBHS on PB6 and PB7). The device enumerates with one vendor interface `CMSIS-DAP v2` and sends each bulk OUT packet back on the bulk IN endpoint. The host script `loopback.py` (Python 3 and pyusb) does the checks and shows `PASS`. Refer to `examples/usb-loopback/README.md`. This example builds only for CH32V307_D8C.
    - `usb-double-buffer`: Hardware test of the double-buffered bulk OUT endpoint of `hw::UsbDevice` on CH32V307. The device checks numbered packets while it is slow on purpose, and the host script `doublebuffer.py` (Python 3 and pyusb) shows `PASS`. It checks the `UEP_BUF_MOD` bit and the buffer order. Refer to `examples/usb-double-buffer/README.md`. This example builds only for CH32V307_D8C.
- **`cmake/`**: Contains CMake modules and helper scripts for the build system.

## Supported Hardware

The project currently supports the following MCUs:
- CH32V002
- CH32V003
- CH32V006 (Default)
- CH32V208_D8W
- CH32V307_D8C: blink, fastpin, basicdebugserial, debugserial, debugserial_echo, connect_interrupt, clock-time, cycle-counter, gpio-v30x, adc-v30x, adc-dma, flash-v30x, rcc, dma, spi, timer, timer-pwm, usb-loopback and usb-double-buffer build. The library has the start-up, clock, GPIO (with AFIO and EXTI), SysTick, USART, SPI, ADC, DMA, timer, flash and USB device code for this chip.
  I2C is missing.
  The examples drive the blue LED on PB4 of the YD-CH32V307VCT6 board. The serial examples use USART1 on PA9 (TX) and PA10 (RX) at 115200 baud. The clock is 144 MHz from the 8 MHz crystal.

## Getting Started

### Prerequisites

- **CMake** (version 3.20 or higher)
- **RISC-V Toolchain**: A cross-compiler for RISC-V (e.g., `riscv-none-elf-gcc`).
- **OpenOCD**: For flashing and debugging (configuration files are provided in `dependencies/ch32v00x-system/etc/openocd.cfg`).

### Building the Project

0. Clone with the submodules:
   ```bash
   git clone --recurse-submodules <repository-url>
   ```
   If you already cloned without them, run `git submodule update --init --recursive`.
   If your clone is older than the move of the libraries to GitHub, run `git submodule sync --recursive` before the update. Otherwise the update uses the old GitLab URLs and fails.

1. Create a build directory:
   ```bash
   mkdir build && cd build
   ```

2. Configure the project for a specific MCU (e.g., CH32V003):
   ```bash
   cmake -DMCU=CH32V003 -DCMAKE_TOOLCHAIN_FILE=../dependencies/ch32v00x-system/cmake/gcc_riscv.cmake ..
   ```
   If no `MCU` is specified, it defaults to `CH32V006`.
   The build sets the chip family of the system library from `MCU`. The `adc-dma` example is not built for CH32V208_D8W, because that chip has no ADC driver yet.

3. Build the examples:
   ```bash
   cmake --build .
   ```

The resulting binaries (`.elf`, `.hex`, `.bin`) will be located in their respective folders under the `examples/` directory in the build folder.

## Dependencies

- [ETL (Embedded Template Library)](https://github.com/ETLCPP/etl): Fetched automatically during the CMake configuration process.
- [ArduinoJson](https://github.com/bblanchon/ArduinoJson): Used by `libArT` for settings and JSON operations, fetched automatically.
