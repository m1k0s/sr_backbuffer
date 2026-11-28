// The parts of platform.h that every POSIX desktop shares: the clock (platform_millis,
// platform_micros, platform_micros64) and the thread pool (platform_thread_count,
// platform_run_parallel, platform_stack), a worker per CPU core after the first on pthreads,
// started on first use. The macOS app and the check driver (tools/check) build it; each provides the rest
// of platform.h.
//
// Each worker waits on start, takes job indices from next until none are left, then posts
// done. The semaphores order the job's fields before the workers read them and the workers'
// writes before platform_run_parallel returns. macOS has no unnamed POSIX semaphores
// (sem_init fails), so it uses dispatch semaphores.
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>
#include "platform.h"

#if defined(__APPLE__)
#include <dispatch/dispatch.h>
typedef dispatch_semaphore_t pool_semaphore_t;
static void pool_semaphore_init(pool_semaphore_t* semaphore) { *semaphore = dispatch_semaphore_create(0); }
static void pool_semaphore_post(pool_semaphore_t* semaphore) { dispatch_semaphore_signal(*semaphore); }
static void pool_semaphore_wait(pool_semaphore_t* semaphore) { dispatch_semaphore_wait(*semaphore, DISPATCH_TIME_FOREVER); }
#else
#include <semaphore.h>
typedef sem_t pool_semaphore_t;
static void pool_semaphore_init(pool_semaphore_t* semaphore) { sem_init(semaphore, 0, 0); }
static void pool_semaphore_post(pool_semaphore_t* semaphore) { sem_post(semaphore); }
static void pool_semaphore_wait(pool_semaphore_t* semaphore) { while (sem_wait(semaphore) != 0) {} }
#endif

uint64_t platform_micros64(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

uint32_t platform_micros(void)
{
    return (uint32_t)platform_micros64();
}

uint32_t platform_millis(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u);
}

#define POOL_MAX_WORKERS 63
static struct
{
    pthread_t threads[POOL_MAX_WORKERS];
    int32_t workers;                    // -1 until started
    pool_semaphore_t start;
    pool_semaphore_t done;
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

// Workers run until the process exits: nothing needs them stopped before then.
static void* pool_worker(void* data)
{
    SR_UNUSED(data);
    for (;;)
    {
        pool_semaphore_wait(&pool.start);
        pool_work();
        pool_semaphore_post(&pool.done);
    }
    return NULL;
}

static void pool_start(void)
{
    if (pool.workers >= 0) { return; }
    pool_semaphore_init(&pool.start);
    pool_semaphore_init(&pool.done);
    int32_t workers = (int32_t)sysconf(_SC_NPROCESSORS_ONLN) - 1;
    if (workers > POOL_MAX_WORKERS) { workers = POOL_MAX_WORKERS; }
    for (pool.workers = 0; pool.workers < workers; ++pool.workers)
    {
        if (pthread_create(&pool.threads[pool.workers], NULL, &pool_worker, NULL) != 0) { break; }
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
    for (int32_t i = 0; i < woken; ++i) { pool_semaphore_post(&pool.start); }
    pool_work();
    for (int32_t i = 0; i < woken; ++i) { pool_semaphore_wait(&pool.done); }
}

// No call tells how much of another thread's stack it has used, and stacks here are megabytes.
bool platform_stack(uint32_t thread, platform_stack_t* stack)
{
    assert(thread < platform_thread_count());
    assert(stack != NULL);
    SR_UNUSED(thread);
    SR_UNUSED(stack);
    return false;
}
