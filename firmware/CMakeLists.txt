cmake_minimum_required(VERSION 3.13)

# Pinned dependencies fetched by scripts/setup.py (see deps.lock).
# deps/ lives next to this file (firmware/deps); CMAKE_CURRENT_LIST_DIR is firmware/.
get_filename_component(FIRMWARE_ROOT "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
set(PICO_SDK_PATH "${FIRMWARE_ROOT}/deps/pico-sdk")
set(PICO_TINYUSB_PATH "${FIRMWARE_ROOT}/deps/tinyusb")
set(PICO_PIO_USB_PATH "${FIRMWARE_ROOT}/deps/Pico-PIO-USB")
set(PICO_BOARD waveshare_rp2350_usb_a)
set(PICO_PLATFORM rp2350)
# picotool lives under the tools dir: <firmware>/.tools by default, or PS5_ADAPTER_TOOLS
# (same override as scripts/common.py; on Windows the tools dir must not contain spaces).
set(_ps5_tools "$ENV{PS5_ADAPTER_TOOLS}")
if(_ps5_tools STREQUAL "")
    set(_ps5_tools "${FIRMWARE_ROOT}/.tools")
endif()
if(NOT DEFINED picotool_DIR AND EXISTS "${_ps5_tools}/picotool/picotool")
    set(picotool_DIR "${_ps5_tools}/picotool/picotool")
endif()

include(pico_sdk_import.cmake)

# Clock and voltage: 120 MHz on the RP2350 (VCO 1200 MHz / postdiv 5 / postdiv 2).
# Pico-PIO-USB needs a multiple of 12 MHz; 120 MHz is what Waveshare's own
# host+device demo uses on this board and leaves headroom under the 150 MHz max.
# PLL_USB stays at the SDK default (1200/5/5 = 48 MHz) for the native USB PHY.
# PICO_FLASH_SPI_CLKDIV is left to the board header (3 for the W25Q16 on this board).
add_compile_definitions(
    SYS_CLK_HZ=120000000
    PLL_SYS_VCO_FREQ_HZ=1200000000
    PLL_SYS_POSTDIV1=5
    PLL_SYS_POSTDIV2=2
    SYS_CLK_VREG_VOLTAGE_AUTO_ADJUST=1
    SYS_CLK_VREG_VOLTAGE_MIN=VREG_VOLTAGE_1_15
    # GP0/GP1 are host port B: keep the SDK's default UART (0/1) away from them.
    # stdio UART is disabled anyway; these pins are simply never used.
    PICO_DEFAULT_UART_TX_PIN=28
    PICO_DEFAULT_UART_RX_PIN=29
)

project(ps5_wheel_adapter C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

set(ADAPTER_SOURCES
    src/main.c
    src/usb_descriptors.c
    src/auth.c
    src/crc32.c
    src/devices.c
    src/diag.c
    src/g29.c
    src/hid_desc.c
    src/input_map.c
    src/ffb.c
)

function(add_adapter_variant TARGET BENCH FFB)
    add_executable(${TARGET} ${ADAPTER_SOURCES})
    target_include_directories(${TARGET} PRIVATE src config)
    target_compile_definitions(${TARGET} PRIVATE ADAPTER_BENCH=${BENCH} ADAPTER_FFB=${FFB})
    target_compile_options(${TARGET} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    target_link_libraries(${TARGET}
        pico_stdlib
        hardware_flash
        hardware_watchdog
        tinyusb_device
        tinyusb_host
        tinyusb_pico_pio_usb
    )
    # Whole image runs from SRAM: flash log writes cannot stall USB interrupts.
    pico_set_binary_type(${TARGET} copy_to_ram)
    pico_enable_stdio_uart(${TARGET} 0)
    pico_enable_stdio_usb(${TARGET} 0)
    pico_add_extra_outputs(${TARGET})
endfunction()

add_adapter_variant(ps5_adapter_console 0 1)        # for the PS5, force feedback on (capped)
add_adapter_variant(ps5_adapter_console_noffb 0 0)  # for the PS5, no torque to the wheelbase
add_adapter_variant(ps5_adapter_bench 1 1)          # PC bench only: CDC diagnostics port + FFB self-test

# Trial build: presents a Logitech G PRO with TRUEFORCE instead of the G29 (src/gpro.h).
set(ADAPTER_SOURCES_G29 ${ADAPTER_SOURCES})
list(REMOVE_ITEM ADAPTER_SOURCES src/usb_descriptors.c)
list(APPEND ADAPTER_SOURCES src/gpro.c src/gpro_desc.c src/gpro_usb.c)
add_adapter_variant(ps5_adapter_gpro 0 1)
target_compile_definitions(ps5_adapter_gpro PRIVATE ADAPTER_GPRO=1)
set(ADAPTER_SOURCES ${ADAPTER_SOURCES_G29})
