# frank-mac — classic Macintosh emulator (Mini vMac) for RP2350 boards
# SPDX-License-Identifier: GPL-2.0-only
#
# ./build.sh [BOARD] [-hid] [-pio]   (BOARD: M2 Z0; FRANK_SDK may point at another frank-sdk)
#   default: the USB CDC console on the native port (keys and mouse from the
#            console: the bench); -hid: the native port is the USB host for
#            the keyboard and mouse (Z0: both its ports), the release image,
#            no console;
#   -pio: HDMI by PIO in place of the HSTX (640x480 only).
cmake_minimum_required(VERSION 3.19)

set(FRANK_BOARD "M2" CACHE STRING "Board: M2 Z0")
option(MAC_USB_HID "Native USB is the keyboard/mouse host (no console)" OFF)
set(MAC_TEST_BOOTSEL_S "" CACHE STRING "Bench: back to BOOTSEL after this many seconds (an image with no console)")
set(MAC_WELCOME_MS "" CACHE STRING "The welcome screen's shortest time from power-on, ms (default 3000)")
if(NOT DEFINED FRANK_CONSOLE)
    if(MAC_USB_HID)
        set(FRANK_CONSOLE none CACHE STRING "Console: usb, uart or none")
    else()
        set(FRANK_CONSOLE usb CACHE STRING "Console: usb, uart or none")
    endif()
endif()
# the USB host for the keyboard and mouse: with no console (-hid) the native
# port where it is a host, both ports on the PiZero (native and PIO-USB),
# PIO-USB where the native port is a device (FN, FZ, AF); with the console on
# the native port, PIO-USB where the board has it (FN, FZ, AF, Z0), else none
if(NOT DEFINED FRANK_USB_HOST)
    if(FRANK_BOARD MATCHES "^(FN|FZ|AF)$")
        set(_host pio)
    elseif(FRANK_BOARD STREQUAL "Z0")
        if(MAC_USB_HID)
            set(_host both)
        else()
            set(_host pio)
        endif()
    elseif(MAC_USB_HID)
        set(_host native)
    else()
        set(_host none)
    endif()
    set(FRANK_USB_HOST ${_host} CACHE STRING "USB host: native, pio, both or none")
endif()
set(FRANK_VIDEO_OUT "hdmi" CACHE STRING "Video output: hdmi")

if(NOT FRANK_SDK)
    set(FRANK_SDK ${CMAKE_CURRENT_LIST_DIR}/frank-sdk)
endif()
include(${FRANK_SDK}/cmake/board.cmake)
# HDMI by PIO (frank-sdk's hdmi_pio, as frank-neogeo's PIO build) on a board
# whose HDMI is PIO's, or on an HSTX board when asked (-DFRANK_HDMI_BACKEND=pio,
# ./build.sh M2 -pio): 640x480 only, rows of the Mac's own colour numbers on
# its palette (display.c)
if(FRANK_BOARD_VIDEO_BACKEND STREQUAL "pio")
    set(MAC_VIDEO_PIO 1)
    set(MAC_FW_SUFFIX "")
elseif(FRANK_HDMI_BACKEND STREQUAL "pio")
    set(MAC_VIDEO_PIO 1)
    set(MAC_FW_SUFFIX "-pio")
else()
    set(MAC_VIDEO_PIO 0)
    set(MAC_FW_SUFFIX "")
endif()
include(${FRANK_SDK_DIR}/pico_sdk_import.cmake)

project(frank_mac C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

add_subdirectory(${FRANK_SDK_DIR} frank-sdk)

file(READ ${CMAKE_CURRENT_LIST_DIR}/version.txt FW_VERSION)
string(STRIP "${FW_VERSION}" FW_VERSION)

# every machine: Mini vMac compiled once per variant, its symbols local
include(cmake/mac_variants.cmake)
mac_variants(MAC_OBJS)

add_executable(frank_mac
    src/board/main.c
    src/board/display.c
    src/board/disk.c
    src/board/input.c
    src/board/sound.c
    src/board/ui.c
    src/board/settings.c
    src/board/speed.c
    src/board/ui_draw.c
    src/board/macgfx.c
    src/board/macart.c
    src/machines.c
    src/keymap.c
    ${MAC_OBJS}
)
target_include_directories(frank_mac PRIVATE src src/board)
target_compile_definitions(frank_mac PRIVATE
    FW_NAME="frank-mac" FW_VERSION="${FW_VERSION}"
    FRANK_CPU_MHZ=504 FRANK_VREG=VREG_VOLTAGE_1_65
    FRANK_PSRAM_MHZ=66 FRANK_FLASH_MHZ=66   # the safe memory clocks; the settings' (126 / 126) from speed.c
    PSXV_MAX_W=1024                 # the 1024x768 mode (frank-sdk psx_video)
    FRANK_AUDIO_RING=2048 FRANK_HDMI_AUDIO_RING=2048
    MAC_USB_HID=$<BOOL:${MAC_USB_HID}>
    MAC_VIDEO_PIO=${MAC_VIDEO_PIO}
    MAC_BOARD="${FRANK_BOARD}"
    MH_OVERLAY=1                    # machines.c: the machines' SRAM overlay
    $<$<BOOL:${MAC_TEST_BOOTSEL_S}>:MAC_TEST_BOOTSEL_S=${MAC_TEST_BOOTSEL_S}>
    $<$<BOOL:${MAC_WELCOME_MS}>:MAC_WELCOME_MS=${MAC_WELCOME_MS}>
    SDCARD_CLK_FAST_MHZ=42          # the card's SPI: the fastest even divider under 42 that passes
    FRANK_CORE1_STACK=4096          # core 1: the picture's IRQ only (280 bytes used, stat)
)
target_compile_options(frank_mac PRIVATE -O2 -ffunction-sections -fdata-sections
    -Wall -Wno-unused-function)
target_link_libraries(frank_mac frank_video frank_audio frank_storage frank_input frank_flash
    pico_stdlib pico_multicore hardware_dma hardware_irq)
if(MAC_USB_HID)
    frank_firmware(frank_mac NAME frank-mac${MAC_FW_SUFFIX}-hid)
else()
    frank_firmware(frank_mac NAME frank-mac${MAC_FW_SUFFIX})
endif()
# core 0's stack 16 KB (2.6 KB used, stat): the SRAM for the Mac II's 300 KB
# screen with PIO-USB's code in SRAM too (Z0)
frank_linker_script(frank_mac STACK_KB 16)
# the machines' fast part: one SRAM overlay after .data (cmake/mac_variants.cmake)
frank_linker_fragments(frank_mac ${MAC_LD_DIR})
