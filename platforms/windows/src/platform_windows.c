// The parts of platform.h that don't need the window, as platforms/posix/platform_posix.c
// gives them on the POSIX desktops: the clock (platform_millis, platform_micros,
// platform_micros64, and desktop_clock_us, _ns and _fix), on the performance counter,
// and the threads (platform_thread_count, platform_run_parallel, platform_stack), one per
// logical processor in thread_pool.c's pool, started on first use, and the memory
// (platform_memory); the default allocator (desktop_allocator); and the file system calls
// platform_files.c makes (desktop_file_open and the rest), on wide paths. main_windows.c
// provides the rest of platform.h.
//
// Each thread records its stack's bounds where it starts (thread_stack_record): the app's thread
// in platform_thread_count, which platform_run_parallel calls first, and each worker before that
// returns. platform_stack reads them from any thread.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <assert.h>
#include <io.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include "platform.h"
#include "platform_desktop.h"
#include "thread_pool.h"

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

static uint64_t clock_fixed_us = DESKTOP_CLOCK_FREE;

uint64_t desktop_clock_us(void)
{
    return counter_time(1000000u);
}

uint64_t desktop_clock_ns(void)
{
    return counter_time(1000000000u);
}

void desktop_clock_fix(uint64_t us)
{
    clock_fixed_us = us;
}

uint64_t platform_micros64(void)
{
    return clock_fixed_us != DESKTOP_CLOCK_FREE ? clock_fixed_us : desktop_clock_us();
}

uint32_t platform_micros(void)
{
    return (uint32_t)platform_micros64();
}

uint32_t platform_millis(void)
{
    return (uint32_t)(platform_micros64() / 1000u);
}

// Each thread's stack, [low, high), as platform_stack numbers them: 0 the app's, then the
// workers'. Each is written once, by its own thread, before platform_thread_count first returns.
static struct
{
    ULONG_PTR low;
    ULONG_PTR high;
} thread_stacks[THREAD_POOL_THREADS_MAX];

static void thread_stack_record(uint32_t thread)
{
    GetCurrentThreadStackLimits(&thread_stacks[thread].low, &thread_stacks[thread].high);
}

// What each thread records as it starts.
static void thread_started(uint32_t thread)
{
    thread_stack_record(thread);
    desktop_profiler_thread(thread);
}

uint32_t platform_thread_count(void)
{
    static uint32_t threads;            // 0 until the pool has started
    if (threads == 0)
    {
        thread_started(0);
        threads = thread_pool_start(thread_pool_processors(), &thread_started);
    }
    return threads;
}

void platform_run_parallel(sr_job_t job, void* data, uint32_t count)
{
    thread_pool_run(platform_thread_count(), job, data, count);
}

// A stack is reserved whole and committed from its top down as the thread reaches each page,
// through the guard page below what is committed, and never decommitted: the lowest committed
// page that isn't the guard is the deepest the thread has reached. VirtualQuery walks the
// reservation from its bottom, a run of pages with the same state at a time.
bool platform_stack(uint32_t thread, platform_stack_t* stack)
{
    assert(thread < platform_thread_count());
    assert(stack != NULL);
    const ULONG_PTR low = thread_stacks[thread].low;
    const ULONG_PTR high = thread_stacks[thread].high;
    if (low >= high) { return false; }
    ULONG_PTR deepest = high;
    for (ULONG_PTR address = low; address < high;)
    {
        MEMORY_BASIC_INFORMATION region;
        if (VirtualQuery((LPCVOID)address, &region, sizeof(region)) == 0) { return false; }
        if (region.State == MEM_COMMIT && (region.Protect & PAGE_GUARD) == 0)
        {
            deepest = (ULONG_PTR)region.BaseAddress;
            break;
        }
        address = (ULONG_PTR)region.BaseAddress + region.RegionSize;
    }
    stack->size = (uint32_t)(high - low);
    stack->used = (uint32_t)(high - deepest);
    return true;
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
        desktop_profiler_allocated(block, (size_t)bytes);
    }
    return block;
}

static void allocator_free(sr_handle_t data, void* block)
{
    SR_UNUSED(data);
    if (block == NULL) { return; }
    const size_t bytes = _msize(block);
    InterlockedExchangeAdd64(&allocator_used, -(LONG64)bytes);
    desktop_profiler_freed(block, bytes);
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

// A UTF-8 path as the wide one Windows' calls take, which reach every name (the narrow ones
// reach only the ANSI code page's): false if it isn't UTF-8 or doesn't fit.
static bool wide_path(const char* path, wchar_t* wide, int size)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, size) > 0;
}

FILE* desktop_file_open(const char* path, const char* mode)
{
    wchar_t wide[DESKTOP_PATH_SIZE];
    wchar_t wide_mode[8];
    if (!wide_path(path, wide, DESKTOP_PATH_SIZE) || !wide_path(mode, wide_mode, 8))
    {
        return NULL;
    }
    return _wfopen(wide, wide_mode);
}

// A read-only view of the file's mapping, which keeps the file open until it is unmapped: until
// then the file can't be replaced (platform_file_write fails).
const void* desktop_file_map(FILE* file, uint32_t size)
{
    const HANDLE handle = (HANDLE)_get_osfhandle(_fileno(file));
    if (handle == INVALID_HANDLE_VALUE)
    {
        return NULL;
    }
    const HANDLE mapping = CreateFileMappingW(handle, NULL, PAGE_READONLY, 0, size, NULL);
    if (mapping == NULL)
    {
        return NULL;
    }
    const void* data = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, size);
    CloseHandle(mapping);
    return data;
}

void desktop_file_unmap(const void* data, uint32_t size)
{
    SR_UNUSED(size);
    UnmapViewOfFile(data);
}

void desktop_file_sync(FILE* file)
{
    _commit(_fileno(file));
}

bool desktop_file_replace(const char* from, const char* to)
{
    wchar_t wide_from[DESKTOP_PATH_SIZE];
    wchar_t wide_to[DESKTOP_PATH_SIZE];
    return wide_path(from, wide_from, DESKTOP_PATH_SIZE) && wide_path(to, wide_to, DESKTOP_PATH_SIZE) && MoveFileExW(wide_from, wide_to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool desktop_folder_make(const char* path)
{
    wchar_t wide[DESKTOP_PATH_SIZE];
    return wide_path(path, wide, DESKTOP_PATH_SIZE) && (CreateDirectoryW(wide, NULL) != 0 || GetLastError() == ERROR_ALREADY_EXISTS);
}

// Total and available are what the user's disk quota allows, where there is one.
bool desktop_filesystem(const char* path, platform_filesystem_t* filesystem)
{
    wchar_t wide[DESKTOP_PATH_SIZE];
    ULARGE_INTEGER available_bytes;
    ULARGE_INTEGER total_bytes;
    ULARGE_INTEGER free_bytes;
    if (!wide_path(path, wide, DESKTOP_PATH_SIZE) || GetDiskFreeSpaceExW(wide, &available_bytes, &total_bytes, &free_bytes) == 0)
    {
        return false;
    }
    filesystem->total = total_bytes.QuadPart;
    filesystem->free = free_bytes.QuadPart;
    filesystem->available = available_bytes.QuadPart;
    return true;
}
