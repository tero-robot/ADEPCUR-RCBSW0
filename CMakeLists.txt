cmake_minimum_required(VERSION 3.20)

# ---------------------------------------------------------------------------
# ROVER 2026 firmware — STM32F411CE (Blackpill), FreeRTOS, bare-metal drivers.
#
# Build (requires arm-none-eabi-gcc and internet the first time, to fetch
# FreeRTOS-Kernel + CMSIS via FetchContent):
#
#     cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake
#     cmake --build build
#
# Produces build/rover-firmware.elf/.bin/.hex.
#
# The hardware-independent core (lib/rover_core) is also unit-tested on the
# host — see tests/ and the README. That is a *separate*, native build.
# ---------------------------------------------------------------------------
project(rover-firmware C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(MCU_DEFINE STM32F411xE)
set(LINKER_SCRIPT ${CMAKE_SOURCE_DIR}/linker/STM32F411CEUx_FLASH.ld)

# --- Pinned third-party dependencies (fetched on first configure) ----------
include(FetchContent)

FetchContent_Declare(freertos_kernel
    GIT_REPOSITORY https://github.com/FreeRTOS/FreeRTOS-Kernel.git
    GIT_TAG        V11.1.0
)

# CMSIS-Core (Cortex-M headers) and the ST device pack (register defs + startup
# + system file). SOURCE_SUBDIR points at a directory with no CMakeLists so
# FetchContent only downloads them instead of trying to build them.
FetchContent_Declare(cmsis_core
    GIT_REPOSITORY https://github.com/ARM-software/CMSIS_5.git
    GIT_TAG        5.9.0
    SOURCE_SUBDIR  no-such-dir
)
FetchContent_Declare(cmsis_device_f4
    GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis-device-f4.git
    GIT_TAG        v2.6.9
    SOURCE_SUBDIR  no-such-dir
)

# freertos_config carries FreeRTOSConfig.h and the CMSIS headers the port needs.
add_library(freertos_config INTERFACE)
target_include_directories(freertos_config INTERFACE
    ${CMAKE_SOURCE_DIR}/src/config
)
set(FREERTOS_HEAP "4" CACHE STRING "" FORCE)
set(FREERTOS_PORT "GCC_ARM_CM4F" CACHE STRING "" FORCE)

FetchContent_MakeAvailable(freertos_kernel cmsis_core cmsis_device_f4)

set(CMSIS_INCLUDE
    ${cmsis_core_SOURCE_DIR}/CMSIS/Core/Include
    ${cmsis_device_f4_SOURCE_DIR}/Include
)
set(STARTUP_SRC  ${cmsis_device_f4_SOURCE_DIR}/Source/Templates/gcc/startup_stm32f411xe.s)
set(SYSTEM_SRC   ${cmsis_device_f4_SOURCE_DIR}/Source/Templates/system_stm32f4xx.c)

# FreeRTOSConfig.h includes CMSIS device headers (for the priority macros), so
# the config interface needs them on its include path too.
target_include_directories(freertos_config INTERFACE ${CMSIS_INCLUDE})
target_compile_definitions(freertos_config INTERFACE ${MCU_DEFINE})

# --- Hardware-independent core (shared with the host tests) -----------------
file(GLOB CORE_SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/lib/rover_core/src/*.c)

# --- Firmware executable ----------------------------------------------------
file(GLOB_RECURSE APP_SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.c)

add_executable(rover-firmware
    ${APP_SRC}
    ${CORE_SRC}
    ${SYSTEM_SRC}
    ${STARTUP_SRC}
)

target_include_directories(rover-firmware PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/config
    ${CMAKE_SOURCE_DIR}/lib/rover_core/include
    ${CMSIS_INCLUDE}
)

target_compile_definitions(rover-firmware PRIVATE ${MCU_DEFINE} HSE_VALUE=25000000)

target_compile_options(rover-firmware PRIVATE
    -Wall -Wextra
    -ffunction-sections -fdata-sections
    $<$<CONFIG:Debug>:-Og -g3>
    $<$<CONFIG:Release>:-Os>
)

target_link_libraries(rover-firmware PRIVATE freertos_kernel)

target_link_options(rover-firmware PRIVATE
    -T${LINKER_SCRIPT}
    --specs=nano.specs
    --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_BINARY_DIR}/rover-firmware.map
    -Wl,--print-memory-usage
)
set_target_properties(rover-firmware PROPERTIES LINK_DEPENDS ${LINKER_SCRIPT})

# --- Post-build: .bin / .hex + size report ----------------------------------
add_custom_command(TARGET rover-firmware POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:rover-firmware> ${CMAKE_BINARY_DIR}/rover-firmware.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:rover-firmware> ${CMAKE_BINARY_DIR}/rover-firmware.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:rover-firmware>
    COMMENT "Generating .hex/.bin and size report"
)
