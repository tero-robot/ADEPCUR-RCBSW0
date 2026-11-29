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

# Board: blackpill = STM32F411CE (default); bluepill = STM32F103C8 and clones
# (CKS32F103C8T6...). Pass it at configure time so the toolchain file picks the
# right CPU flags:  cmake -S . -B build-bluepill -DBOARD=bluepill -DCMAKE_TOOLCHAIN_FILE=...
set(BOARD "blackpill" CACHE STRING "Target board: blackpill | bluepill")
set_property(CACHE BOARD PROPERTY STRINGS blackpill bluepill)

# Comms backend: OFF = USART1 (needs soldered PA9/PA10 + USB-TTL adapter),
# ON = native USB-CDC over the flashing cable (/dev/ttyACM*, via TinyUSB).
option(USE_USB_CDC "Use native USB-CDC (TinyUSB) for comms instead of USART1" OFF)

# Motor backend: ON = hoverboard mainboard (ADEPCUR-HOVER) over USART2 PA2/PA3,
# OFF = L298N H-bridge driven directly (original chassis).
option(USE_HOVERBOARD "Drive the hoverboard ESC over USART2 instead of the L298N" ON)

# Bootloader: ON = app linked at 0x08004200, behind ADEPCUR-BOOT (updatable over
# UART from the ESP32). OFF = standalone app at 0x08000000 (flash via DFU/ST-Link).
option(USE_BOOTLOADER "Link the app behind the ADEPCUR-BOOT UART bootloader" ON)

if(BOARD STREQUAL "bluepill")
    set(MCU_DEFINE STM32F103xB)
    set(BOARD_DEFINES BOARD_BLUEPILL HSE_VALUE=8000000)
    set(FREERTOS_PORT_NAME GCC_ARM_CM3)
    set(LINKER_PREFIX STM32F103C8Tx)
    if(USE_USB_CDC)
        message(FATAL_ERROR "BOARD=bluepill: USB-CDC no está portado (usar USART1, -DUSE_USB_CDC=OFF)")
    endif()
    if(NOT USE_HOVERBOARD)
        message(FATAL_ERROR "BOARD=bluepill: el backend L298N (motor.c) no está portado (usar -DUSE_HOVERBOARD=ON)")
    endif()
elseif(BOARD STREQUAL "blackpill")
    set(MCU_DEFINE STM32F411xE)
    set(BOARD_DEFINES HSE_VALUE=25000000)
    set(FREERTOS_PORT_NAME GCC_ARM_CM4F)
    set(LINKER_PREFIX STM32F411CEUx)
else()
    message(FATAL_ERROR "BOARD desconocida: '${BOARD}' (opciones: blackpill, bluepill)")
endif()

if(USE_BOOTLOADER)
    set(LINKER_SCRIPT ${CMAKE_SOURCE_DIR}/linker/${LINKER_PREFIX}_APP.ld)
else()
    set(LINKER_SCRIPT ${CMAKE_SOURCE_DIR}/linker/${LINKER_PREFIX}_FLASH.ld)
endif()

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
FetchContent_Declare(cmsis_device_f1
    GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis-device-f1.git
    GIT_TAG        v4.3.4
    SOURCE_SUBDIR  no-such-dir
)

# freertos_config carries FreeRTOSConfig.h and the CMSIS headers the port needs.
add_library(freertos_config INTERFACE)
target_include_directories(freertos_config INTERFACE
    ${CMAKE_SOURCE_DIR}/src/config
)
set(FREERTOS_HEAP "4" CACHE STRING "" FORCE)
set(FREERTOS_PORT "${FREERTOS_PORT_NAME}" CACHE STRING "" FORCE)

if(BOARD STREQUAL "bluepill")
    FetchContent_MakeAvailable(freertos_kernel cmsis_core cmsis_device_f1)
    set(CMSIS_DEVICE_DIR ${cmsis_device_f1_SOURCE_DIR})
    set(STARTUP_SRC  ${CMSIS_DEVICE_DIR}/Source/Templates/gcc/startup_stm32f103xb.s)
    set(SYSTEM_SRC   ${CMSIS_DEVICE_DIR}/Source/Templates/system_stm32f1xx.c)
else()
    FetchContent_MakeAvailable(freertos_kernel cmsis_core cmsis_device_f4)
    set(CMSIS_DEVICE_DIR ${cmsis_device_f4_SOURCE_DIR})
    set(STARTUP_SRC  ${CMSIS_DEVICE_DIR}/Source/Templates/gcc/startup_stm32f411xe.s)
    set(SYSTEM_SRC   ${CMSIS_DEVICE_DIR}/Source/Templates/system_stm32f4xx.c)
endif()

set(CMSIS_INCLUDE
    ${cmsis_core_SOURCE_DIR}/CMSIS/Core/Include
    ${CMSIS_DEVICE_DIR}/Include
)

# --- Optional native USB-CDC backend (TinyUSB, OTG-FS / dwc2) ---------------
set(TINYUSB_SRC "")
set(TINYUSB_INCLUDE "")
if(USE_USB_CDC)
    FetchContent_Declare(tinyusb
        GIT_REPOSITORY https://github.com/hathach/tinyusb.git
        GIT_TAG        0.21.0
        SOURCE_SUBDIR  no-such-dir
    )
    FetchContent_MakeAvailable(tinyusb)
    set(TINYUSB_INCLUDE ${tinyusb_SOURCE_DIR}/src)
    set(TINYUSB_SRC
        ${tinyusb_SOURCE_DIR}/src/tusb.c
        ${tinyusb_SOURCE_DIR}/src/common/tusb_fifo.c
        ${tinyusb_SOURCE_DIR}/src/device/usbd.c
        ${tinyusb_SOURCE_DIR}/src/class/cdc/cdc_device.c
        ${tinyusb_SOURCE_DIR}/src/portable/synopsys/dwc2/dcd_dwc2.c
        ${tinyusb_SOURCE_DIR}/src/portable/synopsys/dwc2/dwc2_common.c
    )
endif()

# FreeRTOSConfig.h includes CMSIS device headers (for the priority macros), so
# the config interface needs them on its include path too.
target_include_directories(freertos_config INTERFACE ${CMSIS_INCLUDE})
target_compile_definitions(freertos_config INTERFACE ${MCU_DEFINE} ${BOARD_DEFINES})

# --- Hardware-independent core (shared with the host tests) -----------------
file(GLOB CORE_SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/lib/rover_core/src/*.c)

# --- Firmware executable ----------------------------------------------------
file(GLOB_RECURSE APP_SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.c)
if(USE_HOVERBOARD)
    list(FILTER APP_SRC EXCLUDE REGEX "/drivers/motor\.c$")
else()
    list(FILTER APP_SRC EXCLUDE REGEX "/(drivers/hover_uart|app/hover_service)\.c$")
endif()
# One board file per chip: board.c = Blackpill (F411), board_f103.c = Blue Pill.
if(BOARD STREQUAL "bluepill")
    list(FILTER APP_SRC EXCLUDE REGEX "/board/board\.c$")
else()
    list(FILTER APP_SRC EXCLUDE REGEX "/board/board_f103\.c$")
endif()
if(NOT USE_USB_CDC)
    # usb_cdc.c / usb_descriptors.c are guarded by USE_USB_CDC, but on the Blue
    # Pill they would still pull the F4 USB headers: leave them out entirely.
    list(FILTER APP_SRC EXCLUDE REGEX "/(drivers/usb_cdc|usb/usb_descriptors)\.c$")
endif()

add_executable(rover-firmware
    ${APP_SRC}
    ${CORE_SRC}
    ${SYSTEM_SRC}
    ${STARTUP_SRC}
    ${TINYUSB_SRC}
)

target_include_directories(rover-firmware PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/config
    ${CMAKE_SOURCE_DIR}/lib/rover_core/include
    ${CMSIS_INCLUDE}
    ${TINYUSB_INCLUDE}
)

target_compile_definitions(rover-firmware PRIVATE ${MCU_DEFINE} ${BOARD_DEFINES})
if(USE_USB_CDC)
    target_compile_definitions(rover-firmware PRIVATE USE_USB_CDC)
endif()
if(USE_HOVERBOARD)
    target_compile_definitions(rover-firmware PRIVATE USE_HOVERBOARD)
endif()
if(USE_BOOTLOADER)
    target_compile_definitions(rover-firmware PRIVATE USE_BOOTLOADER)
endif()

target_compile_options(rover-firmware PRIVATE
    -Wall -Wextra
    -ffunction-sections -fdata-sections
    $<$<CONFIG:Debug>:-Og -g3>
    $<$<CONFIG:Release>:-Os>
)

target_link_libraries(rover-firmware PRIVATE freertos_kernel)

target_link_options(rover-firmware PRIVATE
    -T${LINKER_SCRIPT}
    -L${CMAKE_SOURCE_DIR}/linker
    --specs=nano.specs
    --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_BINARY_DIR}/rover-firmware.map
    -Wl,--print-memory-usage
)
set_target_properties(rover-firmware PROPERTIES LINK_DEPENDS "${LINKER_SCRIPT};${CMAKE_SOURCE_DIR}/linker/STM32F411_sections.ld")

# --- Post-build: .bin / .hex + size report ----------------------------------
add_custom_command(TARGET rover-firmware POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:rover-firmware> ${CMAKE_BINARY_DIR}/rover-firmware.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:rover-firmware> ${CMAKE_BINARY_DIR}/rover-firmware.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:rover-firmware>
    COMMENT "Generating .hex/.bin and size report"
)

# --- Release: publish the flashable artifacts into dist/ (tracked in git) ----
# Run intentionally when cutting a release:  cmake --build build --target dist
# so a non-programmer can grab dist/rover-firmware.bin and flash it.
add_custom_target(dist
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/dist
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:rover-firmware> ${CMAKE_SOURCE_DIR}/dist/rover-firmware.elf
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_BINARY_DIR}/rover-firmware.bin ${CMAKE_SOURCE_DIR}/dist/rover-firmware.bin
    DEPENDS rover-firmware
    COMMENT "Publishing flashable artifacts to dist/"
)
