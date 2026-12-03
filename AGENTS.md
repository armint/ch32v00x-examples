# Agent Instructions for Ch32v00x Examples

## Project Overview
This project provides examples and system libraries for WCH CH32V00X series RISC-V microcontrollers.

## Project Structure
- `examples/`: Contains various example projects (blink, adc-dma, etc.).
- `dependencies/ch32v00x-system/`: The HAL and system support library.
- `dependencies/libArT/`: A utility library with streams, logging, modbus, and more.
- `dependencies/ch32v00x-art/`: Bridge library between `libArT` and `ch32v00x-system`.

## Build System
The project uses CMake. It supports multiple MCU targets.
Default MCU: `CH32V006`.
Toolchain: `riscv-none-elf-gcc`.

### Build Command Examples
```bash
# Configure for CH32V003
cmake -DMCU=CH32V003 -DCMAKE_TOOLCHAIN_FILE=dependencies/ch32v00x-system/cmake/gcc_riscv.cmake -B build-v003
# Build
cmake --build build-v003
```

## Key Guidelines
- **Language**: C++23
- **Style & Linting**: Follow the coding style and conventions used in the existing codebase mechanically. Before completing tasks, format code using the provided CMake target: `cmake --build <build_dir> --target clangformat`.
- **Examples**: When adding new examples, place them in `examples/` and update the root `CMakeLists.txt` if necessary.
- **Compatibility**: Ensure compatibility with the supported MCUs (CH32V002, CH32V003, CH32V006, CH32V208_D8W). CH32V307_D8C builds the common examples and the CH32V307 examples (see `docs/examples.md`).
- **Dependencies**: The `embedded template library` (ETL) is a dependency and should be considered before creating similar classes.
- **Memory**: Heap memory usage is strictly prohibited. Ensure that changes are compatible with the embedded nature of the project (low memory footprint).
- **Hardware Interaction**: Instead of reverting to direct register access, use the provided HAL functions (in `ch32v00x-system`) for hardware interaction. Update the HAL functions as needed when functionality is not yet available. Use `libArT` for common utilities and `ch32v00x-art` for bridging.
- **Conventions**: Always use descriptive variable and function names. Document any new functions or changes with clear comments.
- **No References to STM32 Libraries in Docs and Comments**: Do not refer to `system-stm32`, `libart-stm32` or other STM32 sibling repositories in `README.md`, the example READMEs or the code comments. Do not compare a function with them, and do not write what they have or do not have. Describe each example on its own terms. A reference to the STM32F1 register encoding is a hardware fact and is allowed.
- **Hardware Tests in Docs**: Most functions have run on hardware, because a project needed them. Do not write which examples or functions have a recorded hardware test. An example README gives the steps to build and run the example and the output to expect. Write a known hardware limit or a hardware behavior that the code depends on.
