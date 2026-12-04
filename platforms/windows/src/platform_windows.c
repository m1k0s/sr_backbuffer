// The parts of platform.h that don't need the window, as platforms/posix/platform_posix.c
// gives them on the POSIX desktops: the clock (platform_millis, platform_micros,
// platform_micros64), on the performance counter, and the thread pool (platform_thread_count,
// platform_run_parallel, platform_stack), a worker per logical processor after the first,
// started on first use, and the memory (platform_memory); and the default allocator
// (desktop_allocator). main_windows.c provides the rest of platform.h.
//
// Each worker waits on start, takes job indices from next until none are left, then releases
// done. The semaphores order the job's fields before the workers read them and the workers'
// writes before platform_run_parallel returns.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <assert.h>
#include <malloc.h>
#include <stdlib.h>
#include "platform.h"
#include "platform_desktop.h"

// The performance counter's ticks per second, read once (it is fixed at boot).
static uint64_t counter_frequency(void)
{
    static uint64_t frequency;
    if (frequency == 0)
    {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        frequency = (uint64_t)f.QuadPart;
    }
    return frequency;
}

// The counter in units of 1/scale seconds, without overflowing the multiplication.
static uint64_t counter_time(uint64_t scale)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    const uint64_t ticks = (uint64_t)t.QuadPart;
    const uint64_t frequency = counter_frequency();
    return ticks / frequency * scale + ticks % frequency * scale / frequency;
}

uint64_t platform_micros64(void)
{
    return counter_time(1000000u);
}

uint32_t platform_micros(void)
{
    return (uint32_t)platform_micros64();
}

uint32_t platform_millis(void)
{
    return (uint32_t)counter_time(1000u);
}

#define POOL_MAX_WORKERS 63
static struct
{
    HANDLE threads[POOL_MAX_WORKERS];
    int32_t workers;                    // -1 until started
    HANDLE start;
    HANDLE done;
    sr_job_t job;
    void* data;
    uint32_t count;
    volatile LONG next;
} pool = { .workers = -1 };

static void pool_work(void)
{
    for (;;)
    {
        const uint32_t index = (uint32_t)InterlockedIncrement(&pool.next) - 1;
        if (index >= pool.count) { break; }
        pool.job(pool.data, index);
    }
}

// Workers run until the process exits: nothing needs them stopped before then.
static DWORD WINAPI pool_worker(LPVOID data)
{
    SR_UNUSED(data);
    for (;;)
    {
        WaitForSingleObject(pool.start, INFINITE);
        pool_work();
        ReleaseSemaphore(pool.done, 1, NULL);
    }
}

static void pool_start(void)
{
    if (pool.workers >= 0) { return; }
    pool.start = CreateSemaphoreW(NULL, 0, POOL_MAX_WORKERS, NULL);
    pool.done = CreateSemaphoreW(NULL, 0, POOL_MAX_WORKERS, NULL);
    int32_t workers = (int32_t)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS) - 1;
    if (workers > POOL_MAX_WORKERS) { workers = POOL_MAX_WORKERS; }
    for (pool.workers = 0; pool.workers < workers; ++pool.workers)
    {
        pool.threads[pool.workers] = CreateThread(NULL, 0, &pool_worker, NULL, 0, NULL);
        if (pool.threads[pool.workers] == NULL) { break; }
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
    InterlockedExchange(&pool.next, 0);
    // Wake no more workers than there are jobs for, beside this thread's.
    const int32_t woken = count > 1 ? ((uint32_t)pool.workers < count - 1 ? pool.workers : (int32_t)(count - 1)) : 0;
    if (woken > 0) { ReleaseSemaphore(pool.start, woken, NULL); }
    pool_work();
    for (int32_t i = 0; i < woken; ++i) { WaitForSingleObject(pool.done, INFINITE); }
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

// The default allocator's blocks, in bytes, as malloc sizes them (_msize): those not yet freed
// and the most there have been. Interlocked: the pool's workers allocate too.
static volatile LONG64 allocator_used;
static volatile LONG64 allocator_peak;

static void* allocator_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    void* block = malloc(size);
    if (block != NULL)
    {
        const LONG64 bytes = (LONG64)_msize(block);
        const LONG64 used = InterlockedExchangeAdd64(&allocator_used, bytes) + bytes;
        LONG64 peak = allocator_peak;
        while (used > peak)
        {
            const LONG64 seen = InterlockedCompareExchange64(&allocator_peak, used, peak);
            if (seen == peak) { break; }
            peak = seen;
        }
    }
    return block;
}

static void allocator_free(sr_handle_t data, void* block)
{
    SR_UNUSED(data);
    if (block == NULL) { return; }
    InterlockedExchangeAdd64(&allocator_used, -(LONG64)_msize(block));
    free(block);
}

// malloc gets more from the system as it needs to: it has no size or largest block to tell.
static bool allocator_usage(sr_handle_t data, sr_allocator_usage_t* usage)
{
    SR_UNUSED(data);
    usage->size = 0;
    usage->used = (size_t)InterlockedCompareExchange64(&allocator_used, 0, 0);
    usage->largest = 0;
    usage->peak = (size_t)InterlockedCompareExchange64(&allocator_peak, 0, 0);
    return true;
}

sr_allocator_t desktop_allocator(void)
{
    return (sr_allocator_t){ .data = { .ptr = NULL }, .allocate = &allocator_allocate, .free = &allocator_free, .usage = &allocator_usage };
}

// Windows' heap keeps no total of what is allocated from it, so used is the committed memory
// only this process can use (PrivateUsage): the heap's, and the stacks' and static data's too.
// psapi.h makes GetProcessMemoryInfo kernel32's K32GetProcessMemoryInfo, which needs no
// library of its own.
bool platform_memory(platform_memory_t* memory)
{
    assert(memory != NULL);
    MEMORYSTATUSEX system = { .dwLength = sizeof(system) };
    const bool system_known = GlobalMemoryStatusEx(&system) != 0;
    PROCESS_MEMORY_COUNTERS_EX process = { .cb = sizeof(process) };
    const bool process_known = GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&process, sizeof(process)) != 0;
    if (!system_known && !process_known) { return false; }
    memory->system_total = system_known ? system.ullTotalPhys : 0;
    memory->system_free = system_known ? system.ullAvailPhys : 0;
    memory->resident = process_known ? process.WorkingSetSize : 0;
    memory->used = process_known ? process.PrivateUsage : 0;
    return true;
}
