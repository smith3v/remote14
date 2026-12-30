idf_component_register(
    SRCS "main.cpp" "memory.cpp" "board.cpp" "panel.cpp" "../ui/view.cpp" "../core/offline.cpp"
    PRIV_INCLUDE_DIRS "." "../ui" "../core"
    PRIV_REQUIRES esp_app_format lvgl esp_timer esp_driver_gpio esp_driver_i2c esp_driver_spi esp_lcd)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    if(REMOTE14_SELFTEST)
        target_sources(${COMPONENT_LIB} PRIVATE "../selftest/device.cpp")
        target_compile_definitions(${COMPONENT_LIB} PRIVATE REMOTE14_SELFTEST=1)
    elseif(REMOTE14_TOUCH_TRACE)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE REMOTE14_TOUCH_TRACE=1)
    endif()
    include(../ui/score-font.cmake)
    target_sources(${COMPONENT_LIB} PRIVATE "${REMOTE14_SCORE_FONT}")
endif()
