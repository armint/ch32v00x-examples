# ch32v00x-examples

ch32v00x-examples contains example programs for WCH CH32V RISC-V
microcontrollers. The examples use three libraries:

- [ch32v00x-system](https://github.com/armint/ch32v00x-system): the
  hardware layer with the start-up code and the peripheral drivers.
- [libArT](https://github.com/armint/libart): a utility library with
  streams, logging, Modbus, settings, JSON and CRC.
- [ch32v00x-art](https://github.com/armint/ch32v00x-art): the libArT
  interfaces, for example `SerialWritable`, on the ch32v00x-system drivers.

Each example is a small program that shows one driver or one function.
Many CH32V307 examples are also hardware tests. They show `PASS` or `FAIL`
on the serial line and on the LED.

## Supported chips

| `MCU` | Chip | Examples |
|---|---|---|
| `CH32V002` | CH32V002 | The common examples, `i2c-master` and `i2c-slave` |
| `CH32V003` | CH32V003 | The common examples, `i2c-master` and `i2c-slave` |
| `CH32V006` | CH32V006 (default) | The common examples, `i2c-master` and `i2c-slave` |
| `CH32V208_D8W` | CH32V208 | The common examples without `adc-dma`, the CH32V208 and CH32V307 examples, and `i2c-master` and `i2c-slave` |
| `CH32V307_D8C` | CH32V307 | The common examples, the CH32V208 and CH32V307 examples, and the CH32V307 examples. No I2C examples. |

The list of the examples is in [Examples](docs/examples.md).

## Quick start

You need CMake 3.20 or later and a RISC-V GCC toolchain, for example
`riscv-none-elf-gcc`.

1. Clone the repository with its submodules:

   ```sh
   git clone --recurse-submodules https://github.com/armint/ch32v00x-examples.git
   cd ch32v00x-examples
   ```

2. Configure the build for your chip:

   ```sh
   cmake -DMCU=CH32V003 -DCMAKE_TOOLCHAIN_FILE=dependencies/ch32v00x-system/cmake/gcc_riscv.cmake -B build-v003
   ```

3. Build all examples for that chip:

   ```sh
   cmake --build build-v003
   ```

4. Write an example to the chip with OpenOCD and a WCH-LinkE adapter. Use
   the `.elf`, `.hex` or `.bin` file in `build-v003/examples/<name>/`.

For the build options, the output files and the flash procedure, see
[Building and flashing](docs/building.md).

## Documentation

| Document | Contents |
|---|---|
| [Building and flashing](docs/building.md) | Requirements, submodules, the `MCU` values, output files, code format, flash procedure, repository layout |
| [Examples](docs/examples.md) | The boards and pins, and a description of each example |
| [USB loopback test](examples/usb-loopback/README.md) | The USB loopback example on CH32V307, with its host script |
| [USB double-buffer test](examples/usb-double-buffer/README.md) | The double-buffered USB endpoint example on CH32V307, with its host script |

## License

ch32v00x-examples uses the MIT license. See [LICENSE](LICENSE).
`cmake/ClangFormat.cmake` comes from Tomas Zeman and uses the Boost
Software License 1.0. Its file header has the copyright and the terms.
The submodules in `dependencies/` contain third-party code, including WCH
device headers. The MIT license does not cover this code. See
[THIRD_PARTY.md of ch32v00x-system](https://github.com/armint/ch32v00x-system/blob/main/THIRD_PARTY.md)
and [THIRD_PARTY.md of libArT](https://github.com/armint/libart/blob/main/THIRD_PARTY.md).
