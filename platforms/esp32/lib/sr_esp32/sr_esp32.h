#pragma once

#include <stdint.h>
#include "sr_backbuffer.h"

/**
 *  @file sr_esp32.h
 *  Describes what an ESP32 program needs around sr_backbuffer.h, on ESP-IDF's APIs alone.
 *
 *  - **Memory:** sr_esp32_allocator() for the libraries' own data and sr_esp32_pixel_allocator()
 *    for pixels that are sent to a panel.
 *  - **The second core:** sr_esp32_run_parallel() runs jobs on both cores.
 *    sr_esp32_thread_count() and sr_esp32_worker_stack_used() describe the worker thread it uses.
 */

#ifdef __cplusplus
extern "C" {
#endif

/** The worker thread's stack, in bytes, from internal RAM. 8192 by default. Set it for the whole build. */
#ifndef SR_ESP32_WORKER_STACK
#define SR_ESP32_WORKER_STACK 8192
#endif

/** The internal RAM that sr_esp32_allocator() leaves free for ESP-IDF, in bytes. 16384 by default. Set it for the whole build. */
#ifndef SR_ESP32_INTERNAL_RESERVE
#define SR_ESP32_INTERNAL_RESERVE 16384
#endif

/**
 *  Returns the allocator for the libraries' own data: blocks of up to 4 KB come from internal RAM
 *  while that leaves SR_ESP32_INTERNAL_RESERVE free there, and the rest from PSRAM. Without PSRAM,
 *  every block is internal and nothing is held back. Any task can use it. sr_allocator_usage()
 *  tells what it holds.
 *  @return the allocator. Each call returns the same one.
 */
sr_allocator_t sr_esp32_allocator(void);

/**
 *  Returns the allocator for pixels that are sent to a panel: DMA-capable internal RAM, in blocks
 *  aligned to 16 bytes. Any task can use it. sr_allocator_usage() tells what it holds.
 *  @return the allocator. Each call returns the same one.
 */
sr_allocator_t sr_esp32_pixel_allocator(void);

/**
 *  Runs jobs on both cores, as an sr_run_parallel_t, and returns once they have all run. If jobs
 *  are already running, whether another task's or the one that calls this, the calling task runs
 *  all of the new ones itself. It also does so when there is no worker thread.
 *  @param job      the job.
 *  @param data     passed to every job.
 *  @param count    how many jobs to run.
 */
void sr_esp32_run_parallel(sr_job_t job, void* data, uint32_t count);

/**
 *  Returns how many threads sr_esp32_run_parallel() runs jobs on, the calling one included.
 *  @return 2 once the worker thread has started, otherwise 1.
 */
uint32_t sr_esp32_thread_count(void);

/**
 *  Returns the most of its stack that the worker thread has used, for choosing
 *  SR_ESP32_WORKER_STACK.
 *  @return the bytes used since it started, or 0 if there is no worker thread.
 */
uint32_t sr_esp32_worker_stack_used(void);

#ifdef __cplusplus
}
#endif
