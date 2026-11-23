// The platform hooks the coverage driver needs (see platform.h), on the host without SDL:
// time from the monotonic clock, log lines on stdout when COVERAGE_LOG is set, and the SDL
// platform's thread pool (a worker per CPU core after the first, started on first use) on
// pthreads and dispatch semaphores.
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "platform.h"

uint32_t platform_micros(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u);
}

uint32_t platform_millis(void)
{
    return platform_micros() / 1000u;
}

void platform_log(const char* text)
{
    if (getenv("COVERAGE_LOG") != NULL)
    {
        fputs(text, stdout);
    }
}

#define POOL_MAX_WORKERS 63
static struct
{
    pthread_t threads[POOL_MAX_WORKERS];
    int32_t workers;                    // -1 until started
    dispatch_semaphore_t start;
    dispatch_semaphore_t done;
    sr_job_t job;
    void* data;
    uint32_t count;
    atomic_uint next;
} pool = { .workers = -1 };

static void pool_work(void)
{
    for (;;)
    {
        const uint32_t index = atomic_fetch_add(&pool.next, 1);
        if (index >= pool.count) { break; }
        pool.job(pool.data, index);
    }
}

static void* pool_worker(void* data)
{
    SR_UNUSED(data);
    for (;;)
    {
        dispatch_semaphore_wait(pool.start, DISPATCH_TIME_FOREVER);
        pool_work();
        dispatch_semaphore_signal(pool.done);
    }
    return NULL;
}

static void pool_start(void)
{
    if (pool.workers >= 0) { return; }
    pool.start = dispatch_semaphore_create(0);
    pool.done = dispatch_semaphore_create(0);
    int32_t workers = (int32_t)sysconf(_SC_NPROCESSORS_ONLN) - 1;
    if (workers > POOL_MAX_WORKERS) { workers = POOL_MAX_WORKERS; }
    for (pool.workers = 0; pool.workers < workers; ++pool.workers)
    {
        pthread_create(&pool.threads[pool.workers], NULL, &pool_worker, NULL);
    }
}

uint32_t platform_thread_count(void)
{
    pool_start();
    return (uint32_t)pool.workers + 1;
}

void platform_run_parallel(sr_job_t job, void* data, uint32_t count)
{
    pool_start();
    pool.job = job;
    pool.data = data;
    pool.count = count;
    atomic_store(&pool.next, 0);
    // Wake no more workers than there are jobs for, beside this thread's.
    const int32_t woken = count > 1 ? ((uint32_t)pool.workers < count - 1 ? pool.workers : (int32_t)(count - 1)) : 0;
    for (int32_t i = 0; i < woken; ++i) { dispatch_semaphore_signal(pool.start); }
    pool_work();
    for (int32_t i = 0; i < woken; ++i) { dispatch_semaphore_wait(pool.done, DISPATCH_TIME_FOREVER); }
}
