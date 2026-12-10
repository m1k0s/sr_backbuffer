// platform_file_open, platform_file_close, platform_file_write and platform_filesystem on a
// board: see platform.h. Two mechanisms, as a board can't map a file from a file system:
//
// - Resources are a pack (tools/pack_resources.py, which gives its layout) in the resources
//   partition (partitions_16MB.csv), written by every upload. files_setup maps it once, through
//   the MMU and the flash cache as code and PROGMEM data are read: a resource is read in place
//   and costs no RAM. Mapping per file would run out of the S3's MMU pages, which PSRAM shares.
// - Data and cache are folders in the files partition, LittleFS, each file read into a block
//   from the allocator. A board has no backup, so they differ only in name. A write goes to a
//   file beside it, then LittleFS's rename replaces it atomically.
//
// Writing or erasing flash turns the flash cache off, so a write stalls both cores, and any
// code or data read from flash (mapped resources too), for up to tens of milliseconds a 4 KB
// sector erased: write between frames.
#include <assert.h>
#include <esp_littlefs.h>
#include <esp_partition.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "platform.h"
#include "files_esp32.h"

// The pack's header and a file's entry, little-endian as the S3 is.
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
    uint32_t offset;            // its bytes' offset
    uint32_t size;              // how many bytes
    uint32_t reserved;          // 0
} pack_entry_t;

#define PACK_VERSION 1

// The resources partition's subtype and label, and the files partition's label.
#define RESOURCES_SUBTYPE 0x40
#define RESOURCES_LABEL "resources"
#define FILES_LABEL "files"

// Where LittleFS is mounted, and the folders in it.
#define FILES_ROOT "/files"
static const char* const files_folders[] = { NULL, FILES_ROOT "/data", FILES_ROOT "/cache" };
#define FILES_COUNT (sizeof(files_folders) / sizeof(files_folders[0]))

// The longest path a file can have, in bytes with its nul.
#define FILES_PATH_SIZE 256

// The mapped pack (NULL if there is none or it isn't valid), its entries, and the partition's
// size (0 if there is none).
static const uint8_t* pack = NULL;
static const pack_entry_t* pack_entries = NULL;
static uint32_t pack_count = 0;
static uint32_t pack_size = 0;
static uint32_t resources_size = 0;

// Whether LittleFS is mounted.
static bool files_mounted = false;

// How an open file's bytes were got: platform_file_t::kind.
#define FILES_KIND_EMPTY 0      // an empty file: files_empty, nothing to free
#define FILES_KIND_READ 1       // read into a block from file->allocator
#define FILES_KIND_MAPPED 2     // in the mapped pack

// What an empty file's data points to.
static const uint8_t files_empty = 0;

// Whether the mapped pack's entries and names lie in it, so that lookups needn't check.
static bool pack_valid(void)
{
    for (uint32_t i = 0; i < pack_count; ++i)
    {
        const pack_entry_t* entry = &pack_entries[i];
        if (entry->name >= pack_size || memchr(pack + entry->name, '\0', pack_size - entry->name) == NULL)
        {
            return false;
        }
        if (entry->offset > pack_size || entry->size > pack_size - entry->offset)
        {
            return false;
        }
    }
    return true;
}

void files_setup(void)
{
    const esp_partition_t* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)RESOURCES_SUBTYPE, RESOURCES_LABEL);
    if (partition == NULL)
    {
        platform_log("files: no resources partition\n");
    }
    else
    {
        resources_size = (uint32_t)partition->size;
        pack_header_t header;
        if (esp_partition_read(partition, 0, &header, sizeof(header)) != ESP_OK || memcmp(header.magic, "SRPK", 4) != 0 || header.version != PACK_VERSION || header.size > resources_size || header.count > (header.size - sizeof(header)) / sizeof(pack_entry_t))
        {
            platform_log("files: no resource pack, or one of another version\n");
        }
        else
        {
            // Only the pack's pages: the MMU's are few.
            const void* mapped = NULL;
            esp_partition_mmap_handle_t handle;
            if (esp_partition_mmap(partition, 0, header.size, ESP_PARTITION_MMAP_DATA, &mapped, &handle) != ESP_OK)
            {
                platform_log("files: couldn't map the resource pack\n");
            }
            else
            {
                pack = (const uint8_t*)mapped;
                pack_entries = (const pack_entry_t*)(pack + sizeof(pack_header_t));
                pack_count = header.count;
                pack_size = header.size;
                if (!pack_valid())
                {
                    platform_log("files: the resource pack is damaged\n");
                    esp_partition_munmap(handle);
                    pack = NULL;
                    pack_entries = NULL;
                    pack_count = 0;
                    pack_size = 0;
                }
            }
        }
    }
    // Formatted only if it won't mount: a new board, or another file system there before.
    esp_vfs_littlefs_conf_t config = {};
    config.base_path = FILES_ROOT;
    config.partition_label = FILES_LABEL;
    config.format_if_mount_failed = true;
    files_mounted = esp_vfs_littlefs_register(&config) == ESP_OK;
    if (!files_mounted)
    {
        platform_log("files: couldn't mount LittleFS\n");
    }
}

// Whether a name is as platform.h asks: not empty, relative, without \ or a .. folder.
static bool files_name_valid(const char* name)
{
    if (name == NULL || name[0] == '\0' || name[0] == '/')
    {
        return false;
    }
    const char* part = name;
    for (const char* c = name;; ++c)
    {
        if (*c == '\\')
        {
            return false;
        }
        if (*c == '/' || *c == '\0')
        {
            if (c - part == 2 && part[0] == '.' && part[1] == '.')
            {
                return false;
            }
            if (*c == '\0')
            {
                return true;
            }
            part = c + 1;
        }
    }
}

// A data or cache file's path, with suffix after it, into path: false if LittleFS isn't mounted
// or it doesn't fit.
static bool files_path(platform_files_t where, const char* name, const char* suffix, char* path)
{
    assert((uint32_t)where < FILES_COUNT && where != PLATFORM_FILES_RESOURCES);
    assert(files_name_valid(name));
    if (!files_mounted)
    {
        return false;
    }
    const int length = snprintf(path, FILES_PATH_SIZE, "%s/%s%s", files_folders[where], name, suffix);
    return length > 0 && length < FILES_PATH_SIZE;
}

// A resource's entry, by a binary search of the names, sorted by their bytes as strcmp compares
// them: NULL if there is none.
static const pack_entry_t* pack_find(const char* name)
{
    uint32_t first = 0;
    uint32_t last = pack_count;
    while (first < last)
    {
        const uint32_t middle = first + (last - first) / 2;
        const int order = strcmp((const char*)pack + pack_entries[middle].name, name);
        if (order == 0)
        {
            return &pack_entries[middle];
        }
        if (order < 0)
        {
            first = middle + 1;
        }
        else
        {
            last = middle;
        }
    }
    return NULL;
}

bool platform_file_open(platform_files_t where, const char* name, sr_allocator_t allocator, platform_file_t* file)
{
    assert(file != NULL);
    assert(files_name_valid(name));
    file->data = NULL;
    file->size = 0;
    file->kind = FILES_KIND_EMPTY;
    file->allocator = allocator;
    if (where == PLATFORM_FILES_RESOURCES)
    {
        const pack_entry_t* entry = pack != NULL ? pack_find(name) : NULL;
        if (entry == NULL)
        {
            return false;
        }
        file->data = pack + entry->offset;
        file->size = entry->size;
        file->kind = FILES_KIND_MAPPED;
        return true;
    }
    char path[FILES_PATH_SIZE];
    if (!files_path(where, name, "", path))
    {
        return false;
    }
    FILE* stream = fopen(path, "rb");
    if (stream == NULL)
    {
        return false;
    }
    long length = -1;
    if (fseek(stream, 0, SEEK_END) == 0)
    {
        length = ftell(stream);
    }
    if (length == 0)
    {
        file->data = &files_empty;
    }
    else if (length > 0 && fseek(stream, 0, SEEK_SET) == 0)
    {
        const uint32_t size = (uint32_t)length;
        void* block = allocator.allocate(allocator.data, size);
        if (block != NULL && fread(block, 1, size, stream) == size)
        {
            file->data = block;
            file->size = size;
            file->kind = FILES_KIND_READ;
        }
        else if (block != NULL)
        {
            allocator.free(allocator.data, block);
        }
    }
    fclose(stream);
    return file->data != NULL;
}

void platform_file_close(platform_file_t* file)
{
    assert(file != NULL);
    if (file->data != NULL && file->kind == FILES_KIND_READ)
    {
        file->allocator.free(file->allocator.data, (void*)file->data);
    }
    file->data = NULL;
    file->size = 0;
    file->kind = FILES_KIND_EMPTY;
}

bool platform_file_write(platform_files_t where, const char* name, const void* data, uint32_t size)
{
    assert(data != NULL || size == 0);
    char path[FILES_PATH_SIZE];
    char temporary[FILES_PATH_SIZE];
    if (where == PLATFORM_FILES_RESOURCES || !files_path(where, name, "", path) || !files_path(where, name, ".tmp", temporary))
    {
        return false;
    }
    // Every folder on the way, from the one in the mount point: those that exist fail
    // harmlessly, and a folder that is missing shows when the file won't open.
    for (char* c = path + sizeof(FILES_ROOT); *c != '\0'; ++c)
    {
        if (*c == '/')
        {
            *c = '\0';
            mkdir(path, 0777);
            *c = '/';
        }
    }
    // One left by a failed write is overwritten by the next.
    FILE* file = fopen(temporary, "wb");
    if (file == NULL)
    {
        return false;
    }
    bool written = size == 0 || fwrite(data, 1, size, file) == size;
    written = fflush(file) == 0 && written;
    written = fsync(fileno(file)) == 0 && written;
    written = fclose(file) == 0 && written;
    return written && rename(temporary, path) == 0;
}

bool platform_filesystem(platform_files_t where, platform_filesystem_t* filesystem)
{
    assert((uint32_t)where < FILES_COUNT);
    assert(filesystem != NULL);
    if (where == PLATFORM_FILES_RESOURCES)
    {
        if (resources_size == 0)
        {
            return false;
        }
        filesystem->total = resources_size;
        filesystem->free = resources_size - pack_size;
        filesystem->available = 0;
        return true;
    }
    if (!files_mounted)
    {
        return false;
    }
    size_t total = 0;
    size_t used = 0;
    if (esp_littlefs_info(FILES_LABEL, &total, &used) != ESP_OK)
    {
        return false;
    }
    filesystem->total = total;
    filesystem->free = total > used ? total - used : 0;
    filesystem->available = filesystem->free;
    return true;
}
