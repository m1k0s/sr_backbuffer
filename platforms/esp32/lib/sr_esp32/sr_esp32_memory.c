// The allocators of sr_esp32.h. Empty for another platform, whose build may take in the folder.
#if defined(ESP_PLATFORM)

#include <esp_heap_caps.h>
#include "sr_esp32.h"

// The largest block that goes to internal RAM. Not CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL, malloc's
// own limit, which is 4 KB in the Arduino core's libraries and 16 KB by default in ESP-IDF.
#define INTERNAL_BLOCK_MAX 4096

// What larger blocks in PSRAM are aligned to, in bytes: the longest line that the ESP32-S3's data
// cache can have (32 by default). A z-buffer is cleared and drawn in segments of 64 bytes, each of
// which takes a line more when it starts inside one: 3D sprites on rows of 320 pixels took 12%
// longer with the depths 16 bytes past a line, or 4. Where texels start made no difference. Apps
// gain at most 0.4%: this is mostly so that timings don't change with where the heap puts a block.
#define PSRAM_ALIGNMENT 64

// An allocator's blocks, in bytes, as the heap sizes them: those not yet freed and the most there
// have been. Atomic, as any task allocates.
typedef struct
{
    size_t used;
    size_t peak;
} allocator_bytes_t;

static void allocator_bytes_add(allocator_bytes_t* bytes, void* block)
{
    const size_t used = __atomic_add_fetch(&bytes->used, heap_caps_get_allocated_size(block), __ATOMIC_RELAXED);
    size_t peak = __atomic_load_n(&bytes->peak, __ATOMIC_RELAXED);
    while (used > peak && !__atomic_compare_exchange_n(&bytes->peak, &peak, used, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

static void allocator_bytes_remove(allocator_bytes_t* bytes, void* block)
{
    __atomic_sub_fetch(&bytes->used, heap_caps_get_allocated_size(block), __ATOMIC_RELAXED);
}

// Fills in usage for an allocator whose blocks come from the heaps with these MALLOC_CAP_ bits.
static void allocator_bytes_usage(const allocator_bytes_t* bytes, uint32_t caps, sr_allocator_usage_t* usage)
{
    usage->size = heap_caps_get_total_size(caps);
    usage->used = __atomic_load_n(&bytes->used, __ATOMIC_RELAXED);
    usage->largest = heap_caps_get_largest_free_block(caps);
    usage->peak = __atomic_load_n(&bytes->peak, __ATOMIC_RELAXED);
}

static allocator_bytes_t data_bytes;
static allocator_bytes_t pixel_bytes;

// Small blocks go to internal RAM: the full-screen 3D scene ran 4% slower with its own in PSRAM.
// SR_ESP32_INTERNAL_RESERVE stays free, as ESP-IDF and the drivers allocate some as they run and
// that scene's blocks took all but 500 bytes without it. A guess with margin: the scene ran as
// fast with it as without.
static void* data_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    const bool internal = size <= INTERNAL_BLOCK_MAX && heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL) >= size + SR_ESP32_INTERNAL_RESERVE;
    void* block = NULL;
#if defined(CONFIG_SPIRAM)
    if (size > INTERNAL_BLOCK_MAX) { block = heap_caps_aligned_alloc(PSRAM_ALIGNMENT, size, MALLOC_CAP_SPIRAM); }
#endif
    if (block == NULL) { block = heap_caps_malloc_prefer(size, 2, internal ? MALLOC_CAP_INTERNAL | MALLOC_CAP_DEFAULT : MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT); }
    if (block != NULL) { allocator_bytes_add(&data_bytes, block); }
    return block;
}

static void data_free(sr_handle_t data, void* block)
{
    SR_UNUSED(data);
    if (block == NULL) { return; }
    allocator_bytes_remove(&data_bytes, block);
    heap_caps_free(block);
}

// The heap it allocates from is the default one, internal RAM and PSRAM together.
static bool data_usage(sr_handle_t data, sr_allocator_usage_t* usage)
{
    SR_UNUSED(data);
    allocator_bytes_usage(&data_bytes, MALLOC_CAP_DEFAULT, usage);
    return true;
}

static void* pixel_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    // Aligned for the ESP32-S3's vector instructions (sh8601_interleave).
    void* block = heap_caps_aligned_alloc(16, size, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (block != NULL) { allocator_bytes_add(&pixel_bytes, block); }
    return block;
}

static void pixel_free(sr_handle_t data, void* block)
{
    SR_UNUSED(data);
    if (block == NULL) { return; }
    allocator_bytes_remove(&pixel_bytes, block);
    heap_caps_free(block);
}

static bool pixel_usage(sr_handle_t data, sr_allocator_usage_t* usage)
{
    SR_UNUSED(data);
    allocator_bytes_usage(&pixel_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL, usage);
    return true;
}

sr_allocator_t sr_esp32_allocator(void)
{
    const sr_allocator_t allocator = { .allocate = &data_allocate, .free = &data_free, .usage = &data_usage };
    return allocator;
}

sr_allocator_t sr_esp32_pixel_allocator(void)
{
    const sr_allocator_t allocator = { .allocate = &pixel_allocate, .free = &pixel_free, .usage = &pixel_usage };
    return allocator;
}

#endif
