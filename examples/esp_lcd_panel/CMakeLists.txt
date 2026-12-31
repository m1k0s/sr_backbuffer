cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Only the components that the program needs, rather than all of ESP-IDF's.
idf_build_set_property(MINIMAL_BUILD ON)
project(esp_lcd_panel)
