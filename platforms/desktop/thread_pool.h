// Threads that share jobs, for the desktops' platform_run_parallel (platform_posix.c,
// platform_windows.c) and for the Unity package's C# bindings (unity_exporter/native/sr_unity.c),
// which build this without the rest of the platform.
//
// A process has one pool, which starts with no workers. Only one thread may be in these functions
// at a time: jobs can't call them, and a caller that several threads call sees to it itself.
#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <stdint.h>
#include "sr_backbuffer.h"

#ifdef __cplusplus
extern "C" {
#endif

// The most threads a pool has, the calling one included.
#define THREAD_POOL_THREADS_MAX 64

// How many threads the machine can run at once, its logical processors: 1 to
// THREAD_POOL_THREADS_MAX.
uint32_t thread_pool_processors(void);

// Starts workers until the pool has this many threads (1 to THREAD_POOL_THREADS_MAX), the calling
// one included, and returns how many it has: fewer if the system gives no more, more if it had
// them already, as workers stay until thread_pool_stop. Each new worker calls started, unless it
// is NULL, with its number, from 1 on, before this returns.
uint32_t thread_pool_start(uint32_t threads, void (*started)(uint32_t thread));

// Runs job(data, 0) to job(data, count - 1), in any order, on at most this many of the pool's
// threads (1 or more), the calling one included, and returns once all have. Workers that aren't
// needed stay asleep.
void thread_pool_run(uint32_t threads, sr_job_t job, void* data, uint32_t count);

// Ends the workers and waits until they have, leaving the pool as at first. For a library that is
// about to be closed, as a worker still in it would be left in code that is gone: call it before
// closing starts, not from a destructor, as threads that end wait for the loader. An app doesn't
// need to: its workers end with the process.
void thread_pool_stop(void);

#ifdef __cplusplus
}
#endif

#endif // THREAD_POOL_H
