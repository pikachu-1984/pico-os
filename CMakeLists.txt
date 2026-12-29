
cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2_w CACHE STRING "Target board")
set(PICO_PLATFORM rp2350-riscv CACHE STRING "Target platform")
set(PICO_CLIB picolibc CACHE STRING "C library")

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(pico_os C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Debian/Raspberry Pi OS Picolibc integration
add_compile_options(--specs=picolibc.specs)
add_link_options(--specs=picolibc.specs)

pico_sdk_init()

add_executable(pico_os
    kernel/main.c
    kernel/shell.c
    drivers/uart.c
    drivers/led.c
    drivers/timer.c
    kernel/panic.c
    kernel/trap.c
    kernel/heap.c
    kernel/task.c
    kernel/softirq.c
    arch/riscv/context.S
    arch/riscv/context_test.S
    arch/riscv/softirq.S
)

target_include_directories(pico_os PRIVATE include)

target_link_libraries(pico_os
    pico_stdlib
    hardware_uart
    hardware_gpio
    hardware_watchdog
    pico_cyw43_arch_none
    pico_time
    hardware_sync
    hardware_exception
    hardware_irq
)

target_compile_options(pico_os PRIVATE
    -Wall
    -Wextra
    -Og
    -g3
)

pico_enable_stdio_usb(pico_os 0)
pico_enable_stdio_uart(pico_os 0)

pico_add_extra_outputs(pico_os)

