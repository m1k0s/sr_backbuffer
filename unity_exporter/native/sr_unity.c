// The C# bindings' side in C: see sr_unity.h. build.sh builds it with the library and
// generated/exports.c into one file, in Unity's own SR_PIXEL_XRGB8888.
#include <assert.h>
#include <pthread.h>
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

void sr_unity_assert_failed(const char* expression, const char* file, int32_t line)
{
    sr_unity_thread_t* thread = sr_unity_thread();
    const char* name = strrchr(file, '/');
    snprintf(thread->error, sizeof(thread->error), "%s:%d: assertion failed: %s", name != NULL ? name + 1 : file, (int)line, expression);
    if (thread->called == NULL)
    {
        fprintf(stderr, "%s\n", thread->error);
        abort();
    }
    _longjmp(*thread->called, 1);
}

const char* sr_unity_error(void)
{
    return sr_unity_thread()->error;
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
    pthread_mutex_lock(&lock);
    blocks_free(&live);
    blocks_free(&kept);
    kept_size = 0;
    pthread_mutex_unlock(&lock);
}

// ---------------------------------------------------------------------------------------
// The rest

void sr_unity_copy_pixels(const sr_backbuffer_t* backbuffer, uint32_t* pixels)
{
    assert((backbuffer->type & sr_backbuffer_type_pixmap) != 0);
    for (int32_t y = backbuffer->height - 1; y >= 0; --y)
    {
        const sr_pixel_t* row = (const sr_pixel_t*)(backbuffer->buffer + y * backbuffer->pitch);
        for (int32_t x = 0; x < backbuffer->width; ++x) { *pixels++ = 0xff000000u | row[x]; }
    }
}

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
