# A display on an esp_lcd panel

This ESP-IDF project draws a bouncing ball on a panel, with the number of frames it draws a second.
It shows how to use `sr_backbuffer.h` on a panel that you start with ESP-IDF's `esp_lcd`, through
`sr_esp32_display_create()` in `sr_esp32.h`.

The number can be higher than the whole frames that the panel's bus could carry. The display sends a
frame in bands of rows and leaves out those that haven't changed.

It needs ESP-IDF 5.5 or later. Build it and run it from this folder:

```bash
idf.py set-target esp32s3
idf.py menuconfig                 # Example > Panel
idf.py flash monitor
```

With [PlatformIO](https://platformio.org), run `pio run -t upload` in this folder instead.
`platformio.ini` has what `menuconfig` sets in ESP-IDF: the panel, as the file that
`build_src_filter` leaves out, and the pixel format. It uses the Arduino framework, whose ESP-IDF logs
errors alone, so the number of frames is only on the screen.

In ESP-IDF, it takes the library from this repository, whose folder must be called `sr_backbuffer`. In a project
of your own, `main/idf_component.yml` names the repository's URL instead, as does `lib_deps` in `platformio.ini`.

| Panel | File | Notes |
|---|---|---|
| LilyGO T-Display-S3, 320x170 | `main/panel_t_display_s3.c` | An ST7789 on a parallel bus. The default on an ESP32-S3. |
| ST7789 on SPI, 240x320 | `main/panel_st7789_spi.c` | Set the pins at the top of the file to how yours is wired. The default on other chips. |

## Another panel

Write a file like those two, whose `panel_start()` starts the panel with `esp_lcd` and returns its
handles and its size, and name it in `main/CMakeLists.txt`. ESP-IDF has drivers for a few
controllers, and the component registry has many more. `main.c` stays as it is.

If the picture isn't right:

- **The shapes are right but the colours are wrong.** The bytes of each pixel may be in the wrong
  order: choose the other pixel format in `menuconfig`, under Component config > sr_backbuffer. If
  only red and blue are exchanged, change the panel's `rgb_ele_order`. If the picture is a negative,
  change `esp_lcd_panel_invert_color()`.
- **The picture is shifted, with noise along an edge.** The panel shows a part of its controller's
  memory: set where it starts with `esp_lcd_panel_set_gap()`.
- **The picture is turned or mirrored.** Change `esp_lcd_panel_swap_xy()` and
  `esp_lcd_panel_mirror()`. The size that `panel_start()` returns is the turned one.
- **The program stops in an assertion about `max_transfer_bytes`.** The bus must take a whole band,
  which is `SR_ESP32_BAND_ROWS` rows.
