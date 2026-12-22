# =============================================================================
#  LidarAGL bootloader: replaces the IDF's bootloader "main" component
#  (components/bootloader/subproject/main), as in the IDF example
#  examples/custom_bootloader/bootloader_override. The IDF bootloader build adds
#  <project>/bootloader_components to its component search path, and a
#  component named "main" there takes the place of the IDF's own.
#
#  The shared boot record header lives in ../../shared (boot_handoff.h), the one
#  definition the bootloader, the updater and the flight program all compile.
# =============================================================================
idf_component_register(SRCS "bootloader_start.c"
                       PRIV_INCLUDE_DIRS "../../shared"
                       REQUIRES bootloader bootloader_support)

# Same linker scripts as the IDF's own bootloader main component.
idf_build_get_property(scripts BOOTLOADER_LINKER_SCRIPT)
target_linker_script(${COMPONENT_LIB} INTERFACE "${scripts}")

# No "-u bootloader_hooks_include": this project has no bootloader hook
# component and bootloader_start.c calls no hook (as the IDF example
# examples/custom_bootloader/bootloader_override).
