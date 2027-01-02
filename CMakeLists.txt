# The library as an ESP-IDF component, for a project that depends on this repository
# (docs/esp32.md). Kconfig has its settings and idf_component.yml the files that a project gets.
# tools/check/esp_idf.sh builds it in a project.
#
# It isn't for the apps, which platforms/*/build.sh and PlatformIO build. PlatformIO would take this
# file for the apps' own if platformio.ini's framework were ESP-IDF rather than Arduino.
if(NOT COMMAND idf_component_register)
    message(FATAL_ERROR "This is an ESP-IDF component, not a project: docs/esp32.md says how to use it and README.md how to build the apps")
endif()

idf_component_register(
    SRCS
        "apps/shared/sr_backbuffer_implementation.c"
        "apps/shared/sr_3d_implementation.c"
        "apps/shared/sr_3d_scene_implementation.c"
        "apps/shared/sr_assets_implementation.c"
        "apps/shared/fonts.c"
        "platforms/esp32/lib/sr_esp32/sr_esp32_display.c"
        "platforms/esp32/lib/sr_esp32/sr_esp32_memory.c"
        "platforms/esp32/lib/sr_esp32/sr_esp32_resources.c"
        "platforms/esp32/lib/sr_esp32/sr_esp32_worker.c"
        "platforms/esp32/lib/sr_esp32_board/board_lilygo_t_display_s3.c"
        "platforms/esp32/lib/sr_esp32_board/board_lilygo_t_display_s3_amoled.c"
        "platforms/esp32/lib/sr_esp32_board/board_lilygo_t_display_s3_amoled_touch.c"
        "platforms/esp32/lib/sr_esp32_board/board_qemu.c"
        "platforms/esp32/lib/sr_esp32_board/board_waveshare_s3_touch_amoled_1_8.c"
        "platforms/esp32/lib/sr_esp32_board/buttons_gpio.c"
        "platforms/esp32/lib/sr_esp32_board/motion_qmi8658.c"
        "platforms/esp32/lib/sr_esp32_board/panel_qemu.c"
        "platforms/esp32/lib/sr_esp32_board/panel_rm67162.cpp"
        "platforms/esp32/lib/sr_esp32_board/panel_sh8601.cpp"
        "platforms/esp32/lib/sr_esp32_board/panel_st7789.cpp"
        "platforms/esp32/lib/sr_esp32_board/power_adc.c"
        "platforms/esp32/lib/sr_esp32_board/power_axp2101.c"
        "platforms/esp32/lib/sr_esp32_board/serial_uart.c"
        "platforms/esp32/lib/sr_esp32_board/serial_usb.c"
        "platforms/esp32/lib/sr_esp32_board/sr_esp32_board.c"
        "platforms/esp32/lib/sr_esp32_board/sr_esp32_board_i2c.c"
        "platforms/esp32/lib/sr_esp32_board/sr_esp32_board_input.c"
        "platforms/esp32/lib/sr_esp32_board/sr_esp32_board_serial.c"
        "platforms/esp32/lib/sr_esp32_board/touch_cst816.c"
        "platforms/esp32/lib/sr_esp32_board/touch_ft3x68.c"
    INCLUDE_DIRS
        "lib/backbuffer"
        "lib/sr_3d"
        "lib/sr_3d_scene"
        "lib/sr_assets"
        "apps/content/fonts"
        "platforms/esp32/lib/sr_esp32"
        "platforms/esp32/lib/sr_esp32_board"
    REQUIRES esp_lcd
    PRIV_REQUIRES esp_adc esp_driver_gpio esp_driver_i2c esp_driver_spi esp_driver_uart esp_driver_usb_serial_jtag esp_partition esp_timer
)

# Public, so that what includes the headers is compiled as the library was: a pixel must be the same
# in both, and the headers have inline functions of their own.
if(CONFIG_SR_PIXEL_RGB565)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC SR_PIXEL_RGB565)
else()
    target_compile_definitions(${COMPONENT_LIB} PUBLIC SR_PIXEL_RGB565_SWAPPED)
endif()
if(CONFIG_SR_HOT_IN_IRAM)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC "SR_HOT_SECTION=\".iram1.sr_hot\"")
endif()

# After the project's own optimisation, so it wins.
if(CONFIG_SR_OPTIMIZE_O2)
    target_compile_options(${COMPONENT_LIB} PRIVATE -O2)
endif()

# ESP-IDF compiles with -Wextra: these are what the README says to turn off with it.
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wno-unused-parameter
    -Wno-missing-field-initializers
    -Wno-implicit-fallthrough
)
