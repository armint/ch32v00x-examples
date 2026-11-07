cmake_minimum_required(VERSION 3.20)

Include(FetchContent)

# Extract git revision
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/generate_version.cmake")

project(ch32v00x-examples
        LANGUAGES C CXX ASM
        VERSION "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_BUILD}"
)


# Central build-config helpers (we will instantiate the interface after
# all common option variables are defined below)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildConfig.cmake)

IF (CMAKE_CROSSCOMPILING)

    IF (NOT CMAKE_BUILD_TYPE)
        SET(CMAKE_BUILD_TYPE Release)
        MESSAGE(STATUS "CMAKE_BUILD_TYPE not set, using default: " ${CMAKE_BUILD_TYPE})
    ENDIF ()

    IF (NOT MCU)
        SET(MCU "CH32V006")
        MESSAGE(STATUS "No MCU specified, using default: " ${MCU})
    ENDIF ()

    IF (MCU MATCHES CH32V006)
        SET(MCU_FLAGS -DCH32V006 -march=rv32ec_zicsr_zifencei_zmmul -mabi=ilp32e -fsingle-precision-constant)
        SET(MCU_LINKER_FLAGS -Tmem-ch32v006.ld)
    ELSEIF (MCU MATCHES CH32V002)
        SET(MCU_FLAGS -DCH32V002 -march=rv32ec_zicsr_zifencei_zmmul -mabi=ilp32e -fsingle-precision-constant)
        SET(MCU_LINKER_FLAGS -Tmem-ch32v002.ld)
    ELSEIF (MCU MATCHES CH32V003)
        SET(MCU_FLAGS -DCH32V003 -march=rv32ec_zicsr_zifencei -mabi=ilp32e -fsingle-precision-constant)
        SET(MCU_LINKER_FLAGS -Tmem-ch32v003.ld)
    ELSEIF (MCU MATCHES CH32V208_D8W)
        SET(MCU_FLAGS -DCH32V20x_D8W -march=rv32imac_zicsr_zifencei -mabi=ilp32 -fsingle-precision-constant)
        SET(MCU_LINKER_FLAGS -Tmem-ch32v208x.ld)
    ELSEIF (MCU MATCHES CH32V307_D8C)
        SET(MCU_FLAGS -DCH32V30x_D8C -march=rv32imafc_zicsr_zifencei -mabi=ilp32f -fsingle-precision-constant)
        SET(MCU_LINKER_FLAGS -Tmem-ch32v307.ld)
    ELSE ()
        MESSAGE(FATAL_ERROR "Unknown MCU type " ${MCU})
    ENDIF ()

    # The system library needs the chip family of the device. It must match the MCU.
    IF (MCU MATCHES CH32V208_D8W)
        SET(CH32_FAMILY CH32V20X CACHE STRING "Chip family, from MCU" FORCE)
    ELSEIF (MCU MATCHES CH32V307_D8C)
        SET(CH32_FAMILY CH32V30X CACHE STRING "Chip family, from MCU" FORCE)
    ELSE ()
        SET(CH32_FAMILY CH32V00X CACHE STRING "Chip family, from MCU" FORCE)
    ENDIF ()

    MESSAGE(STATUS "Building " ${PROJECT_NAME} " version " ${FIRMWARE_VERSION} " (" ${CMAKE_BUILD_TYPE} ") for board: " ${MCU})

    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/output_files.cmake")

    set(linkscript_dir ${CMAKE_CURRENT_SOURCE_DIR}/dependencies/ch32v00x-system/ldscripts)

    set(PROJECT_DEFINES ARDUINOJSON_ENABLE_STD_STREAM=0 ARDUINOJSON_ENABLE_STD_STRING=0 ARDUINOJSON_ENABLE_STRING_VIEW=0 ARDUINOJSON_ENABLE_ARDUINO_STRING=0)
    set(DEBUG_DEFINES DISABLE_WATCHDOG)

    set(CXX_OPTIONS -fno-exceptions -fno-rtti -fno-use-cxa-atexit -Wno-volatile)
    set(COMMON_OPTIONS ${MCU_FLAGS} -Os -flto -ffunction-sections -fdata-sections -g -fno-common -fmessage-length=0 -fsigned-char -Werror=odr --specs=nano.specs --specs=nosys.specs)
    set(C_OPTIONS -std=gnu11)
    set(DEBUG_OPTIONS -Wall -Wextra -Og)
    set(LINKER_OPTIONS -flto -Wl,-u,_start -Wl,-gc-sections -L${linkscript_dir} ${MCU_LINKER_FLAGS} -nostartfiles -Tsections.ld -Tnoheap.ld --specs=nano.specs --specs=nosys.specs)

    # Now instantiate the central build-config interface with the variables above
    art_setup_build_config(art-build-config)
ENDIF ()

FetchContent_Declare(
        etl
        GIT_REPOSITORY https://github.com/ETLCPP/etl.git
        GIT_TAG 20.41.7
)

FetchContent_MakeAvailable(etl)

# Add our CMAKE modules folder
list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)

set(CMAKE_CXX_STANDARD 23)
set(CXX_DIALECT gnu)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED True)
set(CMAKE_C_DIALECT gnu)

#----------------------------------------------------------------------------------------------------#
# ArT Library
#----------------------------------------------------------------------------------------------------#
# Ensure the art::core library is available for both firmware and tests.
# Strategy (in order):
# 1) Use existing target (superproject already added libArT)
# 2) Use user-provided path: -DLIBART_SOURCE_DIR=/path/to/libArT
# 3) Use local sibling if present (developer convenience)
# 4) Use installed package: find_package(ArT CONFIG)
# 5) Optionally fetch from VCS if -DLIBART_FETCH_URL is provided
# Otherwise: fail with a helpful error

include(FetchContent)

set(_HAVE_LIBART OFF)
if (TARGET art::core OR TARGET art-core)
    set(_HAVE_LIBART ON)
endif ()

if (NOT _HAVE_LIBART)
    if (LIBART_SOURCE_DIR AND EXISTS "${LIBART_SOURCE_DIR}/CMakeLists.txt")
        # Explicit source dir provided by user/CI
        add_subdirectory("${LIBART_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/libArT")
        set(_HAVE_LIBART ON)
    endif ()
endif ()

if (NOT _HAVE_LIBART)
    # Local developer convenience: sibling checkout
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/libArT/CMakeLists.txt")
        add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/dependencies/libArT" "${CMAKE_CURRENT_BINARY_DIR}/libArT")
        set(_HAVE_LIBART ON)
    endif ()
endif ()

if (NOT _HAVE_LIBART)
    # Try an installed package that exports art::core
    find_package(ArT CONFIG QUIET)
    if (TARGET art::core OR TARGET art-core)
        set(_HAVE_LIBART ON)
    endif ()
endif ()

if (NOT _HAVE_LIBART)
    # Optional fetch (only if a URL is explicitly provided)
    if (LIBART_FETCH_URL)
        set(_libart_fetch_tag "${LIBART_FETCH_TAG}")
        if (NOT _libart_fetch_tag)
            # Allow unpinned if user insists; recommend pinning in CI
            set(_libart_fetch_tag "main")
        endif ()
        FetchContent_Declare(
                libArT
                GIT_REPOSITORY "${LIBART_FETCH_URL}"
                GIT_TAG "${_libart_fetch_tag}"
        )
        FetchContent_MakeAvailable(libArT)
        set(_HAVE_LIBART ON)
    endif ()
endif ()

if (NOT _HAVE_LIBART)
    message(FATAL_ERROR "libArT (art::core) not found. Provide one of: \n"
            " - Pre-add the target in a superproject, or\n"
            " - -DLIBART_SOURCE_DIR=/path/to/libArT, or\n"
            " - Install a package that provides ArTConfig.cmake, or\n"
            " - -DLIBART_FETCH_URL=<git url> [-DLIBART_FETCH_TAG=<tag/commit>]\n")
endif ()


if (CMAKE_CROSSCOMPILING)
    if (NOT TARGET ch32v00x-system)
        # Since the source dir is outside of this project tree, provide an explicit
        # binary dir as required by CMake to avoid clobbering this build folder.
        add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/dependencies/ch32v00x-system" "${CMAKE_CURRENT_BINARY_DIR}/ch32v00x-system")
    endif ()


    if (NOT TARGET ch32v00x-art)
        add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/dependencies/ch32v00x-art" "${CMAKE_CURRENT_BINARY_DIR}/ch32v00x-art")
    endif ()
endif()


# Our own include directories
include_directories(
        ${CMAKE_CURRENT_BINARY_DIR}
        src
)

file(GLOB_RECURSE PROJECT_SOURCES
        "src/*.c"
        "src/*.cpp"
)


file(GLOB_RECURSE PROJECT_HEADERS
        "src/*.h"
        "src/*.hpp")

IF (CMAKE_CROSSCOMPILING)

    IF (NOT CMAKE_BUILD_TYPE)
        SET(CMAKE_BUILD_TYPE Release)
        MESSAGE(STATUS "CMAKE_BUILD_TYPE not set, using default: " ${CMAKE_BUILD_TYPE})
    ENDIF ()


    if (TARGET ch32v00x-system)
        art_apply_build_config(art-build-config ch32v00x-system)
    endif ()

    if (TARGET ch32v00x-art)
        art_apply_build_config(art-build-config ch32v00x-art)
    endif ()

    # Configure compile options
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:${CXX_OPTIONS}>")
    add_compile_options("$<$<COMPILE_LANGUAGE:C>:${C_OPTIONS}>")
    add_compile_options("$<$<CONFIG:Debug>:${DEBUG_OPTIONS}>")

    ### Clang-format related stuff ###
    include(ClangFormat)

    # Format the whole project
    clangformat_setup(
            ${PROJECT_SOURCES}
            ${PROJECT_HEADERS}
    )

    ADD_CUSTOM_TARGET(${PROJECT_NAME}.S DEPENDS ${PROJECT_NAME}.elf COMMAND ${CMAKE_OBJDUMP} -C -d ${PROJECT_NAME}.elf > ${PROJECT_NAME}.S)

    include(cmake/examples.cmake)

    add_subdirectory(examples/blink)
    add_subdirectory(examples/basicdebugserial)
    add_subdirectory(examples/connect_interrupt)
    add_subdirectory(examples/debugserial)
    add_subdirectory(examples/debugserial_echo)
    add_subdirectory(examples/fastpin)
    # The USB device driver of ch32v00x-system exists only for CH32V307.
    IF (MCU MATCHES CH32V307_D8C)
        add_subdirectory(examples/usb-loopback)
        add_subdirectory(examples/usb-double-buffer)
        # The clock source check reads RCC registers of the V30x family.
        add_subdirectory(examples/clock-time)
        # hw::CycleCounter exists on CH32V20X and CH32V30X. The example uses the pins of the YD-CH32V307VCT6 board.
        add_subdirectory(examples/cycle-counter)
        # The ADC driver of ch32v00x-system exists for CH32V307 with ADC1 and ADC2.
        add_subdirectory(examples/adc-v30x)
        # The flash example of CH32V307 uses the last two pages of the 256 KB code area.
        add_subdirectory(examples/flash-v30x)
        # The Rcc example checks TIM1 and TIM3 registers of the V30x family.
        add_subdirectory(examples/rcc)
        # The Dma example uses DMA2 and the timers TIM2 and TIM6 of the V30x family.
        add_subdirectory(examples/dma)
        # The timer-pwm example uses TIM10, TIM3, DMA2 and the pins of the YD-CH32V307VCT6 board.
        add_subdirectory(examples/timer-pwm)
        # The spi example uses SPI2, SPI3 (remap), DMA2 and the pins of the YD-CH32V307VCT6 board.
        add_subdirectory(examples/spi)
        # Afio, Exti and GpioInterrupt of the V30x family.
        add_subdirectory(examples/gpio-v30x)
    ENDIF ()
    # CH32V208 has no ADC driver yet.
    IF (NOT MCU MATCHES CH32V208_D8W)
        add_subdirectory(examples/adc-dma)
    ENDIF ()
    add_subdirectory(examples/timer)
    # The CH32V307 has no I2C driver yet. Its flash example is flash-v30x.
    IF (NOT MCU MATCHES CH32V307_D8C)
        add_subdirectory(examples/flash)
        add_subdirectory(examples/i2c-master)
        add_subdirectory(examples/i2c-slave)
    ENDIF ()
else ()
endif ()