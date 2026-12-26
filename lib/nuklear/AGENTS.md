# lib/nuklear

The renderer's modes are documented in `nuklear_backbuffer.h` (`NK_BACKBUFFER_RENDERER`,
`NK_BACKBUFFER_BLEND`, `NK_BACKBUFFER_ANTIALIAS`).

- Renderer 0's frames, without `NK_BACKBUFFER_ANTIALIAS`, must stay identical to what it drew
  before renderer 1 existed: check a change to it with `tools/check/regression.sh`.
- Renderer 1 builds thick strokes from filled shapes that share vertices so the fill rule
  leaves no gaps: keep shared vertices shared when changing it, and its maths 32-bit fixed point
  with no new divisions.
- The UI is drawn opaque. Blending costs about 14 times an opaque pixel on the ESP32 (the demo
  ran 4 times slower with it), so `NK_BACKBUFFER_BLEND` stays 0 by default.
- `NK_BACKBUFFER_WIDGETS` finds text by where it is in the frame's commands, so names are joined in
  `nk_backbuffer_render`, before `nk_clear`. A widget that Nuklear lays out without `nk_widget` needs
  an `NK_WIDGET_HOOK` of its own in `nuklear.h`, and a part clicked by itself an `NK_WIDGET_PART_HOOK`.
- `test_nuklear_strokes` and `test_nuklear_scissor` (`apps/demo/tests_nuklear_backend.c`) are the
  scenes that check it.
