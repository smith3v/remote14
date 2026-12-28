# The npm archive bundles the converter and its dependencies.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
find_program(REMOTE14_NODE NAMES node nodejs)
if(NOT REMOTE14_NODE)
    message(FATAL_ERROR "Run make setup and make test-sim from the repository root, or set REMOTE14_NODE.")
endif()
FetchContent_Declare(lv_font_conv
    URL https://registry.npmjs.org/lv_font_conv/-/lv_font_conv-1.5.3.tgz
    URL_HASH SHA256=9f64fb8eb553dbab1990402eae74afbafd80b4f39a8314a01484083b6ed1000d)
FetchContent_MakeAvailable(lv_font_conv)

set(converter "${lv_font_conv_SOURCE_DIR}/lv_font_conv.js")
set(typeface "${CMAKE_CURRENT_LIST_DIR}/../vendor/lvgl/demos/multilang/assets/fonts/Montserrat-Bold.ttf")
set(REMOTE14_SCORE_FONT "${CMAKE_CURRENT_BINARY_DIR}/remote14_score.c")
add_custom_command(
    OUTPUT "${REMOTE14_SCORE_FONT}"
    COMMAND "${REMOTE14_NODE}" "${converter}" --font "${typeface}"
            --size 130 --bpp 4 --format lvgl --no-compress --no-prefilter
            -r 0x30-0x39 -o remote14_score.c
    DEPENDS "${converter}" "${typeface}" "${CMAKE_CURRENT_LIST_FILE}"
    VERBATIM)
