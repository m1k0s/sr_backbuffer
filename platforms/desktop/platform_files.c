// platform_file_open, platform_file_close, platform_file_write and platform_filesystem on a
// desktop: see platform.h.
// A file of DESKTOP_FILE_MAP_MIN bytes or more is mapped, a smaller one (or one that won't map)
// read into a block. Each platform gives the folders (desktop_files_init) and its operating
// system the calls on them (platforms/posix, platform_windows.c). Separate from
// platform_desktop.c, so that the check driver can link it.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "platform.h"
#include "platform_desktop.h"

#define FILES_COUNT 3

static char files_folders[FILES_COUNT][DESKTOP_PATH_SIZE];

// The longest a folder can be: room for "/", a name and ".tmp" after it.
#define FILES_FOLDER_MAX (DESKTOP_PATH_SIZE / 2)

void desktop_files_init(const char* resources, const char* data, const char* cache)
{
    const char* folders[FILES_COUNT] = { resources, data, cache };
    for (uint32_t i = 0; i < FILES_COUNT; ++i)
    {
        files_folders[i][0] = '\0';
        const size_t length = folders[i] != NULL ? strlen(folders[i]) : 0;
        if (length < FILES_FOLDER_MAX)
        {
            memcpy(files_folders[i], folders[i] != NULL ? folders[i] : "", length + 1);
        }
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

// A file's path, with suffix after it, into path: false if its folder isn't set or it doesn't
// fit.
static bool files_path(platform_files_t where, const char* name, const char* suffix, char* path)
{
    assert((uint32_t)where < FILES_COUNT);
    assert(files_name_valid(name));
    const char* folder = files_folders[where];
    if (folder[0] == '\0')
    {
        return false;
    }
    const int length = snprintf(path, DESKTOP_PATH_SIZE, "%s/%s%s", folder, name, suffix);
    return length > 0 && length < DESKTOP_PATH_SIZE;
}

// How an open file's bytes were got: platform_file_t::kind.
#define FILES_KIND_EMPTY 0      // an empty file: files_empty, nothing to free
#define FILES_KIND_READ 1       // read into a block from file->allocator
#define FILES_KIND_MAPPED 2     // mapped (desktop_file_map)

// What an empty file's data points to.
static const uint8_t files_empty = 0;

bool platform_file_open(platform_files_t where, const char* name, sr_allocator_t allocator, platform_file_t* file)
{
    assert(file != NULL);
    file->data = NULL;
    file->size = 0;
    file->kind = FILES_KIND_EMPTY;
    file->allocator = allocator;
    char path[DESKTOP_PATH_SIZE];
    if (!files_path(where, name, "", path))
    {
        return false;
    }
    FILE* stream = desktop_file_open(path, "rb");
    if (stream == NULL)
    {
        return false;
    }
    // ftell's long is 32 bits on Windows, so a file of 2 GB or more fails there.
    long length = -1;
    if (fseek(stream, 0, SEEK_END) == 0)
    {
        length = ftell(stream);
    }
    if (length == 0)
    {
        file->data = &files_empty;
    }
    else if (length > 0 && (uint64_t)length <= UINT32_MAX)
    {
        const uint32_t size = (uint32_t)length;
        const void* mapped = size >= DESKTOP_FILE_MAP_MIN ? desktop_file_map(stream, size) : NULL;
        if (mapped != NULL)
        {
            file->data = mapped;
            file->kind = FILES_KIND_MAPPED;
        }
        else if (fseek(stream, 0, SEEK_SET) == 0)
        {
            void* block = allocator.allocate(allocator.data, size);
            if (block != NULL && fread(block, 1, size, stream) == size)
            {
                file->data = block;
                file->kind = FILES_KIND_READ;
            }
            else if (block != NULL)
            {
                allocator.free(allocator.data, block);
            }
        }
        file->size = file->data != NULL ? size : 0;
    }
    fclose(stream);
    return file->data != NULL;
}

void platform_file_close(platform_file_t* file)
{
    assert(file != NULL);
    if (file->data != NULL)
    {
        if (file->kind == FILES_KIND_MAPPED)
        {
            desktop_file_unmap(file->data, file->size);
        }
        else if (file->kind == FILES_KIND_READ)
        {
            file->allocator.free(file->allocator.data, (void*)file->data);
        }
    }
    file->data = NULL;
    file->size = 0;
    file->kind = FILES_KIND_EMPTY;
}

bool platform_file_write(platform_files_t where, const char* name, const void* data, uint32_t size)
{
    assert(data != NULL || size == 0);
    char path[DESKTOP_PATH_SIZE];
    char temporary[DESKTOP_PATH_SIZE];
    if (where == PLATFORM_FILES_RESOURCES || !files_path(where, name, "", path) || !files_path(where, name, ".tmp", temporary))
    {
        return false;
    }
    // Every folder on the way, from the root: those that exist (or can't be made, such as a
    // drive's "C:") fail harmlessly, and a folder that is missing shows when the file won't open.
    for (char* c = path + 1; *c != '\0'; ++c)
    {
        if (*c == '/' || *c == '\\')
        {
            const char separator = *c;
            *c = '\0';
            desktop_folder_make(path);
            *c = separator;
        }
    }
    // The bytes go to a file beside it, which replaces it once they are all on the disk. One
    // left by a failed write is overwritten by the next.
    FILE* file = desktop_file_open(temporary, "wb");
    if (file == NULL)
    {
        return false;
    }
    bool written = size == 0 || fwrite(data, 1, size, file) == size;
    written = fflush(file) == 0 && written;
    if (written)
    {
        desktop_file_sync(file);
    }
    written = fclose(file) == 0 && written;
    return written && desktop_file_replace(temporary, path);
}

bool platform_filesystem(platform_files_t where, platform_filesystem_t* filesystem)
{
    assert((uint32_t)where < FILES_COUNT);
    assert(filesystem != NULL);
    char path[DESKTOP_PATH_SIZE];
    memcpy(path, files_folders[where], sizeof(path));
    if (path[0] == '\0')
    {
        return false;
    }
    // The data and cache folders are made by the first write, so until then the file system is
    // that of the nearest folder above that exists. A root keeps its separator ("/", "C:\"), and
    // a relative path ends at the current folder.
    platform_filesystem_t found;
    while (!desktop_filesystem(path, &found))
    {
        char* separator = strrchr(path, '/');
        char* backslash = strrchr(path, '\\');
        separator = backslash > separator ? backslash : separator;
        if (separator == NULL)
        {
            if (strcmp(path, ".") == 0)
            {
                return false;
            }
            memcpy(path, ".", sizeof("."));
        }
        else if (separator[1] == '\0')
        {
            return false;
        }
        else
        {
            const bool root = separator == path || (separator == path + 2 && path[1] == ':');
            separator[root ? 1 : 0] = '\0';
        }
    }
    if (where == PLATFORM_FILES_RESOURCES)
    {
        found.available = 0;
    }
    *filesystem = found;
    return true;
}
