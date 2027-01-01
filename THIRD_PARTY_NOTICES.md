# Third-party notices

The library (`lib/`: `sr_backbuffer.h`, `sr_3d.h`, `nuklear_backbuffer.h` and `.c`) is this
repository's own work under the zlib licence ([LICENSE](LICENSE)), and a product built with it
needn't carry any notice. The only work of someone else's in it, the glyphs of `sr_3d.h`'s debug
font, is public domain.

This file lists everything else in the repository that isn't its own work: what it is, where it
is, its licence and what a product that includes it has to carry. Licence texts that the files
don't carry themselves are at the end.

| What | Where | Licence | A product that includes it carries |
|---|---|---|---|
| [Nuklear](#nuklear) 4.13.4 | `external/Nuklear-4.13.4/` | MIT or public domain | nothing, taken as public domain |
| [Noto](#fonts) Sans, Sans Mono and Serif | `apps/content/fonts/noto_*.h`, Sans Mono 13pt in `apps/ruin_dash/resources/ruin_dash_fonts.srpack` | OFL 1.1 | its notice and the OFL, at the end of each file and in `apps/ruin_dash/resources/OFL.txt` |
| [ProggyClean](#fonts) | `apps/content/fonts/proggy_clean_8pt_7b.h` | MIT | its notice, at the end of the file |
| [Minogram 6x10](#fonts) | `apps/content/fonts/minogram_6x10.h`, `.xbm`, `apps/ruin_dash/resources/ruin_dash_fonts.srpack` | CC0 1.0 | nothing |
| [font8x8](#fonts) | `apps/content/fonts/font8x8_basic.h`, `lib/sr_3d/sr_3d.h`, `apps/ruin_dash/resources/ruin_dash_fonts.srpack` | public domain | nothing |
| [Mini Characters](#meshes) | `apps/content/meshes/character_male_g.h`, `apps/demo/meshes/test_character.h` | CC0 1.0 | nothing |
| [Mini Arena](#meshes), its soldier among it | `apps/scene_raid/resources/raid.srpack`, `apps/pack_viewer/resources/arena.srpack` | CC0 1.0 | nothing |
| [Mini Forest](#meshes), the archer among it | `apps/ruin_dash/resources/ruin_dash.srpack`, `apps/ruin_dash/make_pack_reference/*.h` | CC0 1.0 | nothing |
| [Utah Teapot](#meshes) | `apps/content/meshes/utah_teapot.h`, `examples/resources/resources/teapot.srpack` | the University of Utah's terms | its name and origin, in its credits |
| [LilyGO's panel code](#esp32-drivers-and-boards) | `platforms/esp32/lib/sr_esp32_board/panel_st7789.cpp`, `panel_rm67162.cpp` | MIT | LilyGO's notice, [below](#mit-licence) |
| [SensorLib](#esp32-drivers-and-boards) | `platforms/esp32/lib/sr_esp32_board/touch_cst816.c` | MIT | its notice, [below](#mit-licence) |
| [LilyGO's board definition](#esp32-drivers-and-boards) | `platforms/esp32/boards/*.json` | MIT | nothing: build files, not in the firmware |

## Nuklear

[Nuklear](https://github.com/Immediate-Mode-UI/Nuklear) 4.13.4, by Micha Mettke and its
contributors, under the MIT licence or in the public domain, whichever the user prefers
(`external/Nuklear-4.13.4/LICENSE`). This repository has edited `nuklear.h` and the demo's
`common/canvas.c`, `overview.c`, `style_configurator.c` and `calculator.c`; `demo/demo.c` is its
own.

`nuklear.h` also holds Sean Barrett's stb_rect_pack and stb_truetype (MIT or public domain) and
Tristan Grimmer's ProggyClean.ttf (MIT). They are compiled only with `NK_INCLUDE_FONT_BAKING` and
`NK_INCLUDE_DEFAULT_FONT`, which `nuklear_backbuffer.c` doesn't define, so a product built with
it doesn't include them.

## Fonts

Each file in `apps/content/fonts` says where it came from. `tools/fonts/make_fonts.py` makes the
ones that can be remade.

- `noto_sans_regular_8pt_7b.h`, `noto_sans_regular_13pt_7b.h`,
  `noto_sans_mono_regular_8pt_7b.h`, `noto_sans_mono_regular_13pt_7b.h`,
  `noto_serif_regular_7pt_7b.h` and `noto_serif_regular_12pt_7b.h`:
  [Noto](https://github.com/notofonts/latin-greek-cyrillic) Sans, Sans Mono and Serif, Copyright
  2022 The Noto Project Authors, under the SIL Open Font License 1.1. Each file ends with the
  licence, which has to go with every copy of the font, in source or compiled: an asset pack
  holding one ships it beside it, as Ruin Dash's `resources/OFL.txt` does.
- `proggy_clean_8pt_7b.h`: [ProggyClean](https://github.com/bluescan/proggyfonts), Copyright (c)
  2004, 2005 Tristan Grimmer, under the MIT licence, which the file ends with.
- `minogram_6x10.h` and `minogram_6x10.xbm`: Minogram 6x10 from frostyfreeze's
  [Pixel bitmap fonts](https://frostyfreeze.itch.io/pixel-bitmap-fonts-png-xml), based on
  datagoblin's [Monogram](https://datagoblin.itch.io/monogram), both CC0 1.0.
- `font8x8_basic.h`, and the glyphs of `sr_3d.h`'s debug font: Daniel Hepper's
  [font8x8](https://github.com/dhepper/font8x8), from Marcel Sondaar's and IBM's VGA fonts,
  public domain.

## Meshes

- `character_male_g.h` and its copy for the regression tests `test_character.h`: character-male-g from
  [Mini Characters](https://kenney.nl/assets/mini-characters) 2.0 by Kenney ([www.kenney.nl](https://www.kenney.nl)), CC0 1.0
  (`apps/content/meshes/kenney_mini_characters_license.txt`).
- Every mesh in `apps/ruin_dash/resources/ruin_dash.srpack` but character-male-g, and their
  headers in `apps/ruin_dash/make_pack_reference`, the archer (`character_archer.h`) with its
  bow and arrow among them: [Mini Forest](https://kenney.nl/assets/mini-forest) 1.0 by Kenney,
  CC0 1.0 (`apps/ruin_dash/make_pack_reference/kenney_mini_forest_license.txt`).
- Every mesh in `apps/scene_raid/resources/raid.srpack` and `apps/pack_viewer/resources/arena.srpack`:
  [Mini Arena](https://kenney.nl/assets/mini-arena) 1.1 by Kenney, CC0 1.0
  (`apps/scene_raid/kenney_mini_arena_license.txt`).
- `utah_teapot.h`, and `teapot.srpack` made from it: the Utah Teapot, from the
  [University of Utah](https://graphics.cs.utah.edu/teapot/) (version 1987, Frank Crow, triangle
  mesh resolution 5). Its files are free for any use, commercial use included. Utah asks that the
  model, and anything substantially derived from it, be identified as a Utah Teapot (or Modified
  Utah Teapot) and its origin at the University of Utah acknowledged. It comes "as is", without
  warranty of any kind. `apps/demo/tests_3d_teapot.c` records how it was exported.

## ESP32 drivers and boards

These are in the ESP32 platform layer, not the library. Each source file names what it is based on.

- `platforms/esp32/lib/sr_esp32_board/panel_st7789.cpp`: the ST7789's initialisation is LilyGO's, from the
  lv_demos example of [T-Display-S3](https://github.com/Xinyuan-LilyGO/T-Display-S3),
  Copyright (c) 2022 Xinyuan-LilyGO, MIT.
- `platforms/esp32/lib/sr_esp32_board/panel_rm67162.cpp`: based on LilyGO's RM67162 driver (`rm67162.cpp` in
  the examples of [T-Display-S3-AMOLED](https://github.com/Xinyuan-LilyGO/T-Display-S3-AMOLED)),
  Copyright (c) 2023 Xinyuan-LilyGO, MIT.
- `platforms/esp32/lib/sr_esp32_board/touch_cst816.c`: reads the CST816's registers as
  [SensorLib](https://github.com/lewisxhe/SensorLib)'s `TouchDrvCST816.cpp` does, Copyright (c)
  2023 lewis he, MIT.
- `platforms/esp32/boards/lilygo-t-display-s3.json`: LilyGO's board definition
  (`boards/lilygo-t-displays3.json` in T-Display-S3 as first published, Copyright (c) 2022
  Xinyuan-LilyGO, MIT), with `-DARDUINO_USB_MODE=1` added and its name changed.
  `lilygo-t-display-s3-amoled.json` and `waveshare-esp32-s3-touch-amoled.json` are copies of it
  with their name and URL changed, and the Waveshare one's vendor.

`panel_sh8601.cpp` and the other drivers are this repository's own.

## MIT licence

For the files above under the MIT licence that don't carry it themselves:

```
Copyright (c) 2022 Xinyuan-LilyGO (T-Display-S3)
Copyright (c) 2023 Xinyuan-LilyGO (T-Display-S3-AMOLED)
Copyright (c) 2023 lewis he (SensorLib)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

Everything not listed here is this repository's own: the icons, `apps/demo/gear.xbm`, the cube
and buckyball meshes and the Unity exporter (`unity_exporter/`) among them.
