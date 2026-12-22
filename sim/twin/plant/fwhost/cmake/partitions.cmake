# =============================================================================
#  partitions.cmake - the firmware's partitions.csv as a C table for the host
# -----------------------------------------------------------------------------
#  The host serves esp_partition_find_first() from the SAME partition table the
#  firmware is built with, so the table can never drift from the firmware it
#  runs: this tree's v1.70 layout (factory + ota_0 + otadata + flightlog) and
#  the v1.65 layout of tag pre-nihil (factory + flightlog) both come from their
#  own partitions.csv. The format is ESP-IDF's (components/partition_table/
#  gen_esp32part.py): Name, Type, SubType, Offset, Size[, Flags], '#' comments.
#
#  Only what the two tables use is accepted. An empty offset (auto placement),
#  a size with a K/M suffix, or a subtype the host does not know stops the
#  configure: the host never guesses where a partition is.
#
#  fwh_gen_partitions(<csv> <out_header> <out_var_updater>)
#    writes <out_header> with `static const esp_partition_t s_parts[]` and sets
#    <out_var_updater> to 1 when the table has an `otadata` (data, ota) entry,
#    i.e. the v1.70 updater layout, else 0.
# =============================================================================

# Map one SubType word to its esp_partition.h enumerator, by partition type.
function(_fwh_subtype type word out)
    string(TOLOWER "${word}" w)
    if(type STREQUAL "app")
        if(w STREQUAL "factory")
            set(v "ESP_PARTITION_SUBTYPE_APP_FACTORY")
        elseif(w MATCHES "^ota_([0-9]|1[0-5])$")
            # ota_0 .. ota_15: ESP_PARTITION_SUBTYPE_APP_OTA_MIN + N (esp_partition.h)
            set(v "(esp_partition_subtype_t)(ESP_PARTITION_SUBTYPE_APP_OTA_MIN + ${CMAKE_MATCH_1})")
        elseif(w STREQUAL "test")
            set(v "ESP_PARTITION_SUBTYPE_APP_TEST")
        else()
            message(FATAL_ERROR "partitions.cmake: app subtype '${word}' is not modelled by the host")
        endif()
    elseif(type STREQUAL "data")
        if(w STREQUAL "ota")
            set(v "ESP_PARTITION_SUBTYPE_DATA_OTA")
        elseif(w STREQUAL "phy")
            set(v "ESP_PARTITION_SUBTYPE_DATA_PHY")
        elseif(w STREQUAL "nvs")
            set(v "ESP_PARTITION_SUBTYPE_DATA_NVS")
        elseif(w STREQUAL "undefined")
            set(v "ESP_PARTITION_SUBTYPE_DATA_UNDEFINED")
        else()
            message(FATAL_ERROR "partitions.cmake: data subtype '${word}' is not modelled by the host")
        endif()
    else()
        message(FATAL_ERROR "partitions.cmake: partition type '${type}' is not modelled by the host")
    endif()
    set(${out} "${v}" PARENT_SCOPE)
endfunction()

function(fwh_gen_partitions csv out_header out_var_updater)
    if(NOT EXISTS "${csv}")
        message(FATAL_ERROR "partitions.cmake: partition table ${csv} not found")
    endif()
    # Re-run the configure whenever the table changes.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${csv}")
    # Read the whole file and split it into lines here. file(STRINGS) would keep
    # only runs of printable ASCII (v1.65's table has an em dash in a comment)
    # and a CMake list splits at ';' (v1.65's comments hold semicolons), either
    # of which turns half a comment into a row. Every ';' becomes ASCII 1 first;
    # one left in a row after the comment is dropped is refused below.
    file(READ "${csv}" content)
    string(ASCII 1 semi)
    string(REPLACE ";" "${semi}" content "${content}")
    string(REPLACE "\r" "" content "${content}")
    string(REPLACE "\n" ";" lines "${content}")

    set(rows "")
    set(n 0)
    set(updater 0)
    set(labels "")
    foreach(line IN LISTS lines)
        # Drop the comment part and the white space around the row.
        string(REGEX REPLACE "#.*$" "" line "${line}")
        string(STRIP "${line}" line)
        if(line STREQUAL "")
            continue()
        endif()
        if(line MATCHES "${semi}")
            message(FATAL_ERROR "partitions.cmake: a row of ${csv} holds a ';' (gen_esp32part.py rows are comma-separated)")
        endif()
        # Five or six comma-separated fields; each trimmed.
        string(REPLACE "," ";" f "${line}")
        list(LENGTH f nf)
        if(nf LESS 5 OR nf GREATER 6)
            message(FATAL_ERROR "partitions.cmake: '${line}' in ${csv} does not have 5 or 6 fields")
        endif()
        set(cols "")
        foreach(c IN LISTS f)
            string(STRIP "${c}" c)
            list(APPEND cols "${c}")
        endforeach()
        list(GET cols 0 name)
        list(GET cols 1 type)
        list(GET cols 2 sub)
        list(GET cols 3 off)
        list(GET cols 4 size)
        set(flags "")
        if(nf EQUAL 6)
            list(GET cols 5 flags)
        endif()
        string(TOLOWER "${type}" type)
        # The label fits esp_partition_t.label[17] and is unique.
        string(LENGTH "${name}" nl)
        if(nl EQUAL 0 OR nl GREATER 16)
            message(FATAL_ERROR "partitions.cmake: label '${name}' must be 1 to 16 characters")
        endif()
        if(name IN_LIST labels)
            message(FATAL_ERROR "partitions.cmake: label '${name}' appears twice in ${csv}")
        endif()
        list(APPEND labels "${name}")
        # Offsets and sizes: explicit hex or decimal only.
        foreach(num IN ITEMS "${off}" "${size}")
            if(NOT num MATCHES "^(0[xX][0-9a-fA-F]+|[0-9]+)$")
                message(FATAL_ERROR "partitions.cmake: '${num}' in row '${line}' is not an explicit hex or "
                                    "decimal number (auto offsets and K/M suffixes are not modelled)")
            endif()
        endforeach()
        _fwh_subtype("${type}" "${sub}" subtype)
        if(type STREQUAL "app")
            set(tenum "ESP_PARTITION_TYPE_APP")
        else()
            set(tenum "ESP_PARTITION_TYPE_DATA")
            string(TOLOWER "${sub}" subl)
            if(subl STREQUAL "ota")
                set(updater 1)
            endif()
        endif()
        # gen_esp32part.py flags: "readonly" and "encrypted" (comma-free here).
        set(ro "false")
        if(flags MATCHES "readonly")
            set(ro "true")
        endif()
        set(enc "false")
        if(flags MATCHES "encrypted")
            set(enc "true")
        endif()
        # erase_size: SPI_FLASH_SEC_SIZE (4096) for an unencrypted partition.
        string(APPEND rows "    { NULL, ${tenum}, ${subtype}, ${off}u, ${size}u, 4096u, \"${name}\", ${enc}, ${ro} },\n")
        math(EXPR n "${n} + 1")
    endforeach()
    if(n EQUAL 0)
        message(FATAL_ERROR "partitions.cmake: ${csv} has no partition rows")
    endif()

    file(TO_CMAKE_PATH "${csv}" csv_path)
    set(text "/* Generated by sim/twin/plant/fwhost/cmake/partitions.cmake from\n")
    string(APPEND text " * ${csv_path}\n * at configure time. Do not edit: edit the firmware's partitions.csv. */\n")
    string(APPEND text "#ifndef FWH_PARTITIONS_H\n#define FWH_PARTITIONS_H\n\n")
    string(APPEND text "#define FWH_PARTITIONS_CSV \"${csv_path}\"\n")
    string(APPEND text "#define FWH_PARTITION_COUNT ${n}\n\n")
    string(APPEND text "static const esp_partition_t s_parts[FWH_PARTITION_COUNT] = {\n${rows}};\n\n#endif\n")
    # Write only on change, so an unchanged table does not rebuild the host.
    set(old "")
    if(EXISTS "${out_header}")
        file(READ "${out_header}" old)
    endif()
    if(NOT old STREQUAL text)
        file(WRITE "${out_header}" "${text}")
    endif()
    set(${out_var_updater} ${updater} PARENT_SCOPE)
endfunction()
