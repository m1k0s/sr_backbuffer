# The panel that menuconfig chose (Kconfig.projbuild).
if(CONFIG_EXAMPLE_PANEL_T_DISPLAY_S3)
    set(panel "panel_t_display_s3.c")
else()
    set(panel "panel_st7789_spi.c")
endif()
idf_component_register(
    SRCS "main.c" ${panel}
    PRIV_REQUIRES esp_driver_gpio esp_driver_spi esp_lcd esp_timer
)
