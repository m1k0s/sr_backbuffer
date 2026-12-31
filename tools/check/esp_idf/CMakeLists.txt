# A user's project, for tools/check/esp_idf.sh, which copies it beside the component and builds it.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Only the components that it needs, rather than all of ESP-IDF's.
idf_build_set_property(MINIMAL_BUILD ON)
# A switch of the library's that menuconfig doesn't have, set as the README says to: standalone.c
# writes an asset pack.
idf_build_set_property(COMPILE_DEFINITIONS "SR_ASSETS_WRITER=1" APPEND)
project(esp_idf_check)
