cmake_minimum_required(VERSION 3.13)

include(
    $ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake
    )

project(pio_st7789_lcd C CXX ASM)

set(PICO_BOARD pico2)
pico_sdk_init()

add_executable(pio_st7789_lcd)

pico_generate_pio_header(pio_st7789_lcd ${CMAKE_CURRENT_LIST_DIR}/st7789_lcd.pio)

target_sources(pio_st7789_lcd PRIVATE st7789.c)

target_link_libraries(pio_st7789_lcd PRIVATE pico_stdlib pico_rand hardware_pio hardware_interp)
pico_add_extra_outputs(pio_st7789_lcd)

