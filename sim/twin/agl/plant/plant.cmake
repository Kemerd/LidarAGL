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

# ---- the plant reads the table's layout and the host's types, never the firmware's internals
target_include_directories(${HIL_PLANT_TARGET} PRIVATE "${_agl_dll}" "${_agl_fwhost}/include")
message(STATUS "plant ${HIL_PLANT_NAME}: firmware host from ${_agl_fwhost}, firmware from ${_agl_main}")
