# -----------------------------------------------------------------------------
#  T1 test driver: one executable per SLEEP_MODE_ENABLE variant, one ctest
#  entry per case and variant (T1a_parked_sleep0 ... T1f_determinism_sleep1).
# -----------------------------------------------------------------------------

# Case id -> readable test-name suffix.
set(FWT_CASES
    "T1a:parked"
    "T1b:approach"
    "T1c:dead_sensor"
    "T1d:restart_in_flight"
    "T1e:reset_kinds"
    "T1f:determinism"
    "T1g:frame_error")

foreach(variant sleep0 sleep1)
    # SLEEP_MODE_ENABLE value the variant's firmware was compiled with.
    string(REPLACE "sleep" "" sleep_value "${variant}")

    # The driver links the variant's library (firmware image + host core).
    set(exe fwt_${variant})
    add_executable(${exe} fwt.c fwt_cases.c)
    target_link_libraries(${exe} PRIVATE lidaragl_fwhost_${variant})
    target_compile_options(${exe} PRIVATE ${FWH_HOST_FLAGS})
    target_compile_definitions(${exe} PRIVATE ${FWH_HOST_DEFS}
        "FWT_VARIANT=\"${variant}\"" "FWT_SLEEP_MODE=${sleep_value}")

    # Register every case for this variant.
    foreach(entry ${FWT_CASES})
        string(REPLACE ":" ";" parts "${entry}")
        list(GET parts 0 case_id)
        list(GET parts 1 case_name)
        add_test(NAME ${case_id}_${case_name}_${variant} COMMAND ${exe} ${case_id})
        set_tests_properties(${case_id}_${case_name}_${variant} PROPERTIES TIMEOUT 1800)
    endforeach()
endforeach()
