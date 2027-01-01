// The resource packs of sr_esp32.h, which tools/pack_resources.py makes and describes the layout of.
// Empty for another platform, whose build may take in the folder.
//
// A pack is mapped whole, through the MMU and the flash cache as code and PROGMEM data are read.
// Mapping each file would run out of the ESP32-S3's MMU pages, which PSRAM shares.
#if defined(ESP_PLATFORM)

#include <assert.h>
#include <string.h>
#include <esp_partition.h>
#include "sr_esp32.h"

// The pack's header and a file's entry, little-endian as every ESP32 is.
typedef struct
{
    char magic[4];              // "SRPK"
    uint32_t version;           // PACK_VERSION
    uint32_t count;             // how many files
    uint32_t size;              // the pack's size in bytes
} pack_header_t;

typedef struct
{
    uint32_t name;              // its name's offset in the pack: UTF-8 with a 0 after it
    uint32_t offset;            // its bytes' offset, a multiple of PACK_ALIGNMENT
    uint32_t size;              // how many bytes
    uint32_t reserved;          // 0
} pack_entry_t;

#define PACK_VERSION 1
#define PACK_ALIGNMENT 16

static const pack_entry_t* pack_entries(const sr_esp32_resources_t* resources)
{
    return (const pack_entry_t*)(resources->pack + sizeof(pack_header_t));
}

// Whether the entries' names and files lie in the pack, so that finding one needn't check. The
// entries themselves must.
static bool pack_valid(const sr_esp32_resources_t* resources)
{
    const pack_entry_t* entries = pack_entries(resources);
    for (uint32_t i = 0; i < resources->count; ++i)
    {
        const pack_entry_t* entry = &entries[i];
        if (entry->name >= resources->size || memchr(resources->pack + entry->name, '\0', resources->size - entry->name) == NULL) { return false; }
        if (entry->offset > resources->size || entry->size > resources->size - entry->offset) { return false; }
        if (entry->offset % PACK_ALIGNMENT != 0) { return false; }
    }
    return true;
}

esp_err_t sr_esp32_resources_open(const char* partition_label, sr_esp32_resources_t* resources)
{
    assert(partition_label != NULL);
    assert(resources != NULL);
    memset(resources, 0, sizeof(*resources));

    const esp_partition_t* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, partition_label);
    if (partition == NULL) { return ESP_ERR_NOT_FOUND; }

    pack_header_t header;
    esp_err_t error = esp_partition_read(partition, 0, &header, sizeof(header));
    if (error != ESP_OK) { return error; }
    if (memcmp(header.magic, "SRPK", sizeof(header.magic)) != 0) { return ESP_ERR_NOT_FOUND; }
    if (header.version != PACK_VERSION) { return ESP_ERR_INVALID_VERSION; }
    if (header.size < sizeof(header) || header.size > partition->size) { return ESP_ERR_INVALID_SIZE; }
    if (header.count > (header.size - sizeof(header)) / sizeof(pack_entry_t)) { return ESP_ERR_INVALID_SIZE; }

    // Only the pack's pages, not the partition's: the MMU's are few.
    const void* mapped = NULL;
    esp_partition_mmap_handle_t map = 0;
    error = esp_partition_mmap(partition, 0, header.size, ESP_PARTITION_MMAP_DATA, &mapped, &map);
    if (error != ESP_OK) { return error; }

    resources->pack = (const uint8_t*)mapped;
    resources->count = header.count;
    resources->size = header.size;
    resources->map = map;
    if (!pack_valid(resources))
    {
        sr_esp32_resources_close(resources);
        return ESP_ERR_INVALID_SIZE;
    }
    return ESP_OK;
}

const void* sr_esp32_resources_find(const sr_esp32_resources_t* resources, const char* name, uint32_t* size)
{
    assert(resources != NULL);
    assert(name != NULL);
    assert(size != NULL);
    *size = 0;
    if (resources->pack == NULL) { return NULL; }

    // The names are sorted by their bytes, as strcmp compares them.
    const pack_entry_t* entries = pack_entries(resources);
    uint32_t first = 0;
    uint32_t count = resources->count;
    while (count > 0)
    {
        const uint32_t half = count / 2;
        const pack_entry_t* entry = &entries[first + half];
        const int order = strcmp((const char*)resources->pack + entry->name, name);
        if (order == 0)
        {
            *size = entry->size;
            return resources->pack + entry->offset;
        }
        if (order < 0)
        {
            first += half + 1;
            count -= half + 1;
        }
        else
        {
            count = half;
        }
    }
    return NULL;
}

void sr_esp32_resources_close(sr_esp32_resources_t* resources)
{
    assert(resources != NULL);
    if (resources->pack != NULL) { esp_partition_munmap(resources->map); }
    memset(resources, 0, sizeof(*resources));
}

#endif
