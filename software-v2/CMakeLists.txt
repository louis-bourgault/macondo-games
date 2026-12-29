cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD ferretboard CACHE STRING "Target board")
set(PICO_BOARD_HEADER_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/boards"
    CACHE PATH "Extra Pico board-header directories")

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(ferretboard_v2 C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()
add_compile_definitions(PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64)
set(MP_EMBED_DIR "$ENV{HOME}/src/micropython/examples/embedding/micropython_embed")
set(MP_DIR "$ENV{HOME}/src/micropython")

# The embedding tree's generated roots predate the REPL sources added below.
set(MICROPY_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/micropython")
set(MICROPY_EMBED_ROOT_POINTERS "${MP_EMBED_DIR}/genhdr/root_pointers.h")
set(MICROPY_ROOT_POINTERS "${MICROPY_GENERATED_INCLUDE_DIR}/genhdr/root_pointers.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MICROPY_EMBED_ROOT_POINTERS}")
file(MAKE_DIRECTORY "${MICROPY_GENERATED_INCLUDE_DIR}/genhdr")
file(READ "${MICROPY_EMBED_ROOT_POINTERS}" MICROPY_ROOT_POINTERS_CONTENT)
if(NOT MICROPY_ROOT_POINTERS_CONTENT MATCHES "repl_line")
    string(APPEND MICROPY_ROOT_POINTERS_CONTENT
        "\n#if MICROPY_REPL_EVENT_DRIVEN\nvstr_t * repl_line;\n#endif\n")
endif()
if(NOT MICROPY_ROOT_POINTERS_CONTENT MATCHES "readline_hist")
    string(APPEND MICROPY_ROOT_POINTERS_CONTENT
        "\n#if MICROPY_USE_READLINE\nconst char * readline_hist[MICROPY_READLINE_HISTORY_SIZE];\n#endif\n")
endif()
file(WRITE "${MICROPY_ROOT_POINTERS}" "${MICROPY_ROOT_POINTERS_CONTENT}")

file(GLOB_RECURSE MICROPYTHON_SOURCES "${MP_EMBED_DIR}/*.c")
# add_compile_options(-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/=) #removes the paths from my computer (previously, my Mac path was in the binary, which uses too much space and is privacy concern)
add_library(micropython STATIC ${MICROPYTHON_SOURCES})
target_include_directories(micropython BEFORE PUBLIC "${MICROPY_GENERATED_INCLUDE_DIR}")
target_include_directories(micropython PUBLIC
    "${MP_EMBED_DIR}"
    "${MP_EMBED_DIR}/port"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    src
    lib/littlefs
)
add_executable(ferret
    src/main.c
    src/display.c
    src/input.c
    src/mp.c
    src/program.c
    src/fs.c
    src/mphalport.c
    
    lib/littlefs/lfs.c
    lib/littlefs/lfs_util.c

    #the repl things
    # "${MP_DIR}/shared/runtime/repl.c"
    "${MP_DIR}/shared/runtime/pyexec.c"
    # "${MP_DIR}/shared/runtime/event.c"
    "${MP_DIR}/shared/readline/readline.c"
    "${MP_DIR}/shared/runtime/interrupt_char.c"
    "${MP_DIR}/shared/runtime/stdout_helpers.c"

)
target_include_directories(ferret BEFORE PRIVATE "${MICROPY_GENERATED_INCLUDE_DIR}")
target_include_directories(ferret PRIVATE "${MP_DIR}")

pico_define_boot_stage2(generic_boot2 ${PICO_SDK_PATH}/src/rp2040/boot_stage2/boot2_generic_03h.S)
pico_set_boot_stage2(ferret generic_boot2)


target_link_libraries(ferret
    pico_stdlib
    pico_flash
    hardware_spi
    hardware_dma
    hardware_flash
    hardware_sync
    micropython
)

pico_enable_stdio_usb(ferret 1)
pico_enable_stdio_uart(ferret 0)
pico_add_extra_outputs(ferret)
