if(REMOTE14_MODE STREQUAL "interactive")
    set(adapter interactive.cpp)
elseif(REMOTE14_MODE STREQUAL "selftest")
    set(adapter automated.cpp "../../selftest/device.cpp")
else()
    set(adapter fake.cpp)
endif()

idf_component_register(
    SRCS "${adapter}" "../../main/main.cpp" "../../main/memory.cpp"
         "../../ui/view.cpp" "../../core/offline.cpp"
    PRIV_INCLUDE_DIRS "../../main" "../../ui" "../../core"
    PRIV_REQUIRES lvgl esp_timer)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    if(REMOTE14_MODE STREQUAL "selftest")
        target_compile_definitions(${COMPONENT_LIB} PRIVATE REMOTE14_SELFTEST=1 REMOTE14_EMULATED=1)
    endif()
    include(../../ui/score-font.cmake)
    target_sources(${COMPONENT_LIB} PRIVATE "${REMOTE14_SCORE_FONT}")
endif()
