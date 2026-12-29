// The C# bindings' side in C: see sr_unity.h. build.sh builds it with the library and
// generated/exports.c into one file, in Unity's own SR_PIXEL_XRGB8888.
#include <assert.h>
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <pthread/qos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "sr_unity.h"
#define MINOGRAM_6X10_IMPLEMENTATION
#include "minogram_6x10.h"

#if !defined(SR_PIXEL_XRGB8888)
#error "sr_unity.c copies XRGB8888 pixels"
#endif

// ---------------------------------------------------------------------------------------
// Threads and asserts

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// Under a key, not in __thread variables: macOS never unloads a library that has any, though
// dlclose() says that it did, and Unity would go on with the old one after a build.
static pthread_key_t thread_key;
static sr_unity_thread_t* threads;

__attribute__((constructor)) static void threads_start(void)
{
    if (pthread_key_create(&thread_key, NULL) != 0) { abort(); }
}

// As the library is closed.
__attribute__((destructor)) static void threads_end(void)
{
    pthread_key_delete(thread_key);
    while (threads != NULL)
    {
        sr_unity_thread_t* next = threads->next;
        free(threads);
        threads = next;
    }
}

sr_unity_thread_t* sr_unity_thread(void)
{
    sr_unity_thread_t* thread = (sr_unity_thread_t*)pthread_getspecific(thread_key);
    if (thread != NULL) { return thread; }
    thread = (sr_unity_thread_t*)calloc(1, sizeof(sr_unity_thread_t));
    if (thread == NULL || pthread_setspecific(thread_key, thread) != 0) { abort(); }
    pthread_mutex_lock(&lock);
    thread->next = threads;
    threads = thread;
    pthread_mutex_unlock(&lock);
    return thread;
}

// Jumps back to what was called last on a thread, whose error says what failed.
static void __attribute__((noreturn)) thread_failed(const sr_unity_thread_t* thread)
{
    if (thread->called == NULL)
    {
        fprintf(stderr, "%s\n", thread->error);
        abort();
    }
    _longjmp(*thread->called, 1);
}

void sr_unity_assert_failed(const char* expression, const char* file, int32_t line)
{
    sr_unity_thread_t* thread = sr_unity_thread();
    const char* name = strrchr(file, '/');
    snprintf(thread->error, sizeof(thread->error), "%s:%d: assertion failed: %s", name != NULL ? name + 1 : file, (int)line, expression);
    thread_failed(thread);
}

const char* sr_unity_error(void)
{
    return sr_unity_thread()->error;
}

// ---------------------------------------------------------------------------------------
// The threads that 3D is drawn on

// As platforms/posix/platform_posix.c's pool: each worker waits on start, takes jobs until none are
// left, then posts done. These also stop, as the library can't be closed while a thread is in it, and
// catch what fails in a job. They never call C#.
static struct
{
    pthread_t workers[SR_UNITY_THREADS_MAX - 1];
    uint32_t started;                   // How many workers there are. They stay when fewer are asked for.
    uint32_t threads;                   // sr_unity_threads()'s, or 0 until it is first asked for.
    dispatch_semaphore_t start;
    dispatch_semaphore_t done;
    bool stopping;
    uint32_t running;                   // Not 0 while jobs run, atomic.
    sr_job_t job;
    void* data;
    uint32_t count;
    uint32_t next;                      // The next job's index, atomic.
    uint32_t failed;                    // Not 0 once an assert has failed in a job, atomic.
    char error[sizeof(((sr_unity_thread_t*)NULL)->error)];  // What the first was.
} pool;

uint32_t sr_unity_threads(void)
{
    if (pool.threads == 0)
    {
        const long processors = sysconf(_SC_NPROCESSORS_ONLN);
        pool.threads = processors < 1 ? 1 : processors > SR_UNITY_THREADS_MAX ? SR_UNITY_THREADS_MAX : (uint32_t)processors;
    }
    return pool.threads;
}

void sr_unity_set_threads(uint32_t count)
{
    assert(count >= 1 && count <= SR_UNITY_THREADS_MAX);
    pool.threads = count;
}

// Runs a job. An assert that fails in it ends that job alone: the others are run, and pool_run
// then fails on the thread that C# called from.
static void pool_job(uint32_t index)
{
#if defined(NDEBUG)
    pool.job(pool.data, index);
#else
    jmp_buf here;
    sr_unity_thread_t* const thread = sr_unity_thread();
    jmp_buf* const outer = thread->called;
    thread->called = &here;
    if (_setjmp(here) == 0) { pool.job(pool.data, index); }
    else if (__atomic_exchange_n(&pool.failed, 1u, __ATOMIC_RELAXED) == 0) { memcpy(pool.error, thread->error, sizeof(pool.error)); }
    thread->called = outer;
#endif
}

static void pool_work(void)
{
    for (;;)
    {
        const uint32_t index = __atomic_fetch_add(&pool.next, 1u, __ATOMIC_RELAXED);
        if (index >= pool.count) { return; }
        pool_job(index);
    }
}

static void* pool_worker(void* data)
{
    for (;;)
    {
        dispatch_semaphore_wait(pool.start, DISPATCH_TIME_FOREVER);
        if (pool.stopping) { return data; }
        pool_work();
        dispatch_semaphore_signal(pool.done);
    }
}

// Starts workers until there are count, or as many as there can be.
static void pool_grow(uint32_t count)
{
    if (pool.started >= count) { return; }
    if (pool.start == NULL)
    {
        pool.start = dispatch_semaphore_create(0);
        pool.done = dispatch_semaphore_create(0);
        if (pool.start == NULL || pool.done == NULL) { abort(); }
    }
    // As urgent as Unity's main thread, which waits for them: otherwise macOS may keep them on the
    // slower processors.
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_set_qos_class_np(&attributes, QOS_CLASS_USER_INTERACTIVE, 0);
    while (pool.started < count && pthread_create(&pool.workers[pool.started], &attributes, pool_worker, NULL) == 0) { ++pool.started; }
    pthread_attr_destroy(&attributes);
}

// The displays' sr_display_t::run.
static void pool_run(sr_job_t job, void* data, uint32_t count)
{
    // On another thread's jobs, or one alone, there is nobody to share them with.
    if (count <= 1 || sr_unity_threads() == 1 || __atomic_exchange_n(&pool.running, 1u, __ATOMIC_ACQUIRE) != 0)
    {
        sr_run_serial(job, data, count);
        return;
    }
    const uint32_t others = sr_unity_threads() - 1;
    pool_grow(others);
    pool.job = job;
    pool.data = data;
    pool.count = count;
    pool.failed = 0;
    __atomic_store_n(&pool.next, 0u, __ATOMIC_RELAXED);
    // No more than there are jobs for, beside this thread's.
    uint32_t woken = others < count - 1 ? others : count - 1;
    if (woken > pool.started) { woken = pool.started; }
    for (uint32_t i = 0; i < woken; ++i) { dispatch_semaphore_signal(pool.start); }
    pool_work();
    for (uint32_t i = 0; i < woken; ++i) { dispatch_semaphore_wait(pool.done, DISPATCH_TIME_FOREVER); }
    const bool failed = pool.failed != 0;
    sr_unity_thread_t* const thread = failed ? sr_unity_thread() : NULL;
    if (failed) { memcpy(thread->error, pool.error, sizeof(thread->error)); }
    __atomic_store_n(&pool.running, 0u, __ATOMIC_RELEASE);
    if (failed) { thread_failed(thread); }
}

// Before the library is closed, not as it is: threads that end then would wait for the loader, which
// waits for them.
static void pool_stop(void)
{
    if (pool.start == NULL) { return; }
    pool.stopping = true;
    for (uint32_t i = 0; i < pool.started; ++i) { dispatch_semaphore_signal(pool.start); }
    for (uint32_t i = 0; i < pool.started; ++i) { pthread_join(pool.workers[i], NULL); }
    dispatch_release(pool.start);
    dispatch_release(pool.done);
    memset(&pool, 0, sizeof(pool));
}

// ---------------------------------------------------------------------------------------
// Memory

// What precedes each block. C# reads state, the 8 bytes before the block, to tell an object that was
// disposed of (Library.Live): a freed block is kept for a while, so that it can.
typedef struct block_t
{
    struct block_t* previous;   // In the list of all that are allocated, or of those freed and kept.
    struct block_t* next;
    size_t size;                // With this.
    uint64_t state;
} block_t;

#define BLOCK_LIVE 0x65766966c6b636f6ull
#define BLOCK_DEAD 0xdeadb10cdeadb10cull    // Library.Dead.
#define MAPPED_SIZE (64u * 1024u)           // From here on a block is pages of its own, and only its first is kept.
#define KEPT_SIZE (8u * 1024u * 1024u)      // How much is kept.

// Lists whose ends are themselves.
static block_t live = { &live, &live, 0, 0 };
static block_t kept = { &kept, &kept, 0, 0 };
static size_t kept_size;

static void block_add(block_t* list, block_t* block)
{
    block->previous = list->previous;
    block->next = list;
    block->previous->next = block;
    list->previous = block;
}

static void block_remove(block_t* block)
{
    block->previous->next = block->next;
    block->next->previous = block->previous;
}

static void* block_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    size += sizeof(block_t);
    block_t* block;
    if (size < MAPPED_SIZE) { block = (block_t*)malloc(size); }
    else
    {
        block = (block_t*)mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (block == (block_t*)MAP_FAILED) { block = NULL; }
    }
    if (block == NULL) { return NULL; }
    block->size = size;
    block->state = BLOCK_LIVE;
    pthread_mutex_lock(&lock);
    block_add(&live, block);
    pthread_mutex_unlock(&lock);
    return block + 1;
}

// Gives a block's memory back, with none of it kept.
static void block_release(block_t* block)
{
    if (block->size < MAPPED_SIZE) { free(block); }
    else { munmap(block, block->state == BLOCK_DEAD ? (size_t)getpagesize() : block->size); }
}

static size_t block_kept_size(const block_t* block)
{
    return block->size < MAPPED_SIZE ? block->size : (size_t)getpagesize();
}

static void block_free(sr_handle_t data, void* memory)
{
    SR_UNUSED(data);
    if (memory == NULL) { return; }
    block_t* block = (block_t*)memory - 1;
    pthread_mutex_lock(&lock);
    block_remove(block);
    block->state = BLOCK_DEAD;
    const size_t page = (size_t)getpagesize();
    if (block->size >= MAPPED_SIZE) { munmap((uint8_t*)block + page, block->size - page); }
    block_add(&kept, block);
    kept_size += block_kept_size(block);
    while (kept_size > KEPT_SIZE)
    {
        block_t* oldest = kept.next;
        kept_size -= block_kept_size(oldest);
        block_remove(oldest);
        block_release(oldest);
    }
    pthread_mutex_unlock(&lock);
}

const sr_allocator_t sr_unity_allocator = { .allocate = block_allocate, .free = block_free };

void sr_unity_free(void* block)
{
    block_free(sr_unity_allocator.data, block);
}

static void blocks_free(block_t* list)
{
    while (list->next != list)
    {
        block_t* block = list->next;
        block_remove(block);
        block_release(block);
    }
}

void sr_unity_free_all(void)
{
    pool_stop();
    pthread_mutex_lock(&lock);
    blocks_free(&live);
    blocks_free(&kept);
    kept_size = 0;
    pthread_mutex_unlock(&lock);
}

// ---------------------------------------------------------------------------------------
// SR.Texture's display

// Copies the frame into the texture, whose memory is the display's data while it is presented.
static void display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(x);
    SR_UNUSED(y);
    uint32_t* texture = (uint32_t*)display->data.ptr;
    for (int32_t row_index = h - 1; row_index >= 0; --row_index)
    {
        const sr_pixel_t* row = (const sr_pixel_t*)((const uint8_t*)pixels + row_index * pitch);
        for (int32_t column = 0; column < w; ++column) { *texture++ = 0xff000000u | row[column]; }
    }
}

sr_display_t* sr_unity_display_create(uint16_t width, uint16_t height)
{
    sr_display_t* display = sr_display_create(width, height, 0, sr_unity_allocator, NULL, &display_send, NULL, sr_unity_allocator);
    if (display == NULL) { return NULL; }
    display->run = &pool_run;
    display->run_threads = sr_unity_threads();
    return display;
}

void sr_unity_display_present(sr_display_t* display, uint32_t* pixels)
{
    assert(display->send == &display_send && pixels != NULL);
    display->data.ptr = pixels;
    sr_display_present(display);
    display->data.ptr = NULL;
    display->run_threads = sr_unity_threads();
}

// ---------------------------------------------------------------------------------------
// The rest

// A pack's bytes, after what finds them from the pack.
typedef struct loaded_t
{
    struct loaded_t* next;
    sr_assets_t* assets;
} loaded_t;

static loaded_t* loaded;

sr_assets_t* sr_unity_assets_load(const void* pack, uint32_t size, char* why, uint32_t why_size)
{
    loaded_t* bytes = (loaded_t*)block_allocate(sr_unity_allocator.data, sizeof(loaded_t) + size);
    if (bytes == NULL)
    {
        snprintf(why, why_size, "out of memory");
        return NULL;
    }
    memcpy(bytes + 1, pack, size);
    sr_assets_error_t refused;
    bytes->assets = sr_assets_load(bytes + 1, size, sr_unity_allocator, .error = &refused);
    if (bytes->assets == NULL)
    {
        sr_assets_error_text(&refused, why, why_size);
        sr_unity_free(bytes);
        return NULL;
    }
    pthread_mutex_lock(&lock);
    bytes->next = loaded;
    loaded = bytes;
    pthread_mutex_unlock(&lock);
    return bytes->assets;
}

void sr_unity_assets_unload(sr_assets_t* assets)
{
    pthread_mutex_lock(&lock);
    loaded_t** link = &loaded;
    while (*link != NULL && (*link)->assets != assets) { link = &(*link)->next; }
    loaded_t* bytes = *link;
    if (bytes != NULL) { *link = bytes->next; }
    pthread_mutex_unlock(&lock);
    assert(bytes != NULL && "a pack that sr_unity_assets_load() loaded");
    sr_assets_unload(assets);
    sr_unity_free(bytes);
}

const sr_font_t* sr_unity_font(void)
{
    return &minogram_6x10;
}
