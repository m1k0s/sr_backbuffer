// The parts of platform.h that every POSIX desktop shares: the clock (platform_millis,
// platform_micros, platform_micros64, and desktop_clock_us, _ns and _fix), the thread
// pool (platform_thread_count, platform_run_parallel, platform_stack), a worker per CPU core
// after the first on pthreads, started on first use, and the memory (platform_memory); the
// default allocator (desktop_allocator); and the file system calls platform_files.c makes
// (desktop_file_open and the rest). The macOS and Linux apps and the check driver (tools/check)
// build it; each provides the rest of platform.h.
//
// Each worker waits on start, takes job indices from next until none are left, then posts
// done. The semaphores order the job's fields before the workers read them and the workers'
// writes before platform_run_parallel returns. macOS has no unnamed POSIX semaphores (sem_init
// fails), so it uses dispatch semaphores. Atomics are gcc's and clang's __atomic builtins, which
// C99 builds take: every compiler that builds this file has them.
//
// Each thread records its stack's bounds where it starts (thread_stack_record): the app's thread
// in pool_start, which platform_thread_count and platform_run_parallel call first from it, and
// each worker before pool_start returns. platform_stack scans them from any thread: the lowest
// resident page is the deepest the thread has reached, as a stack's pages stay once touched.
#if !defined(__APPLE__)
#define _GNU_SOURCE                     // pthread_getattr_np
#endif
#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include "platform.h"
#include "platform_desktop.h"

#if defined(__APPLE__)
#include <dispatch/dispatch.h>
#include <malloc/malloc.h>
#include <mach/mach.h>
#include <sys/sysctl.h>
typedef dispatch_semaphore_t pool_semaphore_t;
static void pool_semaphore_init(pool_semaphore_t* semaphore) { *semaphore = dispatch_semaphore_create(0); }
static void pool_semaphore_post(pool_semaphore_t* semaphore) { dispatch_semaphore_signal(*semaphore); }
static void pool_semaphore_wait(pool_semaphore_t* semaphore) { dispatch_semaphore_wait(*semaphore, DISPATCH_TIME_FOREVER); }
#else
#include <malloc.h>
#include <semaphore.h>
#include <stdio.h>
typedef sem_t pool_semaphore_t;
static void pool_semaphore_init(pool_semaphore_t* semaphore) { sem_init(semaphore, 0, 0); }
static void pool_semaphore_post(pool_semaphore_t* semaphore) { sem_post(semaphore); }
static void pool_semaphore_wait(pool_semaphore_t* semaphore) { while (sem_wait(semaphore) != 0) {} }
#endif

static uint64_t clock_fixed_us = DESKTOP_CLOCK_FREE;

uint64_t desktop_clock_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

uint64_t desktop_clock_ns(void)
{
#if defined(__APPLE__)
    // CLOCK_MONOTONIC counts whole microseconds there.
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
#endif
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
    uint32_t next;                      // the next job's index, atomic
} pool = { .workers = -1 };

// Each thread's stack, [low, high), as platform_stack numbers them: 0 the app's, then the
// workers'. Each is written once, by its own thread, before pool_start returns.
static struct
{
    uintptr_t low;
    uintptr_t high;
} thread_stacks[POOL_MAX_WORKERS + 1];

static void thread_stack_record(uint32_t thread)
{
    uintptr_t low = 0;
    uintptr_t high = 0;
#if defined(__APPLE__)
    // The address is the stack's top, where it starts.
    high = (uintptr_t)pthread_get_stackaddr_np(pthread_self());
    low = high - (uintptr_t)pthread_get_stacksize_np(pthread_self());
#else
    // The main thread's size is its limit (ulimit -s), most of it not yet mapped.
    pthread_attr_t attributes;
    if (pthread_getattr_np(pthread_self(), &attributes) == 0)
    {
        void* address = NULL;
        size_t size = 0;
        if (pthread_attr_getstack(&attributes, &address, &size) == 0)
        {
            low = (uintptr_t)address;
            high = low + (uintptr_t)size;
        }
        pthread_attr_destroy(&attributes);
    }
#endif
    thread_stacks[thread].low = low;
    thread_stacks[thread].high = high;
}

// The probe is each thread's share of a run of jobs: a gap between two is a thread with none.
static void pool_work(void)
{
    SR_PROBE_BEGIN(pool_work);
    for (;;)
    {
        const uint32_t index = __atomic_fetch_add(&pool.next, 1u, __ATOMIC_RELAXED);
        if (index >= pool.count) { break; }
        pool.job(pool.data, index);
    }
    SR_PROBE_END(pool_work);
}

// Workers run until the process exits: nothing needs them stopped before then.
static void* pool_worker(void* data)
{
    thread_stack_record((uint32_t)(uintptr_t)data);
    desktop_profiler_thread((uint32_t)(uintptr_t)data);
    pool_semaphore_post(&pool.done);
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
    thread_stack_record(0);
    desktop_profiler_thread(0);
    int32_t workers = (int32_t)sysconf(_SC_NPROCESSORS_ONLN) - 1;
    if (workers > POOL_MAX_WORKERS) { workers = POOL_MAX_WORKERS; }
    for (pool.workers = 0; pool.workers < workers; ++pool.workers)
    {
        void* thread = (void*)(uintptr_t)(pool.workers + 1);
        if (pthread_create(&pool.threads[pool.workers], NULL, &pool_worker, thread) != 0) { break; }
    }
    // Each worker posts done once its stack is recorded.
    for (int32_t i = 0; i < pool.workers; ++i) { pool_semaphore_wait(&pool.done); }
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
    __atomic_store_n(&pool.next, 0u, __ATOMIC_RELAXED);
    // Wake no more workers than there are jobs for, beside this thread's.
    const int32_t woken = count > 1 ? ((uint32_t)pool.workers < count - 1 ? pool.workers : (int32_t)(count - 1)) : 0;
    for (int32_t i = 0; i < woken; ++i) { pool_semaphore_post(&pool.start); }
    pool_work();
    for (int32_t i = 0; i < woken; ++i) { pool_semaphore_wait(&pool.done); }
}

// The deepest page touched, found as the lowest that mincore says is resident. Its vector is
// unsigned char on Linux, char on macOS, where every byte of anonymous memory has
// MINCORE_ANONYMOUS set and a page compressed or paged out counts as touched. The scan runs from
// the top down, a chunk at a time, and stops at the first page not mapped: on Linux, the main
// thread's stack is mapped only as deep as it has grown, and mincore fails on a chunk reaching
// below that, so that one is asked page by page. A page swapped out reads there as untouched.
#if defined(__APPLE__)
typedef char mincore_vector_t;
#define MINCORE_TOUCHED (MINCORE_INCORE | MINCORE_PAGED_OUT)
#else
typedef unsigned char mincore_vector_t;
#define MINCORE_TOUCHED 1
#endif
#define STACK_SCAN_PAGES 256

bool platform_stack(uint32_t thread, platform_stack_t* stack)
{
    assert(thread < platform_thread_count());
    assert(stack != NULL);
    const uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE);
    const uintptr_t low = (thread_stacks[thread].low + page - 1) & ~(page - 1);
    const uintptr_t high = thread_stacks[thread].high;
    if (low >= high) { return false; }
    // macOS's workers' stacks don't end on a page: the scan takes in the page holding the top.
    const uintptr_t scan_high = (high + page - 1) & ~(page - 1);
    uintptr_t deepest = high;
    mincore_vector_t resident[STACK_SCAN_PAGES];
    bool mapped = true;
    for (uintptr_t chunk_high = scan_high; chunk_high > low && mapped;)
    {
        const uintptr_t pages = (chunk_high - low) / page < STACK_SCAN_PAGES ? (chunk_high - low) / page : STACK_SCAN_PAGES;
        const uintptr_t chunk = chunk_high - pages * page;
        if (mincore((void*)chunk, (size_t)(pages * page), resident) != 0)
        {
            for (uintptr_t i = pages; i-- > 0;)
            {
                if (mincore((void*)(chunk + i * page), (size_t)page, &resident[i]) != 0)
                {
                    mapped = false;
                    memset(resident, 0, (size_t)(i + 1) * sizeof(resident[0]));
                    break;
                }
            }
        }
        for (uintptr_t i = 0; i < pages; ++i)
        {
            if ((resident[i] & MINCORE_TOUCHED) != 0) { deepest = chunk + i * page; break; }
        }
        chunk_high = chunk;
    }
    stack->size = (uint32_t)(high - low);
    stack->used = (uint32_t)(high - deepest);
    return true;
}

// The default allocator's blocks, in bytes, as malloc sizes them: those not yet freed and the
// most there have been. Atomic: the pool's workers allocate too.
static size_t allocator_used;
static size_t allocator_peak;

#if defined(__APPLE__)
#define ALLOCATOR_BLOCK_SIZE(block) malloc_size(block)
#else
#define ALLOCATOR_BLOCK_SIZE(block) malloc_usable_size(block)
#endif

static void* allocator_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    void* block = malloc(size);
    if (block != NULL)
    {
        const size_t bytes = ALLOCATOR_BLOCK_SIZE(block);
        const size_t used = __atomic_add_fetch(&allocator_used, bytes, __ATOMIC_RELAXED);
        size_t peak = __atomic_load_n(&allocator_peak, __ATOMIC_RELAXED);
        while (used > peak && !__atomic_compare_exchange_n(&allocator_peak, &peak, used, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
        desktop_profiler_allocated(block, bytes);
    }
    return block;
}

static void allocator_free(sr_handle_t data, void* block)
{
    SR_UNUSED(data);
    if (block == NULL) { return; }
    const size_t bytes = ALLOCATOR_BLOCK_SIZE(block);
    __atomic_sub_fetch(&allocator_used, bytes, __ATOMIC_RELAXED);
    desktop_profiler_freed(block, bytes);
    free(block);
}

// malloc gets more from the system as it needs to: it has no size or largest block to tell.
static bool allocator_usage(sr_handle_t data, sr_allocator_usage_t* usage)
{
    SR_UNUSED(data);
    usage->size = 0;
    usage->used = __atomic_load_n(&allocator_used, __ATOMIC_RELAXED);
    usage->largest = 0;
    usage->peak = __atomic_load_n(&allocator_peak, __ATOMIC_RELAXED);
    return true;
}

sr_allocator_t desktop_allocator(void)
{
    return (sr_allocator_t){ .data = { .ptr = NULL }, .allocate = &allocator_allocate, .free = &allocator_free, .usage = &allocator_usage };
}

#if defined(__APPLE__)

bool platform_memory(platform_memory_t* memory)
{
    assert(memory != NULL);
    uint64_t total = 0;
    size_t total_size = sizeof(total);
    if (sysctlbyname("hw.memsize", &total, &total_size, NULL, 0) != 0) { total = 0; }
    // What Activity Monitor counts as available: the free pages, the file cache (external) and
    // what apps have marked purgeable. The free count leaves out speculative pages, which are
    // file cache too and counted in external.
    uint64_t available = 0;
    vm_statistics64_data_t vm;
    mach_msg_type_number_t vm_count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vm, &vm_count) == KERN_SUCCESS)
    {
        available = ((uint64_t)vm.free_count + vm.external_page_count + vm.purgeable_count) * vm_kernel_page_size;
    }
    // The footprint, as Activity Monitor's Memory column shows it: resident_size leaves out
    // memory that has been compressed.
    uint64_t resident = 0;
    task_vm_info_data_t task;
    mach_msg_type_number_t task_count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&task, &task_count) == KERN_SUCCESS)
    {
        resident = task.phys_footprint;
    }
    // Every malloc zone's, summed.
    malloc_statistics_t heap;
    malloc_zone_statistics(NULL, &heap);
    memory->system_total = total;
    memory->system_free = available;
    memory->resident = resident;
    memory->used = heap.size_in_use;
    return true;
}

#else

// A line of /proc/meminfo, in bytes: 0 if it isn't there.
static uint64_t meminfo_value(const char* text, const char* key)
{
    const char* line = strstr(text, key);
    return line != NULL ? (uint64_t)strtoull(line + strlen(key), NULL, 10) * 1024u : 0;
}

bool platform_memory(platform_memory_t* memory)
{
    assert(memory != NULL);
    // Its values are in kB, and the two needed are near its top.
    char text[512];
    size_t length = 0;
    FILE* file = fopen("/proc/meminfo", "r");
    if (file != NULL)
    {
        length = fread(text, 1, sizeof(text) - 1, file);
        fclose(file);
    }
    text[length] = 0;
    // statm's second value is the resident set, in pages.
    uint64_t resident = 0;
    file = fopen("/proc/self/statm", "r");
    if (file != NULL)
    {
        uint64_t size = 0;
        uint64_t pages = 0;
        if (fscanf(file, "%" SCNu64 " %" SCNu64, &size, &pages) == 2) { resident = pages * (uint64_t)sysconf(_SC_PAGESIZE); }
        fclose(file);
    }
    // The heap's chunks in use and the blocks it mapped on their own.
    uint64_t used = 0;
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
    const struct mallinfo2 heap = mallinfo2();
    used = (uint64_t)heap.uordblks + (uint64_t)heap.hblkhd;
#endif
    const uint64_t total = meminfo_value(text, "MemTotal:");
    const uint64_t available = meminfo_value(text, "MemAvailable:");
    if (total == 0 && available == 0 && resident == 0 && used == 0) { return false; }
    memory->system_total = total;
    memory->system_free = available;
    memory->resident = resident;
    memory->used = used;
    return true;
}

#endif

FILE* desktop_file_open(const char* path, const char* mode)
{
    return fopen(path, mode);
}

// MAP_PRIVATE and read only: the pages stay clean, backed by the file. A file renamed over it
// (platform_file_write) leaves the mapping on the old one.
const void* desktop_file_map(FILE* file, uint32_t size)
{
    void* data = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fileno(file), 0);
    return data != MAP_FAILED ? data : NULL;
}

void desktop_file_unmap(const void* data, uint32_t size)
{
    munmap((void*)data, size);
}

// fsync, not macOS's F_FULLFSYNC, which flushes the whole drive's cache and takes far longer:
// the rename after it is what keeps a file whole through a crash.
void desktop_file_sync(FILE* file)
{
    fsync(fileno(file));
}

bool desktop_file_replace(const char* from, const char* to)
{
    return rename(from, to) == 0;
}

bool desktop_folder_make(const char* path)
{
    return mkdir(path, 0755) == 0 || errno == EEXIST;
}

// f_bavail leaves out the blocks the file system keeps for root. The counts are in f_frsize
// units, which macOS scales up for a large volume so that they fit its 32-bit counts.
bool desktop_filesystem(const char* path, platform_filesystem_t* filesystem)
{
    struct statvfs status;
    if (statvfs(path, &status) != 0)
    {
        return false;
    }
    const uint64_t block = status.f_frsize != 0 ? (uint64_t)status.f_frsize : (uint64_t)status.f_bsize;
    filesystem->total = (uint64_t)status.f_blocks * block;
    filesystem->free = (uint64_t)status.f_bfree * block;
    filesystem->available = (uint64_t)status.f_bavail * block;
    return true;
}
