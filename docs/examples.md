# Examples

## Boards and pins

On CH32V002, CH32V003, CH32V006 and CH32V208, the examples drive the LED
on PD4. The serial examples use USART1 at 115200 baud:

- On CH32V002, CH32V003 and CH32V006: PD5 (TX) and PD6 (RX). The `gpio`
  example uses PC0 (TX) and PC1 (RX).
- On CH32V208: PA9 (TX) and PA10 (RX).

On CH32V307, the examples use the YD-CH32V307VCT6 board:

- The LED is the blue LED on PB4.
- The serial examples use USART1 on PA9 (TX) and PA10 (RX) at 115200 baud.
- The clock is 144 MHz from the 8 MHz crystal.

`clock-time`, `cycle-counter`, `dma`, `flash`, `gpio`, `rcc`, `spi` and
`timer-pwm` show the result on the serial line as `PASS` or `FAIL`. The LED blinks slowly for PASS and quickly for FAIL. `gpio` shows the result on two LEDs in a different way (see [gpio](#gpio)).

## Common examples

These examples build for all chips, except where the text tells otherwise.

- `adc`: Hardware test of the `Adc` driver. See [adc](#adc).
- `adc-dma`: Analog-to-Digital Converter (ADC) example with DMA. DMA1
  channel 1 copies two ADC channels into memory in a loop. The program
  prints the two values on USART1 every 500 ms. On CH32V307, the channels
  are PB0 (channel 8, header P2-29) and Vrefint (channel 17). On CH32V208,
  the channels are PB0 (channel 8) and Vrefint (channel 17). Expect about
  1490 counts for Vrefint at 3.3 V. On CH32V002, CH32V003 and CH32V006,
  the channels are PC4 (channel 2) and Vrefint (channel 8).
- `basicdebugserial`: Blocking serial output with `BasicDebugSerial`. Each
  write waits until the USART accepts the byte. It uses no interrupt and no
  buffer, so the program needs no USART1 interrupt handler. The program
  prints a line every 2 s and toggles the LED.
- `blink`: The smallest program. It toggles the LED every 150 ms with
  `hw::GpioPin` and `delaymS()`. It also shows the minimum start-up hooks:
  `SystemInit()`, the 1 ms SysTick tick and the GPIO clocks.
- `connect_interrupt`: Connects a member function to an interrupt at run
  time. `Interrupt::connectMemberHandler()` binds
  `debugSerial.handleInterrupt()` to the USART1 interrupt, so the source has
  no `USART1_IRQHandler()` function. Use this for a handler that belongs to
  a driver object. The output is the same as the output of `debugserial`.
- `debugserial`: Serial output with interrupts, to decrease the processor
  load. `DebugSerial` puts the bytes into a 128-byte transmit ring buffer.
  The USART1 interrupt sends them. When the buffer is full, a write sends
  bytes by polling. The program prints a line every 1 s and toggles the
  LED.
- `debugserial_echo`: Sends each received character back on the serial
  line and toggles the LED for each character. `Serial` has a 128-byte
  transmit ring buffer and a 32-byte receive ring buffer, and the USART1
  interrupt operates both. When the receive buffer is full, the interrupt
  drops the new byte. Connect a terminal at 115200 baud. Type characters on
  the terminal.
- `dma`: Hardware test of the `Dma` driver. See [dma](#dma).
- `fastpin`: Hardware test of `hw::FastPin`: pin writes, pin reads and the
  direction switch. See [fastpin](#fastpin).
- `flash`: Hardware test of the `Flash` driver. See [flash](#flash).
- `gpio`: Hardware test of `hw::Afio`, `Exti` and `GpioInterrupt`. It uses
  two LEDs and a key. See [gpio](#gpio).
- `timer`: Timer example. Two timer channels drive two LEDs with PWM
  (pulse-width modulation), without code in the main loop. One period is
  1 s. The first LED is on for the first 100 ms. The second LED is on for
  the last 100 ms. On CH32V307, TIM2 channel 1 drives the LED on PA15, and
  TIM3 channel 1 drives the blue LED on PB4. CH32V002, CH32V003 and
  CH32V006 use TIM2 channels 3 and 4 on PD4 and PD5.

### adc

The example reads Vrefint (the internal reference voltage, 1.2 V typical)
and one input pin once a second. It prints the ADC clock at start-up. Then
it prints the two raw values and the VDD estimate on USART1. It uses the
`Adc` functions that all families share: `enableClock()`,
`configureClock()`, `enable()`, `calibrate()`, `enableInternalChannels()`
and `convert()`.

| Chip | Input pin | Vrefint | ADC clock | Vrefint at 3.3 V | Full scale |
|---|---|---|---|---|---|
| CH32V307 | PB0 (channel 8, header P2-29) | channel 17 | 12 MHz (PCLK2 72 MHz / 6) | about 1490 | 4095 |
| CH32V208 | PB0 (channel 8) | channel 17 | 12 MHz (PCLK2 48 MHz / 4) | about 1490 | 4095 |
| CH32V002, CH32V006 | PC4 (channel 2) | channel 8 | 12 MHz (HCLK 48 MHz / 4) | about 1490 | 4095 |
| CH32V003 | PC4 (channel 2) | channel 8 | 6 MHz (HCLK 48 MHz / 8) | about 372 | 1023 (10-bit) |

Connect the input pin with a jumper wire. The pin reads the full scale on
3V3 and about 0 on GND. An open pin gives a floating value.

On CH32V307, the start-up code sets the APB2 prescaler to 2 before the
USART starts, because the ADC clock must not be more than 14 MHz.

### fastpin

The LED shows the result. The LED must light when its pin is high. One
cycle has these steps:

1. 3 short flashes.
2. 0.5 s on.
3. 0.5 s off. In this step, the pin is a floating input.
4. 0.5 s on.
5. 1 s off.

The test fails in these cases:

- The LED stays on for 1.5 s: the direction switch does not work.
- The LED stays on without a pause: a self-check failed. The self-check
  reads the pin level and the CNF/MODE field of the pin.
- The LED stays off: the program does not run, or the pin does not go high.

On CH32V208 and CH32V307, the self-check also sets PB8 to an input with
pull-down and back to a floating input. This checks the CFGHR register
(pins 8-15).

### gpio

A self-check tests the AFIO and EXTI registers. It also tests the
interrupt path with software interrupts on three EXTI lines. The serial
line shows each check and then the result. The two LEDs also show the
result:

- FAIL: LED1 and LED2 blink in turn.
- PASS: LED1 and LED2 light together for 0.5 s.

After PASS, LED2 follows the key. LED1 toggles at each key press. The key
is active low. The pin has the internal pull-up.

| Chip | LED1 | LED2 | Key | USART1 TX, RX |
|---|---|---|---|---|
| CH32V002, CH32V003, CH32V006 | PD4 | PD5 | PC3 | PC0, PC1 |
| CH32V208 | PD4 | PD5 | PB3 | PA9, PA10 |
| CH32V307 | PA15 | PB4 | PB3 (USR key) | PA9, PA10 |

On CH32V002, CH32V003 and CH32V006, PD5 is the default USART1 TX pin.
Thus the example moves USART1 to PC0 (TX) and PC1 (RX) with the AFIO
remap. Connect the serial adapter to PC0 and PC1. The serial output also
shows that the remap works.

Connect these jumper wires. The YD-CH32V307VCT6 board needs no wires.

- CH32V002, CH32V003 and CH32V006: an LED with a series resistor from PD5
  to GND, if the board has no LED on PD5. A push button from PC3 to GND.
  On a board with an LED on another pin, connect that LED to PD4 or PD5.
- CH32V208: an LED with a series resistor from PD5 to GND, if the board
  has no LED on PD5. A push button from PB3 to GND.

### flash

The example uses the last two flash pages of the code area. The image must
stay below them.

| Chip | Page size | Pages | Erased half-word |
|---|---|---|---|
| CH32V002, CH32V003, CH32V006 | 64 bytes | 0x08003F80 and 0x08003FC0 (end of 16 KB) | `0xFFFF` |
| CH32V208 | 256 bytes | 0x0801FE00 and 0x0801FF00 (end of 128 KB) | `0xE339` |
| CH32V307 | 256 bytes | 0x0803FE00 and 0x0803FF00 (end of 256 KB) | `0xE339` |

- The log page has one half-word slot for each start, as the settings page
  of the firmware. Each start programs the next slot with
  `program_halfword()`. The example erases the log page when it is full.
- Each start also erases the second page and programs it with
  `write_buffer()`. The data contains the number of the start.

CH32V002 and CH32V006 have no standard (half-word) programming. On these
chips, the example does not use the log page. It reads the number of the
previous start from the second page.

On CH32V307, the example also checks that the driver sets the HCLK
prescaler back after each operation.

The serial line shows each check and then the result. Push RESET to check
the values of the previous start after a reset. The first start after a
new image shows `no log yet`. That is not a failure.

### dma

The example copies 16 words from memory to memory on these channels, and
compares them:

- DMA1 channel 1.
- Only on CH32V307: DMA2 channels 1, 8, 9 and 11. The flags of DMA2
  channels 8 to 11 are in the extend registers.

Then it sends four values to the auto-reload register of TIM2 (DMA1
channel 2). On CH32V307, it also sends them to TIM6 (DMA2 channel 3). The timer update event is the DMA
request. The serial line shows each check and then the result.

## Examples for CH32V002, CH32V003, CH32V006 and CH32V208

These examples do not build for CH32V307_D8C.

- `i2c-master`: I2C master on PC1 (SDA) and PC2 (SCL) at 100 kHz. Once a
  second, it writes a counter value to address 0x00 of the I2C device 0x50.
  Then it reads the value back with a repeated start and prints the result
  on USART1. The helper functions of the example poll the status flags with
  a timeout. Use a second board with `i2c-slave`, or an I2C EEPROM with
  1-byte memory addresses, for example 24C02. SDA and SCL need pull-up
  resistors. On CH32V208, PC1 and PC2 are not I2C1 pins, so the example
  does not drive the bus (see
  [issue #12](https://github.com/armint/ch32v00x-examples/issues/12)).
- `i2c-slave`: I2C device with the address 0x50 on PC1 (SDA) and PC2
  (SCL). It is a 256-byte memory that the interrupts operate. The first
  byte that the master writes is the memory address. The memory address
  increments after each byte. The LED blinks to show that the program runs.
  The program has no serial output. Connect it to a second board with
  `i2c-master`: SDA, SCL and GND. On CH32V208, PC1 and PC2 are not I2C1
  pins, so the example does not drive the bus (see
  [issue #12](https://github.com/armint/ch32v00x-examples/issues/12)).

## Examples for CH32V208 and CH32V307

These examples build only for CH32V208_D8W and CH32V307_D8C. They use the
free-running 64-bit SysTick counter, the APB1 prescaler, TIM1, TIM3, SPI1
and SPI2.

- `clock-time`: Hardware test of the clock and the time base. See
  [clock-time](#clock-time).
- `cycle-counter`: Hardware test of `hw::CycleCounter`. See
  [cycle-counter](#cycle-counter).
- `rcc`: Hardware test of the `Rcc` driver. See [rcc](#rcc).
- `spi`: Hardware test of the `hw::Spi` driver. See [spi](#spi).
- `timer-pwm`: Hardware test of the `hw::Timer` driver. See
  [timer-pwm](#timer-pwm).

### clock-time

The example prints the clock source (PLL or HSI fallback) and
`SystemCoreClock` on USART1. Then it checks `getUptimeTicks()` against
`delaymS()` for 10, 100 and 1000 ms.

On CH32V307, the PLL makes 144 MHz from the 8 MHz crystal. On CH32V208, the
PLL makes 48 MHz from HSI. The check fails when the clock source is not the
PLL.

Then it compares the tick count with the core clock cycle counter
(`SysTick->CNT`) in intervals of 1000 ticks. The test crosses the wrap of
the 32-bit counter two times. At 144 MHz, one wrap takes 29.8 s and the
test takes 70 s. At 48 MHz, one wrap takes 89.5 s and the test takes
about 190 s. The example prints the worst error every 10 s.

### cycle-counter

The example counts the core clock cycles of `delaymS()` for 10, 100 and
1000 ms, from the start of a tick. It prints the cycles and the measured
core clock on USART1. It checks them against `SystemCoreClock`, with a
tolerance of 2000 cycles. It also checks that `start()` does not stop or
reset a running counter.

The counter and the 1 ms tick come from the same SysTick counter. Thus the
example does not find a wrong `SystemCoreClock`. `clock-time` checks the
clock source.

### rcc

The example prints the bus clocks (HCLK, PCLK1 and PCLK2) on USART1. It
sets PPRE1 to /2 and checks that only PCLK1 changes to half its value. On
CH32V208, `SystemInit()` sets PPRE1 to /2. Thus the example sets it to /1
at start-up.

For TIM3 (APB1) and TIM1 (APB2), the example writes the PSC register
before and after the clock enable. Then it resets the timer and reads PSC
again. The serial line shows each check and then the result.

### spi

SPI2 is the master on PB13 (SCK), PB14 (MISO) and PB15 (MOSI). The slave is
SPI3 (with the remap) on CH32V307 and SPI1 on CH32V208. Both use the
settings of the JTAG fast path of the firmware:

- SCK is high when idle.
- The interface samples the data on the second edge.
- LSB first, 8-bit frames.
- Software NSS.

On CH32V307, connect three wires on header P3 (SPI3 on PC10, PC11, PC12):

- PB13 (P3-45) to PC10 (P3-22).
- PC11 (P3-21) to PB14 (P3-44).
- PB15 (P3-43) to PC12 (P3-20).

PC10 to PC12 are also microSD lines of the YD-CH32V307VCT6 board. Keep the
card slot empty.

On CH32V208, connect three wires (SPI1 on PA5, PA6, PA7):

- PB13 to PA5.
- PA6 to PB14.
- PB15 to PA7.

The example sends 64 bytes in both directions. First it uses polling
(`transfer()`) at PCLK1/64. Then it uses DMA at PCLK1/64, /16 and /8. On
CH32V307, the DMA channels are DMA1 channels 4 and 5 (SPI2) and DMA2
channels 1 and 2 (SPI3). On CH32V208, they are DMA1 channels 4 and 5
(SPI2) and DMA1 channels 2 and 3 (SPI1). The serial line shows the wires,
each check and then the result. A missing wire gives a FAIL with the first
wrong byte.

### timer-pwm

An advanced timer and TIM3 (general timer) make PWM. A second channel of
each timer samples the pin with a compare DMA request. The pin must be
high before the PWM compare value and low after it. No wires are needed
on CH32V208.

| | Advanced timer | General timer |
|---|---|---|
| CH32V307 | TIM10 CH4 on PC11, sample CH1 on DMA2 channel 8 | TIM3 CH1 on PB4 (partial remap), sample CH4 on DMA1 channel 3 |
| CH32V208 | TIM1 CH1 on PA8, sample CH4 on DMA1 channel 4 | TIM3 CH1 on PA6, sample CH4 on DMA1 channel 3 |

The example also checks these functions on the advanced timer (TIM10 on
CH32V307, TIM1 on CH32V208):

- The update DMA request (DMA2 channel 11 on CH32V307, DMA1 channel 5 on
  CH32V208).
- The one-pulse mode.
- The counter set and get.

PC11 is also a microSD line of the YD-CH32V307VCT6 board. Do not put a
card in the slot. The serial line shows each check and then the result.

## Examples for CH32V307

These examples build only for CH32V307_D8C.

- `usb-loopback`: Hardware test of `hw::UsbDevice` on USBHS (PB6 and PB7).
  See [examples/usb-loopback/README.md](../examples/usb-loopback/README.md).
- `usb-double-buffer`: Hardware test of the double-buffered bulk OUT
  endpoint of `hw::UsbDevice`. See
  [examples/usb-double-buffer/README.md](../examples/usb-double-buffer/README.md).
