# The game is the shared code in ../../core and ../../draw.
set(GAME "${CMAKE_CURRENT_LIST_DIR}/../..")
# Not in ESP-IDF's first pass, which only collects requirements.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    file(GLOB game_srcs CONFIGURE_DEPENDS "${GAME}/core/*.c" "${GAME}/draw/*.c")
    # The large tables go in deflated: tools/squeeze.py writes one file in place of these three.
    set(large "${GAME}/draw/sprites.c" "${GAME}/draw/sounds.c" "${GAME}/draw/font.c")
    list(FILTER game_srcs EXCLUDE REGEX "/draw/(sprites|sounds|font)\\.c$")
    set(squeezed "${CMAKE_CURRENT_BINARY_DIR}/squeezed.c")
    idf_build_get_property(python PYTHON)
    add_custom_command(OUTPUT "${squeezed}"
        COMMAND ${python} -B "${GAME}/tools/squeeze.py" "${GAME}/draw" "${squeezed}"
        DEPENDS "${GAME}/tools/squeeze.py" ${large} "${GAME}/draw/sprites.h" "${GAME}/draw/sounds.h" "${GAME}/draw/font.h"
        VERBATIM)
    list(APPEND game_srcs "${squeezed}")
endif()

idf_component_register(
    LDFRAGMENTS linker.lf
    SRCS "app_main.c" "app_ao.c" "pack.c" "sense.c" "sound.c" "store.c" "trace.c" ${game_srcs}
    INCLUDE_DIRS "." "${GAME}/core" "${GAME}/draw"
    REQUIRES kode
    PRIV_REQUIRES kscreen esp_timer
)
