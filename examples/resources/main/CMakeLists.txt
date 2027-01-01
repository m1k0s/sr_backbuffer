idf_component_register(SRCS "main.c")

# Packs the files in resources/ and flashes them with the program, in the partition called resources
# (partitions.csv).
sr_backbuffer_create_resources_image(resources ../resources)
