cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "../vendor/lvgl")
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(remote14_qemu)

if(NOT IDF_TARGET STREQUAL "esp32c6" OR CONFIG_SPIRAM OR NOT CONFIG_ESP_CONSOLE_UART_DEFAULT)
    message(FATAL_ERROR "The smoke image requires ESP32-C6, internal RAM and UART0")
endif()
