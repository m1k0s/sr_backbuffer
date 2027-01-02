# Drawing from files in flash

This ESP-IDF project draws a turning teapot with a caption under it, both read from files. The files are
in `resources/`, which the build packs and flashes with the program:

- `teapot.srpack`, an asset pack with the mesh. The mesh is read in place, so it takes no RAM.
- `caption.txt`, the caption.

It needs ESP-IDF 5.5 or later. Build it and run it from this folder:

```bash
idf.py set-target esp32s3
idf.py menuconfig                 # Example > Board
idf.py flash monitor
```

With [PlatformIO](https://platformio.org), run `pio run -e <env> -t upload` in this folder instead, where
`<env>` is one of those in `platformio.ini`.

It takes the library from the repository that it is in, whose folder must be called `sr_backbuffer` for
ESP-IDF. [The guide](../../docs/esp32.md) says how to add the library to a project of your own.

The boards are LilyGO's T-Display-S3-AMOLED with touch (the default) and without, LilyGO's T-Display-S3 and
Waveshare's ESP32-S3-Touch-AMOLED-1.8. Choose the one that you have: on another, the screen usually stays
dark and nothing is logged.

## Changing a file

Write another caption, then flash only the files:

```bash
echo "Hello from flash" > resources/caption.txt
idf.py resources-flash monitor              # with ESP-IDF
pio run -e <env> -t upload -t monitor       # with PlatformIO
```

The screen shows the new caption, and the program prints it when it starts. PlatformIO has no command of
its own for the files, but an upload leaves out what the board already has, so it doesn't write the
program again.

If `teapot.srpack` is missing, the program logs that and draws nothing.

## In a project of your own

1. Add a data partition to your partition table, as `partitions.csv` does here, with room for the files.
2. Name the partition and your folder in `main/CMakeLists.txt`, with
   `sr_backbuffer_create_resources_image()`, or in `platformio.ini`, with
   `custom_sr_backbuffer_resources`.
3. Open the partition with `sr_esp32_resources_open()` and find each file by its path in the folder with
   `sr_esp32_resources_find()`.

Every pack also has a `manifest.txt`, which lists its files, so the folder can't have one of its own. Files
and folders whose names start with a dot are left out.

`teapot.srpack` was made from the mesh's header in this repository, with the ids in
`main/teapot_assets.h`:

```bash
tools/assets/make_pack.py TEAPOT examples/resources/resources/teapot.srpack \
    examples/resources/main/teapot_assets.h apps/content/meshes/utah_teapot.h
```
