#pragma once

// The Linux platform's defaults for an app's display (app_config_t in app.h), which the app
// can change in app_configure: a backbuffer of this size, before the rotation, shown with each
// of its pixels as this many screen pixels across; 0 for the desktop's scale, Xft.dpi / 96
// (2 at 200%, so a backbuffer pixel per logical pixel, as macOS's default of 2 is one per
// point), or 1 where X doesn't say.
#define LINUX_DEFAULT_WIDTH         640
#define LINUX_DEFAULT_HEIGHT        480
#ifndef LINUX_DEFAULT_PIXEL_SIZE
#define LINUX_DEFAULT_PIXEL_SIZE    0
#endif

// How often frames are drawn with vsync: X has no vsync for an image put into a window, so the
// platform paces them on a timer at this rate. Can be set from the build flags.
#ifndef LINUX_REFRESH_HZ
#define LINUX_REFRESH_HZ            60
#endif

// 1 to scale the frame on the X server with the RENDER extension, where the server has it
// (build.sh sets it where its header is installed: libxrender-dev); 0 to scale it on the CPU.
#ifndef LINUX_XRENDER
#define LINUX_XRENDER               0
#endif
