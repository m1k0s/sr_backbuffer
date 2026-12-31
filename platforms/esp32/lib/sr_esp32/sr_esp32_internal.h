#pragma once

#include "sr_backbuffer.h"

// What creates a display needs of sr_esp32 and its users don't.

#ifdef __cplusplus
extern "C" {
#endif

// Has the display draw 3D on both cores (sr_esp32_run_parallel), starting the worker thread that
// takes unless it is running already, as it is never stopped. The thread is on the core that the
// calling task isn't on and at its priority: call it from the task that will draw. Call it straight
// after the display's pixels are allocated. The thread's stack needs internal RAM too, which small
// allocations fill: once a test had made them first, there was no room for the stack and every job
// ran on one core. Without the memory, which it logs, or on a chip with one core, the display draws
// on the calling task alone.
void sr_esp32_display_use_worker(sr_display_t* display);

#ifdef __cplusplus
}
#endif
