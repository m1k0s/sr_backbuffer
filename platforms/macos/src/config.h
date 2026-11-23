#pragma once

// The backbuffer's size (with SCREEN_RESIZE_FOLLOW, at the start), before the display's
// rotation (90 and 270 exchange them).
//#define SCREEN_WIDTH          240
//#define SCREEN_HEIGHT         536
#define SCREEN_WIDTH          720
#define SCREEN_HEIGHT         (SCREEN_WIDTH * 16 / 9)
#define SCREEN_NAME           "Backbuffer"
#define SCREEN_BORDER         4
// How many screen pixels across each backbuffer pixel takes when the app starts: 2 is one
// per point on a Retina screen, 1 the screen's own pixels. The View menu (Command-1 to 4)
// changes it: with SCREEN_RESIZE_FIXED by resizing the window, with SCREEN_RESIZE_FOLLOW the
// backbuffer. Can be set from the build flags.
#ifndef SCREEN_PIXEL_SIZE
#define SCREEN_PIXEL_SIZE     2
#endif
// What resizing the window does: SCREEN_RESIZE_FIXED keeps the backbuffer SCREEN_WIDTH x
// SCREEN_HEIGHT and shows it at the largest whole number of screen pixels per pixel that fits,
// centred; SCREEN_RESIZE_FOLLOW gives the backbuffer the window's size divided by the pixel
// size (sr_display_resize). Can be set from the build flags.
#define SCREEN_RESIZE_FIXED   0
#define SCREEN_RESIZE_FOLLOW  1
#ifndef SCREEN_RESIZE
#define SCREEN_RESIZE         SCREEN_RESIZE_FIXED
#endif
// 1: draw a frame per refresh of the display the window is on (120 fps on a ProMotion
// display), waiting for its display link; 0: draw frames as fast as they can be drawn, to see
// the true frame rate (the screen shows the latest at each refresh). Can be set from the build
// flags.
#ifndef SCREEN_VSYNC
#define SCREEN_VSYNC          1
#endif
// 0: a backbuffer that holds the whole frame; otherwise a banded display, drawn and sent in
// bands of this many rows, as on a board whose frame doesn't fit in internal RAM (see
// sr_display_create). Can be set from the build flags.
#ifndef SCREEN_BAND_ROWS
#define SCREEN_BAND_ROWS      0
#endif
