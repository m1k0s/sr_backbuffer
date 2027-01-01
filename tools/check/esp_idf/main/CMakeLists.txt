# A program for one of our boards: esp_idf.sh names it, as in -D SR_CHECK_BOARD=sr_esp32_board_...
if(SR_CHECK_BOARD)
    idf_component_register(SRCS "board.c")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BOARD=${SR_CHECK_BOARD})
    return()
endif()

# standalone.c is tools/check's, which esp_idf.sh copies here, and it makes the files in resources/,
# which resources.c reads. ESP-IDF starts app_main().
idf_component_register(SRCS "main.c" "resources.c" "standalone.c" PRIV_REQUIRES esp_partition)
set_source_files_properties("standalone.c" PROPERTIES COMPILE_DEFINITIONS "main=standalone_main")
sr_backbuffer_create_resources_image(flashed ../resources)
