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
set(FWH_FW_DIR   "${FWH_REPO}/firmware/esp32s3_lidaragl")
set(FWH_MAIN_DIR "${FWH_FW_DIR}/main")
set(FWH_CLIP_DIR "${FWH_FW_DIR}/assets/clips")
if(NOT EXISTS "${FWH_MAIN_DIR}/app_main.c")
    message(FATAL_ERROR "firmware sources not found at ${FWH_MAIN_DIR}")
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
set(FWH_FW_DEFS _GNU_SOURCE _CRT_SECURE_NO_WARNINGS)

set(FWH_HOST_FLAGS -std=gnu11 -O2 -g ${FWH_WARN})
set(FWH_HOST_DEFS  _CRT_SECURE_NO_WARNINGS)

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
add_library(fwhost_core OBJECT
    src/fwh_kernel.c
    src/fwh_uart.c
    src/fwh_i2s.c
    src/fwh_periph.c
    src/fwh_storage.c
    src/fwh_system.c
    src/fwh_sections.c
    "${FWH_CLIPS_S}")
target_include_directories(fwhost_core PUBLIC include PRIVATE shim src)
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
