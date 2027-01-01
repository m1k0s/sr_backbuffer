# Drawing on a board's touch screen

This ESP-IDF project draws where the screen is touched, and its BOOT button clears the drawing. It
shows how to use one of the boards that `sr_esp32_board.h` supports: one call starts the board and
makes its display, then `sr_esp32_board_read_touch()` and `sr_esp32_board_read_buttons()` read it.

It needs ESP-IDF 5.5 or later. Build it and run it from this folder:

```bash
idf.py set-target esp32s3
idf.py menuconfig                 # Example > Board
idf.py flash monitor
```

With [PlatformIO](https://platformio.org), run `pio run -e <env> -t upload` in this folder instead,
where `<env>` is `T-Display-S3-AMOLED-touch` or `Waveshare-S3-Touch-AMOLED`.

In ESP-IDF, it takes the library from this repository, whose folder must be called `sr_backbuffer`. In a project
of your own, `main/idf_component.yml` names the repository's URL instead, as does `lib_deps` in `platformio.ini`.

| Board | Notes |
|---|---|
| LilyGO T-Display-S3-AMOLED with touch | The default. |
| Waveshare ESP32-S3-Touch-AMOLED-1.8 | V1 and V2. |

Choose the board that you have: on another one, the screen usually stays dark and nothing is logged.

Both boards' touch controllers place one finger at a time. On those with a CST816 or CST820 (the
T-Display-S3-AMOLED and the Waveshare V2), a second finger ends the line until one is left. On the
Waveshare V1, the line jumps to the newer finger.
