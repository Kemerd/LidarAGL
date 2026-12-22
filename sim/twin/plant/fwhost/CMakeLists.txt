# =============================================================================
#  lidaragl_fwhost  -  the UNMODIFIED LidarAGL flight firmware on a PC host
# -----------------------------------------------------------------------------
#  Builds the 13 registered firmware sources from firmware/esp32s3_lidaragl/main
#  exactly as main/CMakeLists.txt registers them (no UNIT_TEST), against the
#  shim headers in shim/, plus the deterministic FreeRTOS/peripheral host in
#  src/. Two variants, one per value of the light-sleep switch that
#  main/CMakeLists.txt forwards. The flown v1.65 image was configured with
#  SLEEP_MODE_ENABLE=0, which is also config.h's default since D-070:
#
#      lidaragl_fwhost_sleep0   SLEEP_MODE_ENABLE=0 (the flown image, the default)
#      lidaragl_fwhost_sleep1   SLEEP_MODE_ENABLE=1 (the opt-in sleep-on build)
#      lidaragl_fwhost          alias of lidaragl_fwhost_sleep0
#
#  Compiler: LLVM clang for x86_64-pc-windows-msvc, chosen explicitly below.
#  It is the only Windows compiler here that accepts the firmware's GNU C23
#  (-std=gnu23, GNU attributes) and the MSVC-style data_seg pragmas the reset
#  model relies on. Configure:
#
#      cmake -G Ninja -S sim/twin/plant/fwhost -B <build>
#      cmake --build <build>
#      ctest --test-dir <build> -V
# =============================================================================
cmake_minimum_required(VERSION 3.20)

# -----------------------------------------------------------------------------
#  Compiler selection (before project()). An explicit -DCMAKE_C_COMPILER wins,
#  but it must still be Clang (checked after project()).
# -----------------------------------------------------------------------------
if(NOT CMAKE_C_COMPILER)
    find_program(FWHOST_CLANG NAMES clang
                 PATHS "$ENV{ProgramW6432}/LLVM/bin" "C:/Program Files/LLVM/bin"
                 NO_DEFAULT_PATH REQUIRED)
    get_filename_component(FWHOST_LLVM_BIN "${FWHOST_CLANG}" DIRECTORY)
    set(CMAKE_C_COMPILER   "${FWHOST_CLANG}" CACHE FILEPATH "C compiler (LLVM clang)" FORCE)
    set(CMAKE_ASM_COMPILER "${FWHOST_CLANG}" CACHE FILEPATH "ASM compiler (LLVM clang)" FORCE)
    # CMake's Windows-Clang platform module insists on a resource compiler.
    set(CMAKE_RC_COMPILER  "${FWHOST_LLVM_BIN}/llvm-rc.exe" CACHE FILEPATH "RC compiler (LLVM)" FORCE)
endif()

project(lidaragl_fwhost LANGUAGES C ASM)

if(NOT WIN32 OR NOT CMAKE_C_COMPILER_ID STREQUAL "Clang"
   OR NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
    # clang-cl (the MSVC-style driver) rejects the GNU driver flags used below.
    message(FATAL_ERROR "fwhost needs the GNU-driver LLVM clang on Windows "
                        "(got ${CMAKE_C_COMPILER_ID} '${CMAKE_C_COMPILER}', "
                        "frontend '${CMAKE_C_COMPILER_FRONTEND_VARIANT}')")
endif()
message(STATUS "fwhost: compiler ${CMAKE_C_COMPILER} (${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION})")

# -----------------------------------------------------------------------------
#  Paths
# -----------------------------------------------------------------------------
get_filename_component(FWH_REPO "${CMAKE_CURRENT_SOURCE_DIR}/../../../.." ABSOLUTE)
#  The firmware folder defaults to this repository's; -DFWH_FW_DIR=<folder>
#  points the host at another tree laid out the same way (a staged tag).
if(NOT FWH_FW_DIR)
    set(FWH_FW_DIR "${FWH_REPO}/firmware/esp32s3_lidaragl")
endif()
set(FWH_MAIN_DIR "${FWH_FW_DIR}/main")
set(FWH_CLIP_DIR "${FWH_FW_DIR}/assets/clips")
if(NOT EXISTS "${FWH_MAIN_DIR}/app_main.c")
    message(FATAL_ERROR "firmware sources not found at ${FWH_MAIN_DIR}")
endif()

# -----------------------------------------------------------------------------
#  The partition table: the firmware's own partitions.csv (cmake/partitions.cmake),
#  so v1.70's updater layout and v1.65's single-app layout each get theirs.
#  -DFWH_PARTITIONS_CSV=<file> overrides it (a tree that keeps it elsewhere).
# -----------------------------------------------------------------------------
if(NOT FWH_PARTITIONS_CSV)
    set(FWH_PARTITIONS_CSV "${FWH_FW_DIR}/partitions.csv")
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/partitions.cmake")
set(FWH_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/gen")
fwh_gen_partitions("${FWH_PARTITIONS_CSV}" "${FWH_GEN_DIR}/fwh_partitions.h" FWH_UPDATER_LAYOUT)
message(STATUS "fwhost: partition table ${FWH_PARTITIONS_CSV} (updater layout: ${FWH_UPDATER_LAYOUT})")

#  v1.70 (updater layout): the boot record shared by the bootloader, the updater
#  and the flight program, and the updater's own decision code, which the boot
#  chain model runs (src/fwh_ota.c). Both live beside the flight firmware.
set(FWH_UPD_DIR "${FWH_FW_DIR}/../esp32s3_lidaragl_updater")
if(FWH_UPDATER_LAYOUT)
    foreach(_f IN ITEMS "${FWH_UPD_DIR}/shared/boot_handoff.h" "${FWH_UPD_DIR}/main/upd_logic.h"
                        "${FWH_UPD_DIR}/main/upd_logic.c")
        if(NOT EXISTS "${_f}")
            message(FATAL_ERROR "fwhost: the updater layout needs ${_f}")
        endif()
    endforeach()
endif()

# The SRCS list of main/CMakeLists.txt, in its order.
set(FWH_FW_SOURCES
    "${FWH_MAIN_DIR}/app_main.c"
    "${FWH_MAIN_DIR}/sensor_profile.c"
    "${FWH_MAIN_DIR}/lwnx.c"
    "${FWH_MAIN_DIR}/sf30c.c"
    "${FWH_MAIN_DIR}/robust.c"
    "${FWH_MAIN_DIR}/range_filter.c"
    "${FWH_MAIN_DIR}/boot_buffer.c"
    "${FWH_MAIN_DIR}/state_machine.c"
    "${FWH_MAIN_DIR}/audio_math.c"
    "${FWH_MAIN_DIR}/audio.c"
    "${FWH_MAIN_DIR}/callouts.c"
    "${FWH_MAIN_DIR}/flightlog_codec.c"
    "${FWH_MAIN_DIR}/flightlog.c")
#  v1.70 added boot_confirm.c (main/CMakeLists.txt); a tree without it is older.
if(EXISTS "${FWH_MAIN_DIR}/boot_confirm.c")
    if(NOT FWH_UPDATER_LAYOUT)
        message(FATAL_ERROR "fwhost: ${FWH_MAIN_DIR} has boot_confirm.c but its partition table has no otadata")
    endif()
    list(APPEND FWH_FW_SOURCES "${FWH_MAIN_DIR}/boot_confirm.c")
endif()

# -----------------------------------------------------------------------------
#  Flags
#    Firmware TUs: ESP-IDF 6.0.3 tools/cmake/build.cmake warning set and C
#    standard, -O2 for CONFIG_COMPILER_OPTIMIZATION_PERF (sdkconfig:980), the
#    __FILE__ prefix map for CONFIG_COMPILER_HIDE_PATHS_MACROS (sdkconfig:997),
#    and the reset-model plumbing (fwh_force.h + no zero-init BSS).
#    Host TUs: C11 with GNU extensions, same warnings, also errors.
# -----------------------------------------------------------------------------
set(FWH_WARN
    -Wall -Werror -Wextra
    -Wno-error=unused-function -Wno-error=unused-variable
    -Wno-error=unused-but-set-variable -Wno-error=deprecated-declarations
    -Wno-unused-parameter -Wno-sign-compare -Wno-enum-conversion)

set(FWH_FW_FLAGS
    -std=gnu23 -O2 -g ${FWH_WARN}
    -UNDEBUG
    "-fmacro-prefix-map=${FWH_FW_DIR}=."
    -fno-zero-initialized-in-bss
    -include "${CMAKE_CURRENT_SOURCE_DIR}/shim/fwh_force.h")
#  ESP_PLATFORM: the IDF build defines it for every component; v1.70's
#  boot_handoff.h compiles its chip accessor only under it. FWH_UPDATER_LAYOUT
#  switches the v1.70 CONFIG_ values on in shim/sdkconfig.h.
set(FWH_FW_DEFS _GNU_SOURCE _CRT_SECURE_NO_WARNINGS ESP_PLATFORM FWH_UPDATER_LAYOUT=${FWH_UPDATER_LAYOUT})

set(FWH_HOST_FLAGS -std=gnu11 -O2 -g ${FWH_WARN})
set(FWH_HOST_DEFS  _CRT_SECURE_NO_WARNINGS FWH_UPDATER_LAYOUT=${FWH_UPDATER_LAYOUT})

# -----------------------------------------------------------------------------
#  Embedded clips: generated at build time from the real files.
# -----------------------------------------------------------------------------
file(GLOB FWH_CLIP_FILES CONFIGURE_DEPENDS "${FWH_CLIP_DIR}/*.pcm")
set(FWH_CLIPS_S "${CMAKE_CURRENT_BINARY_DIR}/fwh_clips.S")
add_custom_command(
    OUTPUT  "${FWH_CLIPS_S}"
    COMMAND "${CMAKE_COMMAND}" "-DCLIP_DIR=${FWH_CLIP_DIR}" "-DOUT_FILE=${FWH_CLIPS_S}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_clips.cmake"
    DEPENDS ${FWH_CLIP_FILES} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_clips.cmake"
    COMMENT "Embedding ${FWH_CLIP_DIR}/*.pcm"
    VERBATIM)

# -----------------------------------------------------------------------------
#  Host core: one object library shared by both variants.
# -----------------------------------------------------------------------------
set(FWH_CORE_SOURCES
    src/fwh_kernel.c
    src/fwh_uart.c
    src/fwh_i2s.c
    src/fwh_periph.c
    src/fwh_storage.c
    src/fwh_system.c
    src/fwh_ota.c
    src/fwh_sections.c
    "${FWH_CLIPS_S}")
#  v1.70: the updater's decisions (pure C, the shipped file, unedited).
if(FWH_UPDATER_LAYOUT)
    list(APPEND FWH_CORE_SOURCES "${FWH_UPD_DIR}/main/upd_logic.c")
endif()
add_library(fwhost_core OBJECT ${FWH_CORE_SOURCES})
target_include_directories(fwhost_core PUBLIC include PRIVATE shim src "${FWH_GEN_DIR}")
if(FWH_UPDATER_LAYOUT)
    target_include_directories(fwhost_core PRIVATE "${FWH_UPD_DIR}/shared" "${FWH_UPD_DIR}/main")
endif()
target_compile_options(fwhost_core PRIVATE $<$<COMPILE_LANGUAGE:C>:${FWH_HOST_FLAGS}>)
target_compile_definitions(fwhost_core PRIVATE ${FWH_HOST_DEFS})

# -----------------------------------------------------------------------------
#  One static library per SLEEP_MODE_ENABLE variant.
# -----------------------------------------------------------------------------
function(fwhost_variant name sleep_define)
    add_library(${name} STATIC ${FWH_FW_SOURCES} $<TARGET_OBJECTS:fwhost_core>)
    target_include_directories(${name}
        PUBLIC  "${CMAKE_CURRENT_SOURCE_DIR}/include"
        PRIVATE "${FWH_MAIN_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/shim")
    # main/CMakeLists.txt's INCLUDE_DIRS: v1.70 adds the updater's shared/ folder.
    if(FWH_UPDATER_LAYOUT)
        target_include_directories(${name} PRIVATE "${FWH_UPD_DIR}/shared")
    endif()
    target_compile_options(${name} PRIVATE ${FWH_FW_FLAGS})
    target_compile_definitions(${name} PRIVATE ${FWH_FW_DEFS})
    if(sleep_define)
        target_compile_definitions(${name} PRIVATE ${sleep_define})
    endif()
    # The firmware's flightlog codec is also exported to tests (its header
    # lives in main/), so tests can decode the partition with it.
    target_include_directories(${name} INTERFACE "${FWH_MAIN_DIR}")
endfunction()

# main/CMakeLists.txt forwards an explicit 0 or 1; both are built here, each
# with its value stated, so neither variant depends on config.h's default.
fwhost_variant(lidaragl_fwhost_sleep0 "SLEEP_MODE_ENABLE=0")
fwhost_variant(lidaragl_fwhost_sleep1 "SLEEP_MODE_ENABLE=1")
add_library(lidaragl_fwhost ALIAS lidaragl_fwhost_sleep0)

# -----------------------------------------------------------------------------
#  Tests
# -----------------------------------------------------------------------------
enable_testing()
add_subdirectory(tests)
