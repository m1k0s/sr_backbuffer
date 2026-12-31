#pragma once

#include <stdbool.h>

// What creates a display needs of sr_esp32 and its users don't.

#ifdef __cplusplus
extern "C" {
#endif

// Starts the worker thread that sr_esp32_run_parallel shares jobs with, on the core that the
// calling task isn't on and at its priority: call it from the task that will draw. Call it
// straight after the display's pixels are allocated. Its stack needs internal RAM too, which
// small allocations fill: once a test had made them first, there was no room for the stack and
// every job ran on one core.
// Returns false if it can't be started, for want of memory: jobs then run on the calling task, and
// it can be tried again. Returns true if it is running already, as it is never stopped, or if the
// chip has one core, where there is nothing to start.
bool sr_esp32_start_worker(void);

#ifdef __cplusplus
}
#endif
