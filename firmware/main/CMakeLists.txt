idf_component_register(
    SRCS "main.cpp" "scanner.cpp" "../wifi/nvs_store.cpp" "../wifi/profiles.cpp" "memory.cpp" "board.cpp" "panel.cpp" "../ui/view.cpp" "../ui/wifi_view.cpp" "../core/offline.cpp"
    PRIV_INCLUDE_DIRS "../ui" "../core" "../wifi"
    PRIV_REQUIRES nvs_flash nvs_sec_provider efuse mbedtls esp_wifi esp_netif esp_event lvgl esp_timer esp_driver_gpio esp_driver_i2c esp_driver_spi esp_lcd)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE REMOTE14_DEVICE_SCAN)
    if(REMOTE14_TOUCH_TRACE)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE REMOTE14_TOUCH_TRACE=1)
    endif()
    include(../ui/score-font.cmake)
    target_sources(${COMPONENT_LIB} PRIVATE "${REMOTE14_SCORE_FONT}")
endif()
