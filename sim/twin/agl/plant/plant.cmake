# =====================================================================================================================
#  plant.cmake - what the agl plant builds besides its own folder
#
#  Included by the SDK build (nihil_add_plant) with HIL_PLANT_NAME, HIL_PLANT_DIR and HIL_PLANT_TARGET set.
#
#  The plant flies the UNMODIFIED LidarAGL firmware on the deterministic firmware host of sim/twin/plant/fwhost (used
#  through its CMake targets and its public header only; nothing of it is edited here). The host builds two archives
#  from the same firmware sources:
#    lidaragl_fwhost_sleep0   SLEEP_MODE_ENABLE=0: the configuration that flew, the default since D-070
#    lidaragl_fwhost_sleep1   light sleep allowed: the second variant
#  Both define the same firmware symbols, so they cannot share one plant library. Each is wrapped here in a shared
#  library of its own (agl_fw_sleep0.dll, agl_fw_sleep1.dll) whose only export is agl_fw_get_api() (fwdll/). The plant
#  loads the one its params name, from the folder its own library sits in.
# =====================================================================================================================
get_filename_component(_agl_proj "${HIL_PLANT_DIR}/../../../.." ABSOLUTE)
set(_agl_fwhost "${_agl_proj}/sim/twin/plant/fwhost")
set(_agl_dll "${_agl_proj}/sim/twin/agl/fwdll")
set(_agl_main "${_agl_proj}/firmware/esp32s3_lidaragl/main")

# ---- the three folders must exist: say which is missing instead of failing in a compiler line later
foreach(_f IN ITEMS "${_agl_fwhost}/CMakeLists.txt" "${_agl_fwhost}/include/fwhost.h" "${_agl_dll}/agl_fw_export.c"
                    "${_agl_main}/config.h")
  if(NOT EXISTS "${_f}")
    message(FATAL_ERROR "plant ${HIL_PLANT_NAME}: ${_f} not found (the agl plant needs the firmware host, its export "
                        "shim and the firmware sources)")
  endif()
endforeach()

# ---- the firmware host, once per build; EXCLUDE_FROM_ALL keeps its own test programs out of the module build
if(NOT TARGET lidaragl_fwhost_sleep0)
  add_subdirectory("${_agl_fwhost}" "${CMAKE_BINARY_DIR}/agl_fwhost" EXCLUDE_FROM_ALL)
endif()

# ---- one shared library per build variant, each holding the whole firmware and the export shim
foreach(_v IN ITEMS 0 1)
  set(_lib agl_fw_sleep${_v})
  add_library(${_lib} SHARED "${_agl_dll}/agl_fw_export.c")
  set_target_properties(${_lib} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON PREFIX "")
  target_include_directories(${_lib} PRIVATE "${_agl_dll}" "${_agl_fwhost}/include" "${_agl_main}")
  # The export reads SLEEP_MODE_ENABLE from config.h: give it the same switch its archive was built with, explicitly
  # for both variants, so neither depends on which way config.h's default points.
  target_compile_definitions(${_lib} PRIVATE SLEEP_MODE_ENABLE=${_v} _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(${_lib} PRIVATE lidaragl_fwhost_sleep${_v})
  # Beside the plant's library, where the plant looks for it.
  add_dependencies(${HIL_PLANT_TARGET} ${_lib})
  add_custom_command(TARGET ${HIL_PLANT_TARGET} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:${_lib}>" "$<TARGET_FILE_DIR:${HIL_PLANT_TARGET}>"
    VERBATIM)
endforeach()

# =====================================================================================================================
#  v1.65 as flown (git tag pre-nihil): agl_fw_v165_sleep0.dll
#
#  The flown sources sit at the tag in the old layout (main/ and assets/ at the repository root). The host finds the
#  firmware relative to its own folder (<root>/firmware/esp32s3_lidaragl, fwhost CMakeLists "Paths") and its targets
#  have fixed names, so it cannot be added a second time to this build. Instead a staging tree is assembled in the
#  build folder from two git archives, neither touched afterwards:
#      <stage>/firmware/esp32s3_lidaragl/{main,assets}   the tag's main/ and assets/, byte for byte
#      <stage>/sim/twin/plant/fwhost                     the host as committed at HEAD, byte for byte
#  and the host is configured and built there as a separate CMake project (ExternalProject). Only its sleep-off
#  archive is built: the flown image had light sleep off (fwhost CMakeLists header). The export shim is compiled
#  against the tag's headers and wrapped into its own DLL, exactly like the two builds above.
#  A missing tag (a shallow clone) skips this image with a warning; a scenario that asks for it then fails to load.
# =====================================================================================================================
set(_v165_tag "pre-nihil")
find_package(Git QUIET)
set(_v165_sha "")
if(GIT_FOUND)
  execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_agl_proj}" rev-parse --verify --quiet "${_v165_tag}^{commit}"
                  OUTPUT_VARIABLE _v165_sha OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _v165_rc)
  execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_agl_proj}" rev-parse --verify --quiet "HEAD^{commit}"
                  OUTPUT_VARIABLE _v165_head OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()
if(_v165_sha STREQUAL "")
  message(WARNING "plant ${HIL_PLANT_NAME}: git tag ${_v165_tag} not found: the v1.65 image (fw.image 1) is not built")
else()
  set(_v165_stage "${CMAKE_BINARY_DIR}/agl_v165_tree")
  set(_v165_stamp "${_v165_stage}/.staged")
  # ---- stage once per (tag commit, host commit): the stamp names both
  set(_v165_want "${_v165_sha} ${_v165_head}")
  set(_v165_have "")
  if(EXISTS "${_v165_stamp}")
    file(READ "${_v165_stamp}" _v165_have)
  endif()
  if(NOT _v165_have STREQUAL _v165_want)
    file(REMOVE_RECURSE "${_v165_stage}")
    file(MAKE_DIRECTORY "${_v165_stage}/firmware/esp32s3_lidaragl")
    # The tag's firmware: main/ and assets/ into the layout the host expects.
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_agl_proj}" archive --format=tar -o "${_v165_stage}/fw.tar"
                            "${_v165_sha}" main assets RESULT_VARIABLE _rc1)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E tar xf "${_v165_stage}/fw.tar"
                    WORKING_DIRECTORY "${_v165_stage}/firmware/esp32s3_lidaragl" RESULT_VARIABLE _rc2)
    # The committed host, at the same relative place as in the repository.
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_agl_proj}" archive --format=tar -o "${_v165_stage}/host.tar"
                            "${_v165_head}" sim/twin/plant/fwhost RESULT_VARIABLE _rc3)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E tar xf "${_v165_stage}/host.tar"
                    WORKING_DIRECTORY "${_v165_stage}" RESULT_VARIABLE _rc4)
    if(NOT (_rc1 EQUAL 0 AND _rc2 EQUAL 0 AND _rc3 EQUAL 0 AND _rc4 EQUAL 0))
      message(FATAL_ERROR "plant ${HIL_PLANT_NAME}: staging ${_v165_tag} failed (git archive / tar: ${_rc1} ${_rc2} "
                          "${_rc3} ${_rc4})")
    endif()
    file(REMOVE "${_v165_stage}/fw.tar" "${_v165_stage}/host.tar")
    file(WRITE "${_v165_stamp}" "${_v165_want}")
  endif()

  # ---- the host on the tag's sources, its own CMake project
  include(ExternalProject)
  set(_v165_bin "${CMAKE_BINARY_DIR}/agl_v165_fwhost")
  set(_v165_lib "${_v165_bin}/${CMAKE_STATIC_LIBRARY_PREFIX}lidaragl_fwhost_sleep0${CMAKE_STATIC_LIBRARY_SUFFIX}")
  ExternalProject_Add(agl_v165_fwhost
    SOURCE_DIR "${_v165_stage}/sim/twin/plant/fwhost"
    BINARY_DIR "${_v165_bin}"
    CMAKE_GENERATOR "${CMAKE_GENERATOR}"
    CMAKE_ARGS "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}" "-DCMAKE_BUILD_TYPE=Release"
    BUILD_COMMAND "${CMAKE_COMMAND}" --build "${_v165_bin}" --target lidaragl_fwhost_sleep0
    INSTALL_COMMAND ""
    BUILD_ALWAYS OFF
    BUILD_BYPRODUCTS "${_v165_lib}")

  # ---- the DLL: the same export shim, compiled against the tag's headers
  add_library(agl_fw_v165_sleep0 SHARED "${_agl_dll}/agl_fw_export.c")
  set_target_properties(agl_fw_v165_sleep0 PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON PREFIX "")
  target_include_directories(agl_fw_v165_sleep0 PRIVATE "${_agl_dll}" "${_v165_stage}/sim/twin/plant/fwhost/include"
                             "${_v165_stage}/firmware/esp32s3_lidaragl/main")
  target_compile_definitions(agl_fw_v165_sleep0 PRIVATE SLEEP_MODE_ENABLE=0 _CRT_SECURE_NO_WARNINGS)
  add_dependencies(agl_fw_v165_sleep0 agl_v165_fwhost)
  target_link_libraries(agl_fw_v165_sleep0 PRIVATE "${_v165_lib}")
  add_dependencies(${HIL_PLANT_TARGET} agl_fw_v165_sleep0)
  add_custom_command(TARGET ${HIL_PLANT_TARGET} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:agl_fw_v165_sleep0>"
            "$<TARGET_FILE_DIR:${HIL_PLANT_TARGET}>"
    VERBATIM)
  message(STATUS "plant ${HIL_PLANT_NAME}: v1.65 image from ${_v165_tag} (${_v165_sha}) staged at ${_v165_stage}")
endif()

# ---- the 3-D beam geometry's self-check (card SIM2): slant range, spot position, incidence, terrain lookup. Built
#      with the module beside the runner; run .nihil/build/module/test_agl_geometry(.exe): exit 0 = every check holds.
add_executable(test_agl_geometry "${HIL_PLANT_DIR}/tests/test_geometry.c" "${HIL_PLANT_DIR}/geometry.c")
set_target_properties(test_agl_geometry PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON
                      RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:${HIL_PLANT_TARGET}>")
if(UNIX)
  target_link_libraries(test_agl_geometry PRIVATE m)
endif()
add_dependencies(${HIL_PLANT_TARGET} test_agl_geometry)

# ---- the plant reads the table's layout and the host's types, never the firmware's internals
target_include_directories(${HIL_PLANT_TARGET} PRIVATE "${_agl_dll}" "${_agl_fwhost}/include")
message(STATUS "plant ${HIL_PLANT_NAME}: firmware host from ${_agl_fwhost}, firmware from ${_agl_main}")
