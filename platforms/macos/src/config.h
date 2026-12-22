#pragma once

// The macOS platform's defaults for an app's display (app_config_t in app.h), which the app
// can change in app_configure: a backbuffer of this size, before the rotation, shown with each
// of its pixels as this many screen pixels across; 0 for the scale of the display the window is
// on (2 on a Retina display, 1 on others: a backbuffer pixel per point).
#define MACOS_DEFAULT_WIDTH         640
#define MACOS_DEFAULT_HEIGHT        480
#define MACOS_DEFAULT_PIXEL_SIZE    0
