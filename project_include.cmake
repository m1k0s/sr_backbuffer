# What a project that depends on this component can call in its CMake files. ESP-IDF reads this file by
# itself, before any component's CMakeLists.txt.

# sr_backbuffer_create_resources_image(PARTITION FOLDER)
#
# Packs the files in FOLDER and flashes the pack with the program, at the start of PARTITION, for
# sr_esp32_resources_open() to open (sr_esp32.h). Call it in a component's CMakeLists.txt, after
# idf_component_register():
#
#   sr_backbuffer_create_resources_image(resources ../resources)
#
# PARTITION is the label of a data partition in the project's partition table, of any subtype. FOLDER
# is relative to the CMakeLists.txt that calls this. Every build packs the folder again, so a changed
# file needs nothing else. `idf.py flash` writes the program and the pack, and `idf.py PARTITION-flash`
# writes only the pack.
#
# The pack has every file in the folder and in the folders inside it, apart from those whose names
# start with a dot, and a list of them that it adds: manifest.txt, which the folder itself can't have.
#
# The build fails if the partition table has no such partition or the pack is larger than it. Neither
# stops `idf.py menuconfig`, which chooses the partition table.
function(sr_backbuffer_create_resources_image partition folder)
    get_filename_component(folder "${folder}" ABSOLUTE)
    if(NOT IS_DIRECTORY "${folder}")
        message(FATAL_ERROR "sr_backbuffer_create_resources_image: there is no folder ${folder}")
    endif()

    partition_table_get_partition_info(size "--partition-name ${partition}" "size")
    partition_table_get_partition_info(offset "--partition-name ${partition}" "offset")
    if(NOT size OR NOT offset)
        fail_at_build_time(${partition}_resources
            "sr_backbuffer_create_resources_image: the partition table has no partition ${partition}")
        return()
    endif()

    idf_build_get_property(python PYTHON)
    idf_build_get_property(build_dir BUILD_DIR)
    # Not .bin, as the program is PROJECT.bin in the same folder and may have the partition's name.
    set(image "${build_dir}/${partition}.pack")
    # In every build, as CMake can't watch a folder for new files. The tool doesn't rewrite an unchanged pack.
    add_custom_target(${partition}_resources ALL
        COMMAND ${python} "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/tools/pack_resources.py" "${folder}" "${image}" --max ${size}
        BYPRODUCTS "${image}"
        VERBATIM
    )

    idf_component_get_property(main_args esptool_py FLASH_ARGS)
    idf_component_get_property(sub_args esptool_py FLASH_SUB_ARGS)
    esptool_py_flash_target(${partition}-flash "${main_args}" "${sub_args}")
    foreach(target ${partition}-flash flash)
        esptool_py_flash_to_partition(${target} "${partition}" "${image}")
        add_dependencies(${target} ${partition}_resources)
    endforeach()
endfunction()
