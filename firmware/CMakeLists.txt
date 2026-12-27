cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "vendor/lvgl")
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(remote14)

if(NOT IDF_TARGET STREQUAL "esp32c6" OR CONFIG_SPIRAM)
    message(FATAL_ERROR "Remote14 requires ESP32-C6 without PSRAM")
endif()
