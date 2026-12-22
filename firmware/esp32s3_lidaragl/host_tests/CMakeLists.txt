# =============================================================================
#  LidarAGL — host unit-test build, CMake flavour (NO hardware required)
# -----------------------------------------------------------------------------
#  The CMake twin of the Makefile in this folder: the SAME eleven executables.
#  Eight are built from their test main plus the SAME list of pure firmware
#  modules, compiled with UNIT_TEST defined so config.h / boot_buffer.c fence
#  out their hardware-only regions. Two test the USB-drive updater's pure parts
#  (../../esp32s3_lidaragl_updater: main/upd_logic.c and shared/boot_handoff.h)
#  and are built from those alone; one tests the flight program's
#  self-confirmation (../main/boot_confirm.c, pure part) against that record. Every suite is registered with CTest, so a failed
#  assertion (the suite's non-zero exit code) fails the run.
#
#  The firmware sources in ../main are compiled UNCHANGED. Nothing in this file
#  may paper over a source problem; a compiler that cannot build them as they
#  are is the wrong compiler, not a reason to edit flight code.
#
#  Usage (from this folder, any shell; B = ../../../.tmp/build/esp32s3_lidaragl/host_test):
#      cmake -S . -B B -G Ninja
#      cmake --build B --parallel --config Debug
#      ctest --test-dir B --output-on-failure -C Debug
#
#  Nihil runs that sequence for `nihil firmware test esp32s3_lidaragl` (the
#  "hostTest" entry of ../nihil.target.json, whose "dir" is read against the
#  target folder), with whichever C compiler CMake finds first on PATH.
#
#  Compiler notes (Windows):
#    - MinGW gcc (C:\MinGW\bin, what the Ninja generator finds first when no
#      compiler is named): builds warning-free, 8/8 pass. flightlog_codec.h
#      already selects gcc_struct packing for MinGW.
#    - clang (LLVM, x86_64-pc-windows-msvc target): builds warning-free,
#      8/8 pass. Pick it explicitly; CMake also wants a resource compiler for
#      clang on Windows, and LLVM ships one beside it:
#          cmake -S . -B <build> -G Ninja
#                -DCMAKE_C_COMPILER="C:/Program Files/LLVM/bin/clang.exe"
#                -DCMAKE_RC_COMPILER="C:/Program Files/LLVM/bin/llvm-rc.exe"
#    - MSVC cl.exe (the Visual Studio generator's default): CANNOT build the
#      unmodified sources. They use three GNU extensions cl does not know:
#      a statement expression in test_audio_math.c (EAR_SENS), the packed
#      __attribute__ in flightlog_codec.h and __builtin_popcount in
#      range_filter.c. Use one of the two above instead.
# =============================================================================

cmake_minimum_required(VERSION 3.16)

project(LidarAGL_host_tests LANGUAGES C)

# -----------------------------------------------------------------------------
#  Language level: C11 with GNU extensions, i.e. the Makefile's -std=gnu11.
#  Expressed through CMake's standard switches so each compiler gets its own
#  spelling of the flag instead of a raw gcc option it may not accept.
# -----------------------------------------------------------------------------
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# -----------------------------------------------------------------------------
#  Where the firmware lives. The test mains include the module headers by bare
#  name ("robust.h", "config.h", ...), exactly as the Makefile's -I../main.
# -----------------------------------------------------------------------------
set(FW_MAIN "${CMAKE_CURRENT_SOURCE_DIR}/../main")
include_directories("${FW_MAIN}")

# UNIT_TEST switches the firmware headers to their host-safe variants.
add_compile_definitions(UNIT_TEST)

# -----------------------------------------------------------------------------
#  Warnings and optimisation, mirroring the Makefile's -Wall -Wextra -O2.
#  MSVC-style front ends spell the same intent /W4 (their -Wall means
#  "every warning that exists", which is not what the Makefile asks for).
# -----------------------------------------------------------------------------
if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -O2)
endif()

# -----------------------------------------------------------------------------
#  libm: linked where the platform has one (Linux, macOS, MinGW). The MSVC
#  runtime carries the maths functions itself and ships no m.lib, so the
#  check comes back false there and nothing extra is linked.
# -----------------------------------------------------------------------------
include(CheckLibraryExists)
check_library_exists(m cos "" LIDARAGL_HAVE_LIBM)

# -----------------------------------------------------------------------------
#  The pure modules under test: the Makefile's PURE list, in the same order.
#  None of these may include esp_*, driver/ or freertos/ outside a
#  #ifndef UNIT_TEST fence, which is what keeps this build hardware-free.
# -----------------------------------------------------------------------------
set(PURE_SOURCES
    "${FW_MAIN}/robust.c"
    "${FW_MAIN}/sensor_profile.c"
    "${FW_MAIN}/state_machine.c"
    "${FW_MAIN}/audio_math.c"
    "${FW_MAIN}/lwnx.c"
    "${FW_MAIN}/range_filter.c"
    "${FW_MAIN}/boot_buffer.c"
    "${FW_MAIN}/flightlog_codec.c"
)

# -----------------------------------------------------------------------------
#  The suites: executable name -> test main, the Makefile's TESTS list.
#  Each executable links its own copy of the PURE set, as the Makefile does
#  ($^ = the test main followed by every pure module).
# -----------------------------------------------------------------------------
set(LIDARAGL_SUITES
    run_robust          test_robust.c
    run_state_machine   test_state_machine.c
    run_audio_math      test_audio_math.c
    run_lwnx            test_lwnx.c
    run_range_filter    test_range_filter.c
    run_boot_buffer     test_boot_buffer.c
    run_flight          test_flight.c
    run_flightlog_codec test_flightlog_codec.c
)

enable_testing()

# Walk the (name, source) pairs two entries at a time.
list(LENGTH LIDARAGL_SUITES _suite_list_len)
math(EXPR _suite_last "${_suite_list_len} - 1")
foreach(_i RANGE 0 ${_suite_last} 2)
    math(EXPR _j "${_i} + 1")
    list(GET LIDARAGL_SUITES ${_i} _exe)
    list(GET LIDARAGL_SUITES ${_j} _main)

    # One executable per suite: its main plus the whole pure set.
    add_executable(${_exe} "${CMAKE_CURRENT_SOURCE_DIR}/${_main}" ${PURE_SOURCES})
    if(LIDARAGL_HAVE_LIBM)
        target_link_libraries(${_exe} PRIVATE m)
    endif()

    # The suite's exit code is its verdict (0 = every assertion passed).
    add_test(NAME ${_exe} COMMAND ${_exe})
endforeach()

# -----------------------------------------------------------------------------
#  The USB-drive updater (D-089, v1.70): its pure decision logic and the boot
#  record shared by the bootloader, the updater and the flight program. Both
#  are host-safe by design (no ESP-IDF header outside an ESP_PLATFORM fence),
#  so each suite is its test main plus the updater files it tests, nothing of
#  the flight firmware's PURE set.
# -----------------------------------------------------------------------------
set(UPD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../esp32s3_lidaragl_updater")
set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../..")

#  run_updater_logic reads the REAL released v1.69 flight image out of git, so
#  its path is handed in absolute: CTest runs the suite from the build folder.
add_executable(run_updater_logic
    "${CMAKE_CURRENT_SOURCE_DIR}/test_updater_logic.c"
    "${UPD_DIR}/main/upd_logic.c")
target_include_directories(run_updater_logic PRIVATE "${UPD_DIR}/main")
target_compile_definitions(run_updater_logic PRIVATE
    "LIDARAGL_V169_BIN=\"${REPO_ROOT}/docs/data/builds/2026-12-17_v1.69/LidarAGL.bin\"")
add_test(NAME run_updater_logic COMMAND run_updater_logic)

#  boot_handoff.h is header-only: the suite is its test main alone.
add_executable(run_boot_handoff "${CMAKE_CURRENT_SOURCE_DIR}/test_boot_handoff.c")
target_include_directories(run_boot_handoff PRIVATE "${UPD_DIR}/shared")
add_test(NAME run_boot_handoff COMMAND run_boot_handoff)

#  The flight program's side of the contract (DESIGN.md, "What the flight
#  program does"): the pure bc_* decision of ../main/boot_confirm.c, built
#  with UNIT_TEST like the PURE set. It reads the boot record through
#  shared/boot_handoff.h, so that folder joins the include path.
add_executable(run_boot_confirm
    "${CMAKE_CURRENT_SOURCE_DIR}/test_boot_confirm.c"
    "${FW_MAIN}/boot_confirm.c")
target_include_directories(run_boot_confirm PRIVATE "${UPD_DIR}/shared")
add_test(NAME run_boot_confirm COMMAND run_boot_confirm)
