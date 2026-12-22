# =============================================================================
#  LidarAGL USB-drive updater (factory partition) and its bootloader.
#  DESIGN.md is the contract. The bootloader override is in
#  bootloader_components/main; the partition table is the flight project's
#  (sdkconfig.defaults points at it), so both programs share one layout.
# =============================================================================
cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Only main and what it names are built.
idf_build_set_property(MINIMAL_BUILD ON)
project(LidarAGL_updater)
