#pragma once

//#define SCREEN_WIDTH          240
//#define SCREEN_HEIGHT         536
#define SCREEN_WIDTH          720
#define SCREEN_HEIGHT         (SCREEN_WIDTH * 16 / 9)
#define SCREEN_NAME           "SDLBackbuffer"
#define SCREEN_BORDER         4
// 1: present in step with the display's refresh, which caps the frame rate at it (120 fps on a
// ProMotion display); 0: present at once, uncapped, to see the true frame rate (it may tear).
// Can be set from the build flags.
#ifndef SCREEN_VSYNC
#define SCREEN_VSYNC          1
#endif
// 0: a backbuffer that holds the whole window; otherwise a banded display, drawn and sent in
// bands of this many rows, as on a board whose frame doesn't fit in internal RAM (see
// sr_display_create). Can be set from the build flags.
#ifndef SCREEN_BAND_ROWS
#define SCREEN_BAND_ROWS      0
#endif
