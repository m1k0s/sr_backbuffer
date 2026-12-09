# lib/backbuffer

`sr_backbuffer.h` documents displays, band pixmaps and recording backbuffers in its Doxygen
(`sr_display_create`, `sr_display_present`, `sr_display_resize`): read it before changing them.
What it doesn't make obvious:

- A backbuffer's size can change between frames (`sr_display_resize`, a desktop window's
  follow mode): nothing sized to it is kept from one frame to the next unchecked.
- Content lays out from the backbuffer's size (0, 0, width, height), never from the scissor,
  which only clips (the border, or a band).
- Code that writes pixels finds a row with `sr_backbuffer_row`, never `buffer + pitch * y`, which
  is wrong for a band pixmap.
- Band pixmaps keep nothing from one frame to the next, so a frame on a banded display draws
  every pixel (the app's `draw_border` included), and nothing can read pixels back from a
  recording.
- Every public draw function starts with `sr_backbuffer_drawing` (its version, and drawing what
  was deferred into it: `sr_backbuffer_defer`), then `if (sr_backbuffer_is_recording(backbuffer))`
  and records itself; a new one must too, with what it points to copied or recorded by pointer
  as its neighbours do, and its rows (a conservative box) for filing it under bands. Replay into a band must give the same pixels as drawing the whole
  frame.
- A banded display skips a band whose recorded bytes hash as the last frame's
  (`sr_recorder_band_hash`), so the same call must record the same bytes: write records through
  `sr_record_call`, which zeroes them, and copy structs with `memcpy`.
- The recording functions and band pixmaps are internal: only displays use them.
- The fonts initialise `sr_backbuffer_t` positionally, up to `transparent`: fields after it
  are zero for an ordinary backbuffer, and new ones go there. State only a display's backbuffer
  needs goes in `sr_display_t`, reached through `display`. Copies of a backbuffer (sr_3d's
  bands) are drawn into, so its allocators live behind created backbuffers
  (`sr_backbuffer_created_t`), read only by destroy.
- Display buffers only grow, doubling, and a failed allocation leaves the display as it was.
- After changing a fill, line, blit, edge walk or scanline, run `tools/check/codegen.py --build`
  (a minute) before `tools/ci.py`, which fails on a changed pixel loop ten minutes later.
