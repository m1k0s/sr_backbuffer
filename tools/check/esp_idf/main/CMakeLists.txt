# standalone.c is tools/check's, which esp_idf.sh copies here. ESP-IDF starts app_main().
idf_component_register(SRCS "main.c" "standalone.c")
set_source_files_properties("standalone.c" PROPERTIES COMPILE_DEFINITIONS "main=standalone_main")
