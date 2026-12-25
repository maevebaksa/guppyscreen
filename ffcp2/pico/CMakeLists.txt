cmake_minimum_required(VERSION 3.13)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(ffcp2 C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()
add_executable(ffcp2 bridge.c protocol.c)
set_target_properties(ffcp2 PROPERTIES LINKER_LANGUAGE C)
target_compile_definitions(ffcp2 PRIVATE
    PICO_CXX_DISABLE_ALLOCATION_OVERRIDES=1
    PICO_STDIO_USB_DEFAULT_CRLF=0
    PICO_STDIO_USB_ENABLE_RESET_VIA_BAUD_RATE=0
    PICO_STDIO_USB_ENABLE_RESET_VIA_VENDOR_INTERFACE=0)
target_link_libraries(ffcp2 pico_stdlib hardware_spi)
pico_enable_stdio_usb(ffcp2 1)
pico_enable_stdio_uart(ffcp2 0)
pico_add_extra_outputs(ffcp2)
