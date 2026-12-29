// The C# bindings' side in C: see sr_unity.h. build.sh (build.bat on Windows) builds it with the library
// and generated/exports.c into one file for each pixel format: Unity's own, SR_PIXEL_XRGB8888, and a board's,
// SR_PIXEL_RGB565, for a project that defines that.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sr_unity.h"
#include "thread_pool.h"
#define MINOGRAM_6X10_IMPLEMENTATION
#include "minogram_6x10.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#if !defined(SR_PIXEL_XRGB8888) && !defined(SR_PIXEL_RGB565)
#error "sr_unity.c copies XRGB8888 and RGB565 pixels"
#endif

// ---------------------------------------------------------------------------------------
// The system: a lock, what each thread has under a key, and memory in pages
//
// A key, not __thread variables: macOS never unloads a library that has any, though dlclose() says
// that it did, and Unity would go on with the old one after a build.

#if defined(_WIN32)

static SRWLOCK lock = SRWLOCK_INIT;
static void lock_take(void) { AcquireSRWLockExclusive(&lock); }
static void lock_give(void) { ReleaseSRWLockExclusive(&lock); }

static DWORD thread_key;
static bool thread_key_create(void) { thread_key = TlsAlloc(); return thread_key != TLS_OUT_OF_INDEXES; }
static void thread_key_delete(void) { TlsFree(thread_key); }
static void* thread_key_get(void) { return TlsGetValue(thread_key); }
static bool thread_key_set(void* value) { return TlsSetValue(thread_key, value) != 0; }

static size_t page_size(void)
{
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    return system.dwPageSize;
}

static void* pages_allocate(size_t size) { return VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); }

// All but the first. Their addresses stay taken until pages_free().
static void pages_free_rest(void* pages, size_t size) { VirtualFree((uint8_t*)pages + page_size(), size - page_size(), MEM_DECOMMIT); }

static void pages_free(void* pages, size_t size)
{
    SR_UNUSED(size);
    VirtualFree(pages, 0, MEM_RELEASE);
}

#else

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static void lock_take(void) { pthread_mutex_lock(&lock); }
static void lock_give(void) { pthread_mutex_unlock(&lock); }

static pthread_key_t thread_key;
static bool thread_key_create(void) { return pthread_key_create(&thread_key, NULL) == 0; }
static void thread_key_delete(void) { pthread_key_delete(thread_key); }
static void* thread_key_get(void) { return pthread_getspecific(thread_key); }
static bool thread_key_set(void* value) { return pthread_setspecific(thread_key, value) == 0; }

static size_t page_size(void) { return (size_t)getpagesize(); }

static void* pages_allocate(size_t size)
{
    void* pages = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return pages == MAP_FAILED ? NULL : pages;
}

// All but the first.
static void pages_free_rest(void* pages, size_t size) { munmap((uint8_t*)pages + page_size(), size - page_size()); }

static void pages_free(void* pages, size_t size) { munmap(pages, size); }

#endif

// ---------------------------------------------------------------------------------------
// Threads and asserts

static sr_unity_thread_t* threads;

// As the library is opened.
static void threads_start(void)
{
    if (!thread_key_create()) { abort(); }
}

// As it is closed.
static void threads_end(void)
{
    thread_key_delete();
    while (threads != NULL)
    {
        sr_unity_thread_t* next = threads->next;
        free(threads);
        threads = next;
    }
}

#if defined(_WIN32)
BOOL WINAPI DllMain(HINSTANCE library, DWORD reason, LPVOID exiting)
{
    SR_UNUSED(library);
    if (reason == DLL_PROCESS_ATTACH) { threads_start(); }
    // A process that exits has stopped its other threads wherever they were, even in malloc().
    if (reason == DLL_PROCESS_DETACH && exiting == NULL) { threads_end(); }
    return TRUE;
}
#else
__attribute__((constructor)) static void library_opened(void) { threads_start(); }
__attribute__((destructor)) static void library_closed(void) { threads_end(); }
#endif

sr_unity_thread_t* sr_unity_thread(void)
{
    sr_unity_thread_t* thread = (sr_unity_thread_t*)thread_key_get();
    if (thread != NULL) { return thread; }
    thread = (sr_unity_thread_t*)calloc(1, sizeof(sr_unity_thread_t));
    if (thread == NULL || !thread_key_set(thread)) { abort(); }
    lock_take();
    thread->next = threads;
    threads = thread;
    lock_give();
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
    SR_UNITY_JUMP(*thread->called);
}

void sr_unity_assert_failed(const char* expression, const char* file, int32_t line)
{
    sr_unity_thread_t* thread = sr_unity_thread();
    snprintf(thread->error, sizeof(thread->error), "%s:%d: assertion failed: %s", sr_unity_file_name(file), (int)line, expression);
    thread_failed(thread);
}

const char* sr_unity_error(void)
{
    return sr_unity_thread()->error;
}

// ---------------------------------------------------------------------------------------
// The threads that 3D is drawn on

#if SR_UNITY_THREADS_MAX > THREAD_POOL_THREADS_MAX
#error "SR_UNITY_THREADS_MAX is more than thread_pool.h's pool can have"
#endif

// The Web's threads start once the page's own has returned to the browser, so one that waits here for
// them to start could wait for ever: 3D is drawn on that one alone.
#if defined(__EMSCRIPTEN__)
#define THREADS_AT_FIRST 1
#else
#define THREADS_AT_FIRST thread_pool_processors()
#endif

// What display_run adds to platforms/desktop/thread_pool.c's pool, which it shares with the desktops.
// The pool's threads never call C#.
static struct
{
    uint32_t threads;                   // sr_unity_threads()'s, or 0 until it is first asked for.
    uint32_t running;                   // Not 0 while jobs run, atomic.
    sr_job_t job;
    void* data;
    uint32_t failed;                    // Not 0 once an assert has failed in a job, atomic.
    char error[sizeof(((sr_unity_thread_t*)NULL)->error)];  // What the first was.
} jobs;

uint32_t sr_unity_threads(void)
{
    if (jobs.threads == 0)
    {
        const uint32_t processors = THREADS_AT_FIRST;
        jobs.threads = processors > SR_UNITY_THREADS_MAX ? SR_UNITY_THREADS_MAX : processors;
    }
    return jobs.threads;
}

void sr_unity_set_threads(uint32_t count)
{
    assert(count >= 1 && count <= SR_UNITY_THREADS_MAX);
#if defined(__EMSCRIPTEN__)
    SR_UNUSED(count);
#else
    jobs.threads = count;
#endif
}

// Runs a job. An assert that fails in it ends that job alone: the others are run, and display_run
// then fails on the thread that C# called from.
static void job_caught(void* data, uint32_t index)
{
    SR_UNUSED(data);
#if defined(NDEBUG)
    jobs.job(jobs.data, index);
#else
    jmp_buf here;
    sr_unity_thread_t* const thread = sr_unity_thread();
    jmp_buf* const outer = thread->called;
    thread->called = &here;
    if (SR_UNITY_SET_JUMP(here) == 0) { jobs.job(jobs.data, index); }
    else if (__atomic_exchange_n(&jobs.failed, 1u, __ATOMIC_RELAXED) == 0) { memcpy(jobs.error, thread->error, sizeof(jobs.error)); }
    thread->called = outer;
#endif
}

// The displays' sr_display_t::run.
static void display_run(sr_job_t job, void* data, uint32_t count)
{
    const uint32_t thread_count = sr_unity_threads();
    // On another thread's jobs, or one alone, there is nobody to share them with.
    if (count <= 1 || thread_count == 1 || __atomic_exchange_n(&jobs.running, 1u, __ATOMIC_ACQUIRE) != 0)
    {
        sr_run_serial(job, data, count);
        return;
    }
    jobs.job = job;
    jobs.data = data;
    jobs.failed = 0;
    thread_pool_start(thread_count, NULL);
    thread_pool_run(thread_count, &job_caught, NULL, count);
    const bool failed = jobs.failed != 0;
    sr_unity_thread_t* const thread = failed ? sr_unity_thread() : NULL;
    if (failed) { memcpy(thread->error, jobs.error, sizeof(thread->error)); }
    __atomic_store_n(&jobs.running, 0u, __ATOMIC_RELEASE);
    if (failed) { thread_failed(thread); }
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
#if defined(__EMSCRIPTEN__)
#define MAPPED_SIZE SIZE_MAX                // No block is pages of its own: the Web can't give some of them back.
#else
#define MAPPED_SIZE (64u * 1024u)           // From here on a block is pages of its own, and only its first is kept.
#endif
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
    block_t* block = (block_t*)(size < MAPPED_SIZE ? malloc(size) : pages_allocate(size));
    if (block == NULL) { return NULL; }
    block->size = size;
    block->state = BLOCK_LIVE;
    lock_take();
    block_add(&live, block);
    lock_give();
    return block + 1;
}

// Gives a block's memory back, with none of it kept.
static void block_release(block_t* block)
{
    if (block->size < MAPPED_SIZE) { free(block); }
    else { pages_free(block, block->state == BLOCK_DEAD ? page_size() : block->size); }
}

static size_t block_kept_size(const block_t* block)
{
    return block->size < MAPPED_SIZE ? block->size : page_size();
}

static void block_free(sr_handle_t data, void* memory)
{
    SR_UNUSED(data);
    if (memory == NULL) { return; }
    block_t* block = (block_t*)memory - 1;
    lock_take();
    block_remove(block);
    block->state = BLOCK_DEAD;
    if (block->size >= MAPPED_SIZE) { pages_free_rest(block, block->size); }
    block_add(&kept, block);
    kept_size += block_kept_size(block);
    while (kept_size > KEPT_SIZE)
    {
        block_t* oldest = kept.next;
        kept_size -= block_kept_size(oldest);
        block_remove(oldest);
        block_release(oldest);
    }
    lock_give();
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
    // Before the library is closed, as thread_pool_stop asks.
    thread_pool_stop();
    jobs.threads = 0;
    lock_take();
    blocks_free(&live);
    blocks_free(&kept);
    kept_size = 0;
    lock_give();
}

// ---------------------------------------------------------------------------------------
// SR.Display

// A pixel as the texture holds it, opaque.
static inline uint32_t texture_pixel(sr_pixel_t pixel)
{
#if defined(SR_PIXEL_RGB565)
    return sr_unity_bgra32_of_565(pixel);
#else
    return 0xff000000u | pixel;
#endif
}

// Copies the frame into the texture, whose memory is the display's data while it is presented.
static void display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(x);
    SR_UNUSED(y);
    uint32_t* texture = (uint32_t*)display->data.ptr;
    for (int32_t row_index = h - 1; row_index >= 0; --row_index)
    {
        const sr_pixel_t* row = (const sr_pixel_t*)((const uint8_t*)pixels + row_index * pitch);
        for (int32_t column = 0; column < w; ++column) { *texture++ = texture_pixel(row[column]); }
    }
}

sr_display_t* sr_unity_display_create(uint16_t width, uint16_t height)
{
    sr_display_t* display = sr_display_create(width, height, 0, sr_unity_allocator, NULL, &display_send, NULL, sr_unity_allocator);
    if (display == NULL) { return NULL; }
    display->run = &display_run;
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
    lock_take();
    bytes->next = loaded;
    loaded = bytes;
    lock_give();
    return bytes->assets;
}

void sr_unity_assets_unload(sr_assets_t* assets)
{
    lock_take();
    loaded_t** link = &loaded;
    while (*link != NULL && (*link)->assets != assets) { link = &(*link)->next; }
    loaded_t* bytes = *link;
    if (bytes != NULL) { *link = bytes->next; }
    lock_give();
    assert(bytes != NULL && "a pack that sr_unity_assets_load() loaded");
    sr_assets_unload(assets);
    sr_unity_free(bytes);
}

const sr_font_t* sr_unity_font(void)
{
    return &minogram_6x10;
}
