#pragma once

// The Windows platform's defaults for an app's display (app_config_t in app.h), which the app
// can change in app_configure: a backbuffer of this size, before the rotation, shown with each
// of its pixels as this many screen pixels across; 0 for the scale of the monitor the
// window is on, its DPI / 96 rounded (2 at 200%, so a backbuffer pixel per logical pixel).
#define WINDOWS_DEFAULT_WIDTH       640
#define WINDOWS_DEFAULT_HEIGHT      480
#ifndef WINDOWS_DEFAULT_PIXEL_SIZE
#define WINDOWS_DEFAULT_PIXEL_SIZE  0
#endif
