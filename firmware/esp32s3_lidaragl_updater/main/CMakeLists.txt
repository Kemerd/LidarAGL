# =============================================================================
#  LidarAGL USB-drive updater, app component.
#
#  upd_logic.c is the pure decision logic (host-tested from the flight
#  project's host_tests); every other file is the ESP-IDF side. ../shared holds
#  boot_handoff.h, the boot record shared with the bootloader and the flight
#  program. The project builds with MINIMAL_BUILD, so every component used is
#  named here.
# =============================================================================
idf_component_register(
    SRCS "updater_main.c"
         "upd_logic.c"
         "upd_usb.c"
         "upd_handoff.c"
         "upd_logs.c"
         "upd_fw.c"
         "upd_session.c"
    INCLUDE_DIRS "." "../shared"
    REQUIRES usb_host_msc usb
    PRIV_REQUIRES fatfs vfs app_update bootloader_support esp_partition esp_app_format
                  esp_hw_support esp_hal_usb hal soc esp_timer esp_system esp_rom log heap)

# Warnings are errors here: the updater is built with none.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
