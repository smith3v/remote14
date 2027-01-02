if(REMOTE14_MODE STREQUAL "interactive")
    set(adapter interactive.cpp wifi_demo.cpp "../../wifi/nvs_store.cpp" "../../wifi/profiles.cpp")
else()
    set(adapter fake.cpp "../../tests/wifi_scenario.cpp" "../../wifi/profiles.cpp")
endif()

idf_component_register(
    SRCS "${adapter}" "../../main/main.cpp" "../../main/memory.cpp"
         "../../dash14/pairing.cpp" "../../ui/view.cpp" "../../ui/wifi_view.cpp" "../../ui/online_view.cpp" "../../core/offline.cpp"
    PRIV_INCLUDE_DIRS "../../wifi" "../../main" "../../ui" "../../core"
    PRIV_REQUIRES lvgl esp_timer nvs_flash mbedtls)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    if(REMOTE14_MODE STREQUAL "interactive")
        target_compile_definitions(${COMPONENT_LIB} PRIVATE REMOTE14_WIFI_DEMO)
        target_include_directories(${COMPONENT_LIB} PRIVATE ".")
    endif()
    include(../../ui/score-font.cmake)
    target_sources(${COMPONENT_LIB} PRIVATE "${REMOTE14_SCORE_FONT}")
endif()
