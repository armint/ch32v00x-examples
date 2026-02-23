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
- When adding new examples, place them in `examples/` and update the root `CMakeLists.txt` if necessary.
- Ensure compatibility with the supported MCUs (CH32V002, CH32V003, CH32V006, CH32V208_D8W).
- Use `libArT` for common utilities and `ch32v00x-system` for hardware access. Use `ch32v00x-art` for bridging.
- Always use descriptive variable and function names.
- Follow the coding style and conventions used in the existing codebase.
- Document any new functions or changes with clear comments.
- Ensure that changes are compatible with the embedded nature of the project (low memory footprint).
- Heap memory usage is not allowed.
- Instead of reverting to direct register access, use the provided HAL functions for hardware interaction. Update the HAL functions as needed when functions are not yet available.