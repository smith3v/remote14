idf_component_register(
    SRCS "main.cpp" "scanner.cpp" "service_probe.cpp" "dash14_http.cpp" "dash14_pairing.cpp" "dash14_match.cpp" "../dash14/match_client.cpp" "../dash14/pairing.cpp" "../wifi/nvs_store.cpp" "../wifi/profiles.cpp" "memory.cpp" "board.cpp" "panel.cpp" "../ui/view.cpp" "../ui/wifi_view.cpp" "../ui/online_view.cpp" "../core/offline.cpp"
    PRIV_INCLUDE_DIRS "../ui" "../core" "../wifi"
    PRIV_REQUIRES nvs_flash nvs_sec_provider efuse mbedtls json esp_wifi esp_http_client esp_netif esp_event lvgl esp_timer esp_driver_gpio esp_driver_i2c esp_driver_spi esp_lcd)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(REMOTE14_DASH14_ORIGIN "" CACHE STRING "HTTPS origin for the Dash14 connectivity probe")
    if(NOT REMOTE14_DASH14_ORIGIN STREQUAL "" AND
       NOT REMOTE14_DASH14_ORIGIN MATCHES "^https://[A-Za-z0-9][A-Za-z0-9.-]*(:[0-9]+)?$")
        message(FATAL_ERROR "REMOTE14_DASH14_ORIGIN must be an HTTPS origin with no path")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE REMOTE14_DEVICE_SCAN
        REMOTE14_DASH14_ORIGIN="${REMOTE14_DASH14_ORIGIN}")
    if(REMOTE14_TOUCH_TRACE)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE REMOTE14_TOUCH_TRACE=1)
    endif()
    include(../ui/score-font.cmake)
    target_sources(${COMPONENT_LIB} PRIVATE "${REMOTE14_SCORE_FONT}")
endif()
