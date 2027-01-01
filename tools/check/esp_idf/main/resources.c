// Checks sr_esp32.h's resource packs, for tools/check/esp_idf.sh: the pack that it made (check.pack)
// is written to a partition and read, then written again with each kind of damage, which must be
// refused with the error that the header says.
#include <stdio.h>
#include <string.h>
#include <esp_partition.h>
#include "sr_esp32.h"

extern const uint8_t check_pack_start[] asm("_binary_check_pack_start");
extern const uint8_t check_pack_end[] asm("_binary_check_pack_end");

enum { PACK_MAX = 1024, SECTOR = 4096 };

// The offsets in the pack of its header's fields and of its first entry's.
enum { HEADER_MAGIC = 0, HEADER_VERSION = 4, HEADER_COUNT = 8, HEADER_SIZE = 12, ENTRY_NAME = 16, ENTRY_OFFSET = 20, ENTRY_SIZE = 24 };

static int failures;

static void expect(bool passed, const char* what)
{
    if (passed) { return; }
    printf("resources.c: %s\n", what);
    ++failures;
}

// Writes the pack to its partition with the 4 bytes at offset changed to value.
static void write_pack(uint32_t offset, uint32_t value)
{
    static uint8_t pack[PACK_MAX];
    const size_t size = (size_t)(check_pack_end - check_pack_start);
    const esp_partition_t* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "packs");
    if (partition == NULL || size > sizeof(pack))
    {
        expect(false, "no packs partition, or check.pack is over PACK_MAX");
        return;
    }
    memcpy(pack, check_pack_start, size);
    memcpy(pack + offset, &value, sizeof(value));
    expect(esp_partition_erase_range(partition, 0, SECTOR) == ESP_OK, "the partition wasn't erased");
    expect(esp_partition_write(partition, 0, pack, size) == ESP_OK, "the pack wasn't written");
}

static uint32_t pack_value(uint32_t offset)
{
    uint32_t value;
    memcpy(&value, check_pack_start + offset, sizeof(value));
    return value;
}

static void expect_file(const sr_esp32_resources_t* resources, const char* name, const char* content)
{
    uint32_t size = 1234;
    const void* data = sr_esp32_resources_find(resources, name, &size);
    expect(data != NULL && size == strlen(content) && memcmp(data, content, size) == 0, name);
    expect((uintptr_t)data % 16 == 0, "a file isn't aligned to 16 bytes");
}

static void expect_no_file(const sr_esp32_resources_t* resources, const char* name)
{
    uint32_t size = 1234;
    expect(sr_esp32_resources_find(resources, name, &size) == NULL && size == 0, "found a file that isn't there");
}

static void expect_refused(uint32_t offset, uint32_t value, esp_err_t error, const char* what)
{
    write_pack(offset, value);
    sr_esp32_resources_t resources;
    expect(sr_esp32_resources_open("packs", &resources) == error, what);
    expect_no_file(&resources, "digits.bin");
    sr_esp32_resources_close(&resources);
}

int resources_failures(void)
{
    sr_esp32_resources_t resources;
    expect(sr_esp32_resources_open("missing", &resources) == ESP_ERR_NOT_FOUND, "a missing partition");
    expect_no_file(&resources, "digits.bin");

    write_pack(HEADER_MAGIC, pack_value(HEADER_MAGIC));
    expect(sr_esp32_resources_open("packs", &resources) == ESP_OK, "the pack doesn't open");
    expect_file(&resources, "digits.bin", "0123456789abcdefXYZ");
    expect_file(&resources, "empty.txt", "");
    expect_file(&resources, "folder/hello.txt", "hello");
    expect_file(&resources, "manifest.txt", "digits.bin\nempty.txt\nfolder/hello.txt\n");
    expect_no_file(&resources, "");
    expect_no_file(&resources, "digits");
    expect_no_file(&resources, "folder");
    expect_no_file(&resources, "zebra");
    sr_esp32_resources_close(&resources);
    expect_no_file(&resources, "digits.bin");
    sr_esp32_resources_close(&resources);

    expect_refused(HEADER_MAGIC, UINT32_MAX, ESP_ERR_NOT_FOUND, "no pack");
    expect_refused(HEADER_VERSION, 2, ESP_ERR_INVALID_VERSION, "another version");
    expect_refused(HEADER_COUNT, UINT32_MAX, ESP_ERR_INVALID_SIZE, "too many files");
    expect_refused(HEADER_SIZE, 15, ESP_ERR_INVALID_SIZE, "a pack smaller than its header");
    expect_refused(HEADER_SIZE, 64 * 1024 + 16, ESP_ERR_INVALID_SIZE, "a pack larger than its partition");
    expect_refused(ENTRY_NAME, pack_value(HEADER_SIZE), ESP_ERR_INVALID_SIZE, "a name past the end");
    expect_refused(ENTRY_OFFSET, pack_value(HEADER_SIZE) + 16, ESP_ERR_INVALID_SIZE, "a file past the end");
    expect_refused(ENTRY_OFFSET, pack_value(ENTRY_OFFSET) + 4, ESP_ERR_INVALID_SIZE, "a file that isn't aligned");
    expect_refused(ENTRY_SIZE, UINT32_MAX, ESP_ERR_INVALID_SIZE, "a file longer than the pack");
    return failures;
}
