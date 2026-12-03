# Building and flashing

## Requirements

- CMake 3.20 or later.
- A RISC-V GCC toolchain, for example `riscv-none-elf-gcc`. The toolchain
  file `dependencies/ch32v00x-system/cmake/gcc_riscv.cmake` uses it.
- OpenOCD with WCH support and a WCH-LinkE debug adapter, to write the
  examples to the chip. The configuration
  `dependencies/ch32v00x-system/etc/openocd.cfg` needs the WCH fork of
  OpenOCD.
- `clang-format`, for the `clangformat` target only.

CMake fetches these libraries at configure time:

- [ETL (Embedded Template Library)](https://github.com/ETLCPP/etl).
- [ArduinoJson](https://github.com/bblanchon/ArduinoJson). libArT uses it
  for the settings and the JSON functions.

## Submodules

The libraries ch32v00x-system, libArT and ch32v00x-art are git submodules
in `dependencies/`. Clone the repository with `--recurse-submodules`.
If you cloned the repository without the submodules, run this command:

```sh
git submodule update --init --recursive
```

Old clones use GitLab URLs for the submodules. In such a clone, run
`git submodule sync --recursive` before the update. Otherwise the update
fails.

## Configure and build

Run these commands from the repository root. One build directory holds the
examples for one chip.

```sh
cmake -DMCU=CH32V003 -DCMAKE_TOOLCHAIN_FILE=dependencies/ch32v00x-system/cmake/gcc_riscv.cmake -B build-v003
cmake --build build-v003
```

If the toolchain is not in `/usr`, add `-DGCC_TOOLCHAIN_PREFIX=<prefix>` to
the configure command. `<prefix>` is the directory that holds the `bin`
directory of the toolchain, for example
`-DGCC_TOOLCHAIN_PREFIX=/opt/xpack-riscv-none-elf-gcc-15.2.0-1`.

To build one example only, give its target, for example
`cmake --build build-v003 --target blink.elf`.

If you do not set `CMAKE_BUILD_TYPE`, the build uses `Release`. A `Debug`
build adds `-Wall -Wextra -Og`.

## MCU values

`MCU` selects the chip. The build sets the compiler flags, the linker
script and the chip family of ch32v00x-system (`CH32_FAMILY`) from `MCU`.
If you do not set `MCU`, the build uses `CH32V006`.

| `MCU` | `CH32_FAMILY` | Device macro | `-march` | `-mabi` | Linker script |
|---|---|---|---|---|---|
| `CH32V002` | `CH32V00X` | `CH32V002` | `rv32ec_zicsr_zifencei_zmmul` | `ilp32e` | `mem-ch32v002.ld` |
| `CH32V003` | `CH32V00X` | `CH32V003` | `rv32ec_zicsr_zifencei` | `ilp32e` | `mem-ch32v003.ld` |
| `CH32V006` | `CH32V00X` | `CH32V006` | `rv32ec_zicsr_zifencei_zmmul` | `ilp32e` | `mem-ch32v006.ld` |
| `CH32V208_D8W` | `CH32V20X` | `CH32V20x_D8W` | `rv32imac_zicsr_zifencei` | `ilp32` | `mem-ch32v208x.ld` |
| `CH32V307_D8C` | `CH32V30X` | `CH32V30x_D8C` | `rv32imafc_zicsr_zifencei` | `ilp32f` | `mem-ch32v307.ld` |

Not all examples build for all chips:

- `adc-dma` does not build for CH32V208_D8W, because ch32v00x-system has no
  ADC driver for that chip.
- `flash`, `i2c-master` and `i2c-slave` do not build for CH32V307_D8C.
  ch32v00x-system has no I2C driver for that chip. The flash example of
  CH32V307 is `flash-v30x`.
- The CH32V307 examples build only for CH32V307_D8C. [Examples](examples.md)
  lists them.

## Output files

The output files of an example are in `<build_dir>/examples/<name>/`:

- `<name>.elf`, with the debug information.
- `<name>.hex` and `<name>.bin`.
- Copies of the `.hex` and `.bin` files with the chip, the build type and
  the firmware version in the file name, for example
  `blink-CH32V003-Release-<version>.hex`.
- `<name>.map`, the linker map.

The firmware version comes from `git describe` (see
`cmake/generate_version.cmake`).

## Code format

The `clangformat` target formats the sources with the rules in
`.clang-format`:

```sh
cmake --build build-v003 --target clangformat
```

## Flashing

Connect the WCH-LinkE adapter to the SWIO pin of the chip (single-wire
debug interface). Then write the `.elf` file with OpenOCD:

```sh
openocd -f dependencies/ch32v00x-system/etc/openocd.cfg \
    -c "program build-v003/examples/blink/blink.elf verify reset exit"
```

## Repository layout

| Path | Contents |
|---|---|
| `examples/<name>/` | One example: `main.cpp`, its `CMakeLists.txt` and, for some examples, a README and a host script. |
| `cmake/` | CMake modules: the build flags, the version file, the output files and the `clangformat` target. |
| `dependencies/` | The submodules ch32v00x-system, libArT and ch32v00x-art. |
| `Version.h.in` | The template of the version header of the examples. |
