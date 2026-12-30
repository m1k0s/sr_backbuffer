// The desktops' build program: builds an app in apps/ with the platform's own compiler, a
// number of compiles at a time, then links and packages it.
//
//   tools/build/bin/build-<system>-<machine> macos|linux|windows [debug|release] [app] [-j N]
//                                            [--run] [--trace | --tracy DIR] [compiler flags...]
//
// (bin/build.exe on Windows; <system> and <machine> are uname's -s and -m, so a tree shared by
// a Mac and Linux keeps a program for each). The platform scripts (platforms/<name>/build.sh,
// build.bat on Windows) run it after tools/build/bootstrap.sh (.bat) has compiled it; it
// rebuilds itself when this file is newer than it. run.sh (run.bat) is build.sh --run, which starts the app once it is built.
// -h, --help or -? (/? on Windows) prints the usage. The configuration and the app come in
// either order, release and the test app (demo, whose executable is backbuffer) by default. An
// app builds from its folder's .c and .cpp files (and .m on the Mac), the files its sources.txt
// names and the platform's own; it takes the flags in platforms/desktop/build_flags.txt, then
// CFLAGS from the environment and the compiler flags given here, which may name a pixel format
// (SR_PIXEL_*) in place of SR_PIXEL_RGB565.
//
// Every build compiles every source and lets ccache skip the unchanged ones, where ccache is on
// PATH and SR_CCACHE isn't 0. Jobs: -j N, else SR_JOBS, else every core on a CI runner (CI
// set) and the cores less two elsewhere; on Apple silicon only the performance cores count. It
// prints each command on a CI runner, and otherwise only errors and its last line.
//
// --trace builds in the recorder of the app's probes (SR_PROBE_BEGIN), platforms/desktop's
// desktop_trace.c: the app then takes --trace FILE too. It builds in snapshots and scripts
// (REPORT_SNAPSHOT) as well, to trace a scripted run. Not with cl, nor with --tracy.
//
// --tracy DIR sends the app's probes (SR_PROBE_BEGIN) to Tracy, a profiler with a viewer of its
// own, live: DIR is a checkout of Tracy, whose client is compiled into the app without our
// warnings, and with the flags given that name a TRACY_ switch. Not with cl.
//
// The Mac: platforms/macos/build/<configuration>/<app>.app, signed with the hardened runtime
// and get-task-allow by SR_SIGN's identity ("Apple Development" by default, - for an ad hoc
// signature, none for none), and a .dSYM beside it in release. Needs only the Command Line
// Tools.
//
// Linux: platforms/linux/build/<configuration>/<app>, its resources/ copied beside it as
// <app>_resources, with a manifest.txt listing them (write_manifest), as on every desktop.
// Builds with CC and CXX (cc and c++ by default); clang takes the Mac's warnings, gcc -Wall
// -Wextra. Needs the X11 and MIT-SHM
// headers (libx11-dev, libxext-dev); with libxrender-dev the frame is scaled on the X server
// unless LINUX_XRENDER is 0, and with libxi-dev a trackpad's pinch is a zoom.
//
// Windows: platforms/windows/build/<configuration>/<app>.exe, or under BUILD_DIR if it is set,
// its resources/ copied beside it as <app>_resources. Builds with CC, clang-cl (the default) or
// cl, in the environment platforms/windows/compiler.bat sets up; clang-cl takes the Mac's
// warnings beside /W4. The icon goes in through rc.
//
// The check driver (tools/check: regression.sh, coverage.sh and regression.bat run it):
//
//   tools/build/bin/build-<system>-<machine> check [--sanitize|--coverage] [--root DIR]
//                                            [--out DIR] [-j N] [configuration ...] [examples]
//
// builds tools/check/check.c with the demo's scenes in each configuration named
// (tools/check/configurations.txt) into OUT/<configuration>/check, and with examples each
// example (examples.txt) with examples.c into OUT/examples/<example>/<example>, its resources
// and their manifest.txt beside it in resources/, and its script (tools/check/scripts), if it
// has one, as script.txt; all of them by default. Every compile of them all runs in one pool,
// then every link. Asserts stay on; the optimisation is -O2 without fused multiply-adds, so
// that every compiler draws the same pixels.
// --sanitize adds AddressSanitizer and UndefinedBehaviorSanitizer, --coverage builds with
// clang's source-based coverage (macOS and Linux). --root takes lib/ and apps/ from another
// tree, a revision's that regression.sh --compare draws. OUT is tools/check/build/regression,
// sanitize or coverage; on Windows %BUILD_DIR%/check, or tools/check/build/regression-windows.
// Builds with CC: cc (the Mac's real clang, as for the apps) or clang for --coverage; clang-cl
// or cl on Windows.
//
// Objects for a tool to link with a file of its own (tools/assets/make_pack.py):
//
//   tools/build/bin/build-<system>-<machine> objects --out DIR [-j N] [compiler flags...] SOURCE...
//
// compiles each SOURCE, a path in the checkout, into DIR as the check driver's sources compile.
//
// One file of several, for a build that takes a source file and no folders to find headers in
// (unity_exporter/native/build.sh):
//
//   tools/build/bin/build-<system>-<machine> join --out FILE [-I<folder>...] SOURCE
//
// writes SOURCE, a path in the checkout, to FILE with each file that it includes in its #include's
// place, and each that those do. They are found as objects finds them, <name> too where a folder
// has one, and each goes in once, as if all had guards; the system's headers stay #includes.
//
// It depends on nothing in the repository but the lists it reads, so that a change to the code
// it builds can't break it.
#if defined(_WIN32)
#define _CRT_SECURE_NO_WARNINGS
#define _CRT_NONSTDC_NO_DEPRECATE
#define WIN32_LEAN_AND_MEAN
#elif defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _XOPEN_SOURCE 700
#endif

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <direct.h>
#include <process.h>
#include <windows.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif

#if defined(_WIN32)
// How the program compiles itself; tools/build/bootstrap.bat holds the same flags.
#define SELF_COMPILER "cl"
#define SELF_FLAGS "/nologo", "/std:c11", "/O2", "/W4", "/WX"
#define PATH_MAX 4096
typedef HANDLE process_t;
#else
// How the program compiles itself; tools/build/bootstrap.sh holds the same flags.
#define SELF_COMPILER "cc"
#define SELF_FLAGS "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror"
typedef pid_t process_t;
extern char **environ;
#endif

// At most this many compiles at once: Windows waits on at most 64 processes.
#define MAX_JOBS 64

// The oldest macOS the apps run on.
#define MACOS_MINIMUM "14.4"

// A growing list of strings, each owned by the list.
typedef struct
{
    char **items;
    int32_t count;
    int32_t capacity;
} list_t;

// A command, the file its output goes to (NULL: the program's own output) and a line of that
// output not worth showing if the command succeeds (NULL: none): cl prints its source's name.
typedef struct
{
    list_t args;
    char *log;
    const char *echo;
} command_t;

static bool on_ci;

static void fail(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    fputs("build: ", stderr);
    vfprintf(stderr, format, arguments);
    fputc('\n', stderr);
    va_end(arguments);
    exit(1);
}

static void *allocate(size_t size)
{
    void *memory = malloc(size);
    if (memory == NULL)
    {
        fail("out of memory");
    }
    return memory;
}

// A new string, formatted as by printf.
static char *format(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    int length = vsnprintf(NULL, 0, format, arguments);
    va_end(arguments);
    char *text = allocate((size_t)length + 1);
    va_start(arguments, format);
    vsnprintf(text, (size_t)length + 1, format, arguments);
    va_end(arguments);
    return text;
}

static void list_add(list_t *list, const char *item)
{
    if (list->count + 1 >= list->capacity)
    {
        int32_t capacity = list->capacity ? list->capacity * 2 : 16;
        char **items = realloc(list->items, (size_t)capacity * sizeof(char *));
        if (items == NULL)
        {
            fail("out of memory");
        }
        list->items = items;
        list->capacity = capacity;
    }
    list->items[list->count++] = format("%s", item);
    list->items[list->count] = NULL;
}

static void list_add_all(list_t *list, const list_t *items)
{
    for (int32_t i = 0; i < items->count; i++)
    {
        list_add(list, items->items[i]);
    }
}

static void list_add_many(list_t *list, const char *const *items)
{
    for (; *items != NULL; items++)
    {
        list_add(list, *items);
    }
}

static bool ends_with(const char *text, const char *end)
{
    size_t text_length = strlen(text);
    size_t end_length = strlen(end);
    return text_length >= end_length && strcmp(text + text_length - end_length, end) == 0;
}

#if defined(_WIN32)
static bool is_directory(const char *path)
{
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static bool is_file(const char *path)
{
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

// When the file last changed, in nanoseconds since 1601, or -1 if it doesn't exist.
static int64_t modified(const char *path)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data))
    {
        return -1;
    }
    uint64_t ticks = (uint64_t)data.ftLastWriteTime.dwHighDateTime << 32 |
                     data.ftLastWriteTime.dwLowDateTime;
    return (int64_t)ticks * 100;
}

static bool is_separator(char c)
{
    return c == '/' || c == '\\';
}
#else
static bool is_directory(const char *path)
{
    struct stat status;
    return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

static bool is_file(const char *path)
{
    struct stat status;
    return stat(path, &status) == 0 && S_ISREG(status.st_mode);
}

// When the file last changed, in nanoseconds, or -1 if it doesn't exist.
static int64_t modified(const char *path)
{
    struct stat status;
    if (stat(path, &status) != 0)
    {
        return -1;
    }
#if defined(__APPLE__)
    return (int64_t)status.st_mtimespec.tv_sec * 1000000000 + status.st_mtimespec.tv_nsec;
#else
    return (int64_t)status.st_mtim.tv_sec * 1000000000 + status.st_mtim.tv_nsec;
#endif
}

static bool is_separator(char c)
{
    return c == '/';
}
#endif

// The path's folder, as a new string.
static char *folder_of(const char *path)
{
    const char *slash = NULL;
    for (const char *c = path; *c != '\0'; c++)
    {
        slash = is_separator(*c) ? c : slash;
    }
    if (slash == NULL)
    {
        return format(".");
    }
    return format("%.*s", (int)(slash - path), path);
}

static void make_folders(const char *path)
{
    char *partial = format("%s", path);
    for (char *c = partial + 1;; c++)
    {
        if (is_separator(*c) || *c == '\0')
        {
            char end = *c;
            *c = '\0';
            // A drive (C:) exists but can't be made, hence the second test.
#if defined(_WIN32)
            int result = _mkdir(partial);
#else
            int result = mkdir(partial, 0755);
#endif
            if (result != 0 && errno != EEXIST && !is_directory(partial))
            {
                fail("can't make %s: %s", partial, strerror(errno));
            }
            *c = end;
            if (end == '\0')
            {
                break;
            }
        }
    }
    free(partial);
}

#if !defined(_WIN32)
static void write_file(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL || fputs(text, file) < 0 || fclose(file) != 0)
    {
        fail("can't write %s: %s", path, strerror(errno));
    }
}
#endif

// Adds the file's lines to the list but blank lines and those starting with #, each with what
// prefix puts before it. False if there is no such file.
static bool read_lines(const char *path, const char *prefix, list_t *lines)
{
    FILE *file = fopen(path, "r");
    if (file == NULL)
    {
        return false;
    }
    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL)
    {
        size_t length = strlen(line);
        while (length > 0 && strchr(" \t\r\n", line[length - 1]) != NULL)
        {
            line[--length] = '\0';
        }
        if (length > 0 && line[0] != '#')
        {
            char *item = format("%s%s", prefix, line);
            list_add(lines, item);
            free(item);
        }
    }
    fclose(file);
    return true;
}

static int compare_strings(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

// Adds the names in the folder, but those starting with a dot, to the list. False if there is
// no such folder.
static bool list_folder(const char *folder, list_t *names)
{
#if defined(_WIN32)
    char *pattern = format("%s/*", folder);
    WIN32_FIND_DATAA entry;
    HANDLE search = FindFirstFileA(pattern, &entry);
    free(pattern);
    if (search == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    do
    {
        if (entry.cFileName[0] != '.')
        {
            list_add(names, entry.cFileName);
        }
    } while (FindNextFileA(search, &entry));
    FindClose(search);
#else
    DIR *directory = opendir(folder);
    if (directory == NULL)
    {
        return false;
    }
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL)
    {
        if (entry->d_name[0] != '.')
        {
            list_add(names, entry->d_name);
        }
    }
    closedir(directory);
#endif
    return true;
}

// Adds the folder's files whose names end in the extension, in name order, as folder/name.
static void add_files(const char *folder, const char *extension, list_t *files)
{
    list_t names = {0};
    list_t found = {0};
    list_folder(folder, &names);
    for (int32_t i = 0; i < names.count; i++)
    {
        char *path = format("%s/%s", folder, names.items[i]);
        if (ends_with(names.items[i], extension) && is_file(path))
        {
            list_add(&found, path);
        }
        free(path);
    }
    if (found.count > 0)
    {
        qsort(found.items, (size_t)found.count, sizeof(char *), compare_strings);
    }
    list_add_all(files, &found);
}

// Adds the paths of the files under folder, but hidden ones, to the list, each from the top folder
// with / between folders: prefix is the path so far, "" at the top.
static void add_resource_paths(const char *folder, const char *prefix, list_t *paths)
{
    list_t names = {0};
    list_folder(folder, &names);
    for (int32_t i = 0; i < names.count; i++)
    {
        char *path = format("%s/%s", folder, names.items[i]);
        char *relative = format("%s%s", prefix, names.items[i]);
        if (is_directory(path))
        {
            char *deeper = format("%s/", relative);
            add_resource_paths(path, deeper, paths);
            free(deeper);
        }
        else
        {
            list_add(paths, relative);
        }
        free(path);
    }
}

// Writes manifest.txt in a copy of an app's resources: every file's path in it, one a line, in
// byte order, as tools/pack_resources.py lists a board's. An app can't list a folder
// (platform.h), so this is how it finds what it ships.
static void write_manifest(const char *resources)
{
    list_t paths = {0};
    add_resource_paths(resources, "", &paths);
    if (paths.count > 0)
    {
        qsort(paths.items, (size_t)paths.count, sizeof(char *), compare_strings);
    }
    char *manifest = format("%s/manifest.txt", resources);
    FILE *file = fopen(manifest, "wb");
    bool written = file != NULL;
    for (int32_t i = 0; i < paths.count && written; i++)
    {
        if (strcmp(paths.items[i], "manifest.txt") == 0)
        {
            fail("%s is the build's: an app's resources can't have one", manifest);
        }
        written = fprintf(file, "%s\n", paths.items[i]) >= 0;
    }
    if (file == NULL || fclose(file) != 0 || !written)
    {
        fail("can't write %s: %s", manifest, strerror(errno));
    }
    free(manifest);
}

// The program's full path on PATH, as a new string, or NULL.
static char *find_on_path(const char *name)
{
#if defined(_WIN32)
    const char separator = ';';
    const char *suffix = ".exe";
#else
    const char separator = ':';
    const char *suffix = "";
#endif
    const char *path = getenv("PATH");
    while (path != NULL && *path != '\0')
    {
        const char *end = strchr(path, separator);
        size_t length = end ? (size_t)(end - path) : strlen(path);
        char *candidate = format("%.*s/%s%s", (int)length, length ? path : ".", name, suffix);
#if defined(_WIN32)
        bool found = is_file(candidate);
#else
        bool found = access(candidate, X_OK) == 0 && is_file(candidate);
#endif
        if (found)
        {
            return candidate;
        }
        free(candidate);
        path = end ? end + 1 : NULL;
    }
    return NULL;
}

#if !defined(_WIN32)
// The first line a shell command prints, as a new string, or NULL if it fails.
static char *first_line_of(const char *command)
{
    FILE *pipe = popen(command, "r");
    if (pipe == NULL)
    {
        return NULL;
    }
    char line[PATH_MAX];
    bool read = fgets(line, sizeof(line), pipe) != NULL;
    if (pclose(pipe) != 0 || !read)
    {
        return NULL;
    }
    line[strcspn(line, "\r\n")] = '\0';
    return format("%s", line);
}
#endif

#if defined(_WIN32)
// The command line CreateProcess takes for the arguments, as a new string, quoted as the C
// runtime splits it back into them.
static char *command_line(const list_t *args)
{
    size_t size = 1;
    for (int32_t i = 0; i < args->count; i++)
    {
        size += 2 * strlen(args->items[i]) + 3;
    }
    char *line = allocate(size);
    char *out = line;
    for (int32_t i = 0; i < args->count; i++)
    {
        const char *arg = args->items[i];
        if (i > 0)
        {
            *out++ = ' ';
        }
        if (*arg != '\0' && strpbrk(arg, " \t\"") == NULL)
        {
            strcpy(out, arg);
            out += strlen(arg);
            continue;
        }
        // Backslashes are literal but before a quote, where each pair is one backslash.
        *out++ = '"';
        for (const char *c = arg;; c++)
        {
            size_t backslashes = 0;
            while (*c == '\\')
            {
                backslashes++;
                c++;
            }
            size_t copies = *c == '\0' ? 2 * backslashes : *c == '"' ? 2 * backslashes + 1 : backslashes;
            memset(out, '\\', copies);
            out += copies;
            if (*c == '\0')
            {
                break;
            }
            *out++ = *c;
        }
        *out++ = '"';
    }
    *out = '\0';
    return line;
}

// Prints a command as CreateProcess takes it, after "+ ".
static void print_command(const list_t *args)
{
    char *line = command_line(args);
    printf("+ %s\n", line);
    fflush(stdout);
    free(line);
}
#else
// Prints a command as a shell would take it, after "+ ", as set -x does.
static void print_command(const list_t *args)
{
    fputs("+", stdout);
    for (int32_t i = 0; i < args->count; i++)
    {
        const char *arg = args->items[i];
        const char *safe = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                           "0123456789-_=+./,:@%";
        bool plain = *arg != '\0' && strspn(arg, safe) == strlen(arg);
        if (plain)
        {
            printf(" %s", arg);
        }
        else
        {
            fputs(" '", stdout);
            for (const char *c = arg; *c != '\0'; c++)
            {
                fputs(*c == '\'' ? "'\\''" : (char[]){*c, '\0'}, stdout);
            }
            fputs("'", stdout);
        }
    }
    fputs("\n", stdout);
    fflush(stdout);
}
#endif

// A finished command's output, which it deletes (NULL: none), and in *message the part after
// the echo line, if the output starts with it.
static char *read_log(const command_t *command, const char **message)
{
    FILE *file = fopen(command->log, "rb");
    if (file == NULL)
    {
        return NULL;
    }
    char *text = NULL;
    size_t text_length = 0;
    char buffer[4096];
    size_t length;
    while ((length = fread(buffer, 1, sizeof(buffer), file)) > 0)
    {
        char *grown = realloc(text, text_length + length + 1);
        if (grown == NULL)
        {
            fail("out of memory");
        }
        text = grown;
        memcpy(text + text_length, buffer, length);
        text_length += length;
        text[text_length] = '\0';
    }
    fclose(file);
    remove(command->log);
    *message = text;
    if (text != NULL && command->echo != NULL)
    {
        size_t echo_length = strlen(command->echo);
        if (strncmp(text, command->echo, echo_length) == 0)
        {
            *message = text + echo_length + strspn(text + echo_length, "\r\n");
        }
    }
    return text;
}

#if defined(_WIN32)
// Starts the command; false if it can't.
static bool start(const command_t *command, process_t *process)
{
    if (on_ci)
    {
        print_command(&command->args);
    }
    STARTUPINFOA startup = {0};
    startup.cb = sizeof(startup);
    HANDLE log = INVALID_HANDLE_VALUE;
    if (command->log != NULL)
    {
        // Inheritable: the program is single threaded, so no other child takes it.
        SECURITY_ATTRIBUTES security = {sizeof(security), NULL, TRUE};
        log = CreateFileA(command->log, GENERIC_WRITE, FILE_SHARE_READ, &security,
                          CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (log == INVALID_HANDLE_VALUE)
        {
            fprintf(stderr, "build: can't write %s\n", command->log);
            return false;
        }
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.hStdOutput = log;
        startup.hStdError = log;
    }
    char *line = command_line(&command->args);
    PROCESS_INFORMATION information;
    bool started = CreateProcessA(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &startup,
                                  &information);
    free(line);
    if (log != INVALID_HANDLE_VALUE)
    {
        CloseHandle(log);
    }
    if (!started)
    {
        fprintf(stderr, "build: can't run %s: error %lu\n", command->args.items[0],
                GetLastError());
        return false;
    }
    CloseHandle(information.hThread);
    *process = information.hProcess;
    return true;
}

// Waits for one of the processes to end and returns its index, with whether it succeeded.
static int32_t wait_any(const process_t *running, int32_t count, bool *succeeded)
{
    DWORD result = WaitForMultipleObjects((DWORD)count, running, FALSE, INFINITE);
    if (result >= WAIT_OBJECT_0 + (DWORD)count)
    {
        fail("waiting for a command: error %lu", GetLastError());
    }
    int32_t index = (int32_t)(result - WAIT_OBJECT_0);
    DWORD code = 1;
    GetExitCodeProcess(running[index], &code);
    CloseHandle(running[index]);
    *succeeded = code == 0;
    return index;
}
#else
// Starts the command; false if it can't.
static bool start(const command_t *command, process_t *process)
{
    if (on_ci)
    {
        print_command(&command->args);
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (command->log != NULL)
    {
        int mode = O_WRONLY | O_CREAT | O_TRUNC;
        posix_spawn_file_actions_addopen(&actions, 1, command->log, mode, 0644);
        posix_spawn_file_actions_adddup2(&actions, 1, 2);
    }
    char **args = command->args.items;
    int error = posix_spawnp(process, args[0], &actions, NULL, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    if (error != 0)
    {
        fprintf(stderr, "build: can't run %s: %s\n", command->args.items[0], strerror(error));
        return false;
    }
    return true;
}

// Waits for one of the processes to end and returns its index, with whether it succeeded.
static int32_t wait_any(const process_t *running, int32_t count, bool *succeeded)
{
    for (;;)
    {
        int status;
        pid_t child = waitpid(-1, &status, 0);
        if (child < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            fail("waiting for a command: %s", strerror(errno));
        }
        for (int32_t i = 0; i < count; i++)
        {
            if (running[i] == child)
            {
                *succeeded = WIFEXITED(status) && WEXITSTATUS(status) == 0;
                return i;
            }
        }
    }
}
#endif

// Runs the commands, at most jobs at a time, in the order given. After one fails it starts no
// more, and returns false once those running have finished. Their output is printed as each
// ends, but for output that is only the echo line from one that succeeded, and that of a
// failure that says what the first did (a bad flag fails every compile alike), which is
// counted.
static bool run_all(const command_t *commands, int32_t count, int32_t jobs)
{
    process_t running[MAX_JOBS];
    int32_t running_index[MAX_JOBS];
    int32_t running_count = 0;
    int32_t next = 0;
    bool failed = false;
    char *first_failure = NULL;
    int32_t repeated = 0;
    while (running_count > 0 || (next < count && !failed))
    {
        while (running_count < jobs && next < count && !failed)
        {
            if (!start(&commands[next], &running[running_count]))
            {
                failed = true;
                break;
            }
            running_index[running_count] = next;
            running_count++;
            next++;
        }
        if (running_count == 0)
        {
            break;
        }
        bool succeeded;
        int32_t i = wait_any(running, running_count, &succeeded);
        const command_t *command = &commands[running_index[i]];
        const char *message = NULL;
        char *text = command->log != NULL ? read_log(command, &message) : NULL;
        bool repeats = !succeeded && failed && first_failure != NULL && message != NULL &&
                       strcmp(message, first_failure) == 0;
        if (repeats)
        {
            repeated++;
        }
        else if (text != NULL && (!succeeded || *message != '\0'))
        {
            fputs(text, stderr);
        }
        if (!succeeded)
        {
            if (!failed)
            {
                first_failure = message != NULL ? format("%s", message) : NULL;
                if (!on_ci)
                {
                    // Locally the failed command isn't printed before it runs: name it.
                    fputs("build: failed: ", stderr);
                    fflush(stderr);
                    print_command(&command->args);
                }
            }
            failed = true;
        }
        free(text);
        running_count--;
        running[i] = running[running_count];
        running_index[i] = running_index[running_count];
    }
    if (repeated > 0)
    {
        fprintf(stderr, "build: %d more failed the same way\n", (int)repeated);
    }
    free(first_failure);
    return !failed;
}

// Runs one command, its output the program's own; exits if it fails.
static void run(const list_t *args)
{
    command_t command = {*args, NULL, NULL};
    if (!run_all(&command, 1, 1))
    {
        exit(1);
    }
}

#if defined(_WIN32)
// The folder and everything in it deleted, if it exists.
static void remove_folder(const char *folder)
{
    list_t names = {0};
    if (!list_folder(folder, &names))
    {
        return;
    }
    for (int32_t i = 0; i < names.count; i++)
    {
        char *path = format("%s/%s", folder, names.items[i]);
        if (is_directory(path))
        {
            remove_folder(path);
        }
        else if (!DeleteFileA(path))
        {
            fail("can't delete %s: error %lu", path, GetLastError());
        }
        free(path);
    }
    if (!RemoveDirectoryA(folder))
    {
        fail("can't delete %s: error %lu", folder, GetLastError());
    }
}

// The folder's files and folders, but those whose names start with a dot, copied into another.
static void copy_folder(const char *from, const char *to)
{
    make_folders(to);
    list_t names = {0};
    list_folder(from, &names);
    for (int32_t i = 0; i < names.count; i++)
    {
        char *source = format("%s/%s", from, names.items[i]);
        char *target = format("%s/%s", to, names.items[i]);
        if (is_directory(source))
        {
            copy_folder(source, target);
        }
        else if (!CopyFileA(source, target, FALSE))
        {
            fail("can't copy %s: error %lu", source, GetLastError());
        }
        free(source);
        free(target);
    }
}
#endif

// An app's resources (PLATFORM_FILES_RESOURCES) copied afresh to resources, with the manifest
// that lists them (write_manifest), or none if the app has no resources/.
static void copy_resources(const char *app_folder, const char *resources)
{
    char *app_resources = format("%s/resources", app_folder);
#if defined(_WIN32)
    remove_folder(resources);
#else
    list_t args = {0};
    const char *const remove[] = {"rm", "-rf", resources, NULL};
    list_add_many(&args, remove);
    run(&args);
#endif
    if (is_directory(app_resources))
    {
#if defined(_WIN32)
        copy_folder(app_resources, resources);
#else
        const char *const copy[] = {"cp", "-R", app_resources, resources, NULL};
        args.count = 0;
        list_add_many(&args, copy);
        run(&args);
#endif
        write_manifest(resources);
    }
#if !defined(_WIN32)
    free(args.items);
#endif
    free(app_resources);
}

// A file copied over another, or the other deleted if there is no such file.
static void copy_or_remove(const char *from, const char *to)
{
    remove(to);
    if (!is_file(from))
    {
        return;
    }
    FILE *in = fopen(from, "rb");
    FILE *out = fopen(to, "wb");
    bool copied = in != NULL && out != NULL;
    char bytes[4096];
    size_t count;
    while (copied && (count = fread(bytes, 1, sizeof(bytes), in)) > 0)
    {
        copied = fwrite(bytes, 1, count, out) == count;
    }
    copied = copied && ferror(in) == 0;
    if (in != NULL)
    {
        fclose(in);
    }
    if (out != NULL && fclose(out) != 0)
    {
        copied = false;
    }
    if (!copied)
    {
        fail("can't copy %s to %s", from, to);
    }
}

// The number of compiles to run at once: -j N, SR_JOBS, then the cores.
static int32_t job_count(const char *argument)
{
    const char *text = argument ? argument : getenv("SR_JOBS");
    if (text != NULL && *text != '\0')
    {
        char *end;
        long jobs = strtol(text, &end, 10);
        if (*end != '\0' || jobs < 1)
        {
            fail("not a number of jobs: %s", text);
        }
        return jobs > MAX_JOBS ? MAX_JOBS : (int32_t)jobs;
    }
    int32_t cores = 0;
#if defined(__APPLE__)
    // The performance cores: a compile on an efficiency core finishes last and holds up the link.
    int value = 0;
    size_t size = sizeof(value);
    if (sysctlbyname("hw.perflevel0.logicalcpu", &value, &size, NULL, 0) == 0)
    {
        cores = value;
    }
#endif
    if (cores <= 0)
    {
#if defined(_WIN32)
        cores = (int32_t)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
#else
        cores = (int32_t)sysconf(_SC_NPROCESSORS_ONLN);
#endif
    }
    int32_t jobs = on_ci ? cores : cores - 2;
    return jobs < 1 ? 1 : jobs > MAX_JOBS ? MAX_JOBS : jobs;
}

#if defined(_WIN32)
// Rebuilds the program from build.c when that is newer than it, then runs the new one with the
// same arguments and exits with its status. Windows renames a running program but doesn't
// overwrite it: the old one goes aside, as build.exe.<pid>.old, and a later run deletes it. If
// a build started at the same time put its own new one in place first, this one runs that.
static void rebuild_self(const char *self, const char *repo, char **argv)
{
    char *folder = folder_of(self);
    list_t names = {0};
    list_folder(folder, &names);
    for (int32_t i = 0; i < names.count; i++)
    {
        if (ends_with(names.items[i], ".old"))
        {
            // Fails while that program still runs: a later run deletes it.
            char *old = format("%s/%s", folder, names.items[i]);
            DeleteFileA(old);
            free(old);
        }
    }
    char *source = format("%s/tools/build/build.c", repo);
    if (modified(source) <= modified(self) || getenv("SR_BUILD_REBUILT") != NULL)
    {
        free(source);
        return;
    }
    int pid = _getpid();
    char *fresh = format("%s.%d.exe", self, pid);
    char *object = format("%s.%d.obj", self, pid);
    char *object_flag = format("/Fo%s", object);
    char *output_flag = format("/Fe%s", fresh);
    const char *compile[] = {SELF_COMPILER, SELF_FLAGS, object_flag, output_flag, source, NULL};
    list_t args = {0};
    list_add_many(&args, compile);
    printf("build: %s changed, rebuilding\n", source);
    fflush(stdout);
    char *log = format("%s.%d.log", self, pid);
    command_t command = {args, log, "build.c"};
    bool built = run_all(&command, 1, 1);
    remove(object);
    if (!built)
    {
        remove(fresh);
        exit(1);
    }
    char *aside = format("%s.%d.old", self, pid);
    MoveFileA(self, aside);
    if (!MoveFileExA(fresh, self, MOVEFILE_REPLACE_EXISTING))
    {
        remove(fresh);
        if (!is_file(self))
        {
            fail("can't replace %s: error %lu", self, GetLastError());
        }
    }
    _putenv_s("SR_BUILD_REBUILT", "1");
    args.count = 0;
    list_add(&args, self);
    for (int32_t i = 1; argv[i] != NULL; i++)
    {
        list_add(&args, argv[i]);
    }
    process_t process;
    command_t again = {args, NULL, NULL};
    if (!start(&again, &process))
    {
        exit(1);
    }
    WaitForSingleObject(process, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process, &code);
    exit((int)code);
}
#else
// Rebuilds the program from build.c when that is newer than it, then runs the new one with the
// same arguments. The new copy is made beside the old and renamed over it, so a build running
// at the same time keeps its own.
static void rebuild_self(const char *self, const char *repo, char **argv)
{
    char *source = format("%s/tools/build/build.c", repo);
    if (modified(source) <= modified(self) || getenv("SR_BUILD_REBUILT") != NULL)
    {
        free(source);
        return;
    }
    char *fresh = format("%s.%d", self, (int)getpid());
    const char *compile[] = {SELF_COMPILER, SELF_FLAGS, "-o", fresh, source, NULL};
    list_t args = {0};
    list_add_many(&args, compile);
    printf("build: %s changed, rebuilding\n", source);
    fflush(stdout);
    command_t command = {args, NULL, NULL};
    if (!run_all(&command, 1, 1))
    {
        remove(fresh);
        exit(1);
    }
    if (rename(fresh, self) != 0)
    {
        fail("can't replace %s: %s", self, strerror(errno));
    }
    setenv("SR_BUILD_REBUILT", "1", 1);
    argv[0] = (char *)self;
    execv(self, argv);
    fail("can't run %s: %s", self, strerror(errno));
}
#endif

// The compile flags every clang build takes: Xcode's warning settings as flags, beside -Wall
// and -Wextra. ObjC's apply to .m files alone; clang takes them for C as well.
static const char *const clang_warnings[] = {
    "-Wall", "-Wextra", "-Werror",
    "-Werror=return-type", "-Wdocumentation", "-Wunreachable-code", "-Wparentheses", "-Wswitch",
    "-Wunused-variable", "-Wunused-value", "-Wempty-body", "-Wuninitialized",
    "-Wconditional-uninitialized", "-Wconstant-conversion", "-Wint-conversion",
    "-Wbool-conversion", "-Wenum-conversion", "-Wnon-literal-null-conversion",
    "-Wshorten-64-to-32", "-Wpointer-sign", "-Winfinite-recursion", "-Wcomma",
    "-Wstrict-prototypes", "-Wshadow", "-Wunguarded-availability", "-Wdeprecated-declarations",
    "-Wno-missing-braces", "-Wno-trigraphs", "-Wno-unknown-pragmas", "-Wno-four-char-constants",
    "-Wno-newline-eof",
    // A const without an initialiser, which cl rejects (C4132). Clang has it from version 21: an
    // older one is told to pass over what it doesn't know.
    "-Wdefault-const-init-var", "-Wno-unknown-warning-option",
    // Objective-C
    "-Werror=deprecated-objc-isa-usage", "-Werror=objc-root-class", "-Wimplicit-retain-self",
    "-Wduplicate-method-match", "-Wobjc-literal-conversion", "-Wundeclared-selector",
    "-Wdeprecated-implementations", "-Wprotocol", "-Wblock-capture-autoreleasing",
    "-Wno-arc-repeated-use-of-weak", "-Wno-objc-interface-ivars", "-Wno-implicit-atomic-properties",
    NULL,
};

#if !defined(_WIN32)
// The macOS app's Info.plist, as Xcode generated it but for its build machine's keys.
static const char *info_plist =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n"
    "<dict>\n"
    "\t<key>CFBundleDevelopmentRegion</key>\n\t<string>en</string>\n"
    "\t<key>CFBundleExecutable</key>\n\t<string>%s</string>\n"
    "\t<key>CFBundleIconFile</key>\n\t<string>AppIcon</string>\n"
    "\t<key>CFBundleIconName</key>\n\t<string>AppIcon</string>\n"
    "\t<key>CFBundleIdentifier</key>\n\t<string>%s</string>\n"
    "\t<key>CFBundleInfoDictionaryVersion</key>\n\t<string>6.0</string>\n"
    "\t<key>CFBundleName</key>\n\t<string>%s</string>\n"
    "\t<key>CFBundlePackageType</key>\n\t<string>APPL</string>\n"
    "\t<key>CFBundleSupportedPlatforms</key>\n\t<array>\n\t\t<string>MacOSX</string>\n\t</array>\n"
    "\t<key>LSMinimumSystemVersion</key>\n\t<string>" MACOS_MINIMUM "</string>\n"
    "\t<key>NSPrincipalClass</key>\n\t<string>NSApplication</string>\n"
    "</dict>\n"
    "</plist>\n";

// What a development signature holds, so that a debugger can attach.
static const char *entitlements_plist =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n"
    "<dict>\n"
    "\t<key>com.apple.security.get-task-allow</key>\n\t<true/>\n"
    "</dict>\n"
    "</plist>\n";
#endif

typedef struct
{
    bool debug;
    const char *configuration;
    const char *app;
    const char *jobs;
    bool run;
    bool trace;             // with desktop_trace.c's recorder
    const char *tracy;      // Tracy's checkout, or NULL to build without it
    list_t flags;
} options_t;

// How an app's sources compile: the command that starts each kind's (the compiler and its own
// flags), the flags every source takes, where the objects go, and whether the compiler takes
// cl's options (clang-cl and cl: /c, /Fo, .obj) rather than cc's.
typedef struct compile_t
{
    list_t c;
    list_t cpp;
    list_t objc;
    list_t common;
    const char *objects_folder;
    bool msvc;
    const struct compile_t *tracy;  // how Tracy's client compiles, or NULL to leave it out
    const char *tracy_client;       // its source
} compile_t;

// The sources every app on the platform builds from: the platform's, given, then the app's
// folder (its .m files where objc is set), then its sources.txt.
static void add_app_sources(const char *app_folder, bool objc, list_t *sources)
{
    add_files(app_folder, ".c", sources);
    add_files(app_folder, ".cpp", sources);
    if (objc)
    {
        add_files(app_folder, ".m", sources);
    }
    char *sources_list = format("%s/sources.txt", app_folder);
    read_lines(sources_list, "", sources);
    free(sources_list);
}

// ccache's path, if it is on PATH and SR_CCACHE isn't 0, or NULL.
static char *find_ccache(void)
{
    const char *use_ccache = getenv("SR_CCACHE");
    if (use_ccache != NULL && strcmp(use_ccache, "0") == 0)
    {
        return NULL;
    }
    char *ccache = find_on_path("ccache");
    if (ccache != NULL && getenv("CCACHE_BASEDIR") == NULL)
    {
        // Paths relative to the checkout, for hits from another one.
        char cwd[PATH_MAX];
        if (getcwd(cwd, sizeof(cwd)) != NULL)
        {
#if defined(_WIN32)
            _putenv_s("CCACHE_BASEDIR", cwd);
#else
            setenv("CCACHE_BASEDIR", cwd, 1);
#endif
        }
    }
    return ccache;
}

// The flags every build takes on every platform, after the platform's own: the default pixel
// format unless the flags given name one, the app's folder and the platform's sources folder
// (each unless it is NULL), then build_flags.txt, only its -I lines if includes_only is set
// (cl, which takes no -W), with lib/ and apps/ in root unless it is NULL. The flags given
// follow them. A build with scripts (REPORT_SNAPSHOT) records Nuklear's widgets, for them to name.
// The warnings go before all of these, which turn some off.
static void add_shared_flags(const list_t *flags, const char *root, const char *app_folder,
                             const char *platform_include, bool includes_only, list_t *common)
{
    bool pixel_named = false;
    bool scripts = false;
    bool widgets_named = false;
    for (int32_t i = 0; i < flags->count; i++)
    {
        pixel_named |= strstr(flags->items[i], "SR_PIXEL_") != NULL;
        scripts |= strstr(flags->items[i], "REPORT_SNAPSHOT=1") != NULL;
        widgets_named |= strstr(flags->items[i], "NK_BACKBUFFER_WIDGETS") != NULL;
    }
    if (scripts && !widgets_named)
    {
        list_add(common, "-DNK_BACKBUFFER_WIDGETS=1");
    }
    if (!pixel_named)
    {
        list_add(common, "-DSR_PIXEL_RGB565");
    }
    if (app_folder != NULL)
    {
        char *app_include = format("-I%s", app_folder);
        list_add(common, app_include);
        free(app_include);
        // An app without a sources.txt compiles the libraries in its own file, after its globals,
        // which their parameters and locals then shadow. The other apps check the libraries.
        char *sources_list = format("%s/sources.txt", app_folder);
        if (!includes_only && !is_file(sources_list))
        {
            list_add(common, "-Wno-shadow");
        }
        free(sources_list);
    }
    if (platform_include != NULL)
    {
        list_add(common, platform_include);
    }
    list_t lines = {0};
    if (!read_lines("platforms/desktop/build_flags.txt", "", &lines))
    {
        fail("no platforms/desktop/build_flags.txt: run from a checkout");
    }
    for (int32_t i = 0; i < lines.count; i++)
    {
        const char *line = lines.items[i];
        bool include = strncmp(line, "-I", 2) == 0;
        if (includes_only && !include)
        {
            continue;
        }
        if (root != NULL && include &&
            (strncmp(line + 2, "lib/", 4) == 0 || strncmp(line + 2, "apps/", 5) == 0))
        {
            char *moved = format("-I%s/%s", root, line + 2);
            list_add(common, moved);
            free(moved);
        }
        else
        {
            list_add(common, line);
        }
    }
    list_add_all(common, flags);
}

// A growing list of commands.
typedef struct
{
    command_t *items;
    int32_t count;
    int32_t capacity;
} commands_t;

static void commands_add(commands_t *commands, command_t command)
{
    if (commands->count == commands->capacity)
    {
        int32_t capacity = commands->capacity ? commands->capacity * 2 : 64;
        command_t *items = realloc(commands->items, (size_t)capacity * sizeof(command_t));
        if (items == NULL)
        {
            fail("out of memory");
        }
        commands->items = items;
        commands->capacity = capacity;
    }
    commands->items[commands->count++] = command;
}

// The object the source compiles to in the compile's folder, as a new string: named by the
// source's path, so two sources of one name don't collide.
static char *object_of(const compile_t *compile, const char *source)
{
    const char *folder = compile->objects_folder;
    const char *dot = strrchr(source, '.');
    char *object = format("%s/%.*s%s", folder, (int)(dot - source), source,
                          compile->msvc ? ".obj" : ".o");
    for (char *c = object + strlen(folder) + 1; *c != '\0'; c++)
    {
        *c = is_separator(*c) || *c == ':' ? '_' : *c;
    }
    return object;
}

// Adds the command that compiles the source into the object, through ccache unless it is NULL,
// its output to a log beside the object. True if the source is C++, which the link then needs.
static bool add_compile(const compile_t *compile, const char *ccache, const char *source,
                        const char *object, commands_t *commands)
{
    if (!is_file(source))
    {
        fail("no such source: %s", source);
    }
    bool cpp = ends_with(source, ".cpp");
    list_t args = {0};
    if (ccache != NULL)
    {
        list_add(&args, ccache);
    }
    bool objc = ends_with(source, ".m");
    list_add_all(&args, cpp ? &compile->cpp : objc ? &compile->objc : &compile->c);
    list_add_all(&args, &compile->common);
    if (compile->msvc)
    {
        char *object_flag = format("/Fo%s", object);
        const char *const tail[] = {"/c", source, object_flag, NULL};
        list_add_many(&args, tail);
        free(object_flag);
    }
    else
    {
        const char *const tail[] = {"-c", source, "-o", object, NULL};
        list_add_many(&args, tail);
    }
    // cl prints the name of the source it compiles.
    const char *slash = strrchr(source, '/');
    command_t command = {args, format("%s.log", object),
                         compile->msvc ? (slash ? slash + 1 : source) : NULL};
    commands_add(commands, command);
    return cpp;
}

// Adds the recorder of the probes (desktop_trace.c) to the flags every source takes.
static void add_trace(list_t *common)
{
    const char *const switches[] = {"-DDESKTOP_TRACE=1", "-DSR_PROBE_HOOKS=1",
                                    "-DREPORT_SNAPSHOT=1", "-DNK_BACKBUFFER_WIDGETS=1", NULL};
    list_add_many(common, switches);
}

// Adds Tracy to the app's compile. The client's compile already has its compiler and flags; it
// gets Tracy's switches, those among the flags given too, and none of the app's flags. The app's
// sources find Tracy's headers through system_include, the compiler's flag for a folder whose
// headers it doesn't warn of.
static void add_tracy(const options_t *options, const char *system_include, compile_t *client,
                      compile_t *compile)
{
    const char *const switches[] = {"-DTRACY_ENABLE", "-DTRACY_ON_DEMAND", NULL};
    list_add_many(&client->common, switches);
    for (int32_t i = 0; i < options->flags.count; i++)
    {
        if (strncmp(options->flags.items[i] + 1, "DTRACY_", 7) == 0)
        {
            list_add(&client->common, options->flags.items[i]);
        }
    }
    client->objects_folder = compile->objects_folder;
    client->msvc = compile->msvc;
    list_add_many(&compile->common, switches);
    const char *const app_switches[] = {"-DDESKTOP_TRACY=1", "-DSR_PROBE_HOOKS=1", NULL};
    list_add_many(&compile->common, app_switches);
    char *include = format("%s%s/public", system_include, options->tracy);
    list_add(&compile->common, include);
    free(include);
    compile->tracy = client;
    compile->tracy_client = format("%s/public/TracyClient.cpp", options->tracy);
}

// Compiles the sources, jobs at a time, adding their objects to the list; exits if one fails.
// True if any of them is C++, which the link then needs.
static bool compile_all(const compile_t *compile, const list_t *sources, int32_t jobs,
                        list_t *objects)
{
    char *ccache = find_ccache();
    make_folders(compile->objects_folder);
    commands_t compiles = {0};
    bool any_cpp = false;
    if (compile->tracy != NULL)
    {
        // First, as it takes the longest.
        char *object = object_of(compile->tracy, compile->tracy_client);
        list_add(objects, object);
        any_cpp |= add_compile(compile->tracy, ccache, compile->tracy_client, object, &compiles);
        free(object);
    }
    for (int32_t i = 0; i < sources->count; i++)
    {
        char *object = object_of(compile, sources->items[i]);
        list_add(objects, object);
        any_cpp |= add_compile(compile, ccache, sources->items[i], object, &compiles);
        free(object);
    }
    if (!run_all(compiles.items, compiles.count, jobs))
    {
        exit(1);
    }
    free(ccache);
    return any_cpp;
}

#if !defined(_WIN32)
// Returns the bundle's full path.
static char *build_macos(const options_t *options)
{
    bool debug = options->debug;
    const char *app = options->app;
    const char *name = strcmp(app, "demo") == 0 ? "backbuffer" : app;
    char *out = format("platforms/macos/build/%s", options->configuration);
    char *bundle = format("%s/%s.app", out, name);
    char *executable = format("%s/Contents/MacOS/%s", bundle, name);
    char *app_folder = format("apps/%s", app);
    const char *identity = getenv("SR_SIGN");
    if (identity == NULL || *identity == '\0')
    {
        identity = "Apple Development";
    }
    bool sign = strcmp(identity, "none") != 0;

    list_t sources = {0};
    list_add(&sources, "platforms/posix/platform_posix.c");
    add_files("platforms/desktop", ".c", &sources);
    add_files("platforms/macos/src", ".m", &sources);
    add_app_sources(app_folder, true, &sources);

    // The compiler and SDK, found once: ccache sees the real clang, not xcrun's shim, so a new
    // toolchain misses the cache. The real clang needs the SDK named.
    char *clang = first_line_of("xcrun -f clang");
    char *clangxx = first_line_of("xcrun -f clang++");
    char *sdk = first_line_of("xcrun --sdk macosx --show-sdk-path");
    if (clang == NULL || clangxx == NULL || sdk == NULL)
    {
        fail("no clang or SDK: install the Command Line Tools (xcode-select --install)");
    }

    compile_t compile = {0};
    compile.objects_folder = format("%s/obj/%s", out, app);
    const char *const c_flags[] = {"-std=gnu99", NULL};
    list_add(&compile.c, clang);
    list_add_many(&compile.c, c_flags);
    const char *const cpp_flags[] = {"-std=gnu++14", "-Wc++20-designator", NULL};
    list_add(&compile.cpp, clangxx);
    list_add_many(&compile.cpp, cpp_flags);
    const char *const objc_flags[] = {"-std=gnu99", "-fobjc-arc", "-fobjc-weak",
                                      "-DOBJC_OLD_DISPATCH_PROTOTYPES=0", NULL};
    list_add(&compile.objc, clang);
    list_add_many(&compile.objc, objc_flags);
    if (!debug)
    {
        list_add(&compile.objc, "-DNS_BLOCK_ASSERTIONS=1");
    }

    list_t *common = &compile.common;
    list_add(common, "-isysroot");
    list_add(common, sdk);
    list_add(common, "-mmacosx-version-min=" MACOS_MINIMUM);
    if (debug)
    {
        const char *const flags[] = {"-O0", "-g", "-DDEBUG=1", NULL};
        list_add_many(common, flags);
    }
    else
    {
        const char *const flags[] = {"-O3", "-g", "-DNDEBUG=1", NULL};
        list_add_many(common, flags);
    }
    const char *const code_flags[] = {"-fno-common", "-fvisibility=hidden", NULL};
    list_add_many(common, code_flags);
    list_add_many(common, clang_warnings);
    add_shared_flags(&options->flags, NULL, app_folder, "-Iplatforms/macos/src", false, common);
    if (options->trace)
    {
        add_trace(common);
    }
    compile_t tracy = {0};
    if (options->tracy != NULL)
    {
        const char *const client[] = {clangxx, "-std=c++17", "-isysroot", sdk,
                                      "-mmacosx-version-min=" MACOS_MINIMUM, "-O2", "-g", "-w",
                                      "-DNDEBUG=1", "-fvisibility=hidden", NULL};
        list_add_many(&tracy.cpp, client);
        add_tracy(options, "-isystem", &tracy, &compile);
    }

    list_t objects = {0};
    bool any_cpp = compile_all(&compile, &sources, job_count(options->jobs), &objects);

    // A fresh bundle each time, so nothing stays of an earlier build's resources.
    const char *const remove_bundle[] = {"rm", "-rf", bundle, NULL};
    list_t args = {0};
    list_add_many(&args, remove_bundle);
    run(&args);

    char *executable_folder = folder_of(executable);
    make_folders(executable_folder);
    args.count = 0;
    list_add(&args, any_cpp ? clangxx : clang);
    const char *const link[] = {"-isysroot", sdk, "-mmacosx-version-min=" MACOS_MINIMUM,
                                "-Wl,-dead_strip", "-fobjc-arc", "-fobjc-link-runtime",
                                "-framework", "Cocoa",
                                "-framework", "IOKit", "-framework", "IOSurface",
                                "-framework", "QuartzCore", "-o", executable, NULL};
    list_add_many(&args, link);
    if (sign)
    {
        // codesign signs it below: no ad hoc signature from the linker to replace.
        list_add(&args, "-Wl,-no_adhoc_codesign");
    }
    list_add_all(&args, &objects);
    run(&args);

    // The bundle: Info.plist, PkgInfo, the icon and the app's resources.
    char *identifier = format("com.steliaros.%s", name);
    for (char *c = identifier; *c != '\0'; c++)
    {
        *c = *c == '_' ? '-' : *c;
    }
    char *plist = format(info_plist, name, identifier, name);
    char *plist_path = format("%s/Contents/Info.plist", bundle);
    write_file(plist_path, plist);
    char *package_info = format("%s/Contents/PkgInfo", bundle);
    write_file(package_info, "APPL????");
    char *resources = format("%s/Contents/Resources", bundle);
    make_folders(resources);
    const char *const copy_icon[] = {"cp", "platforms/macos/AppIcon.icns", resources, NULL};
    args.count = 0;
    list_add_many(&args, copy_icon);
    run(&args);
    char *bundle_resources = format("%s/resources", resources);
    copy_resources(app_folder, bundle_resources);

    if (!debug)
    {
        char *symbols = format("%s.dSYM", bundle);
        const char *const dsymutil[] = {"dsymutil", executable, "-o", symbols, NULL};
        args.count = 0;
        list_add_many(&args, dsymutil);
        run(&args);
    }

    if (sign)
    {
        char *entitlements = format("%s/entitlements.plist", compile.objects_folder);
        write_file(entitlements, entitlements_plist);
        const char *const codesign[] = {"codesign", "--force", "--sign", identity,
                                        "--options", "runtime", "--entitlements", entitlements,
                                        "--timestamp=none", "--generate-entitlement-der",
                                        bundle, NULL};
        args.count = 0;
        list_add_many(&args, codesign);
        run(&args);
    }

    char cwd[PATH_MAX];
    char *built = format("%s/%s", getcwd(cwd, sizeof(cwd)) ? cwd : ".", bundle);
    printf("built %s\n", built);
    return built;
}

// Whether the compiler is clang, by the first line it prints for --version.
static bool is_clang(const char *compiler)
{
    char *command = format("'%s' --version 2>/dev/null", compiler);
    char *line = first_line_of(command);
    bool clang = line != NULL && strstr(line, "clang") != NULL;
    free(command);
    free(line);
    return clang;
}

// The warnings a compiler takes: every clang's, or gcc's.
static void add_warnings(bool clang, list_t *args)
{
    const char *const gcc_warnings[] = {"-Wall", "-Wextra", "-Werror", NULL};
    list_add_many(args, clang ? clang_warnings : gcc_warnings);
}

// Returns the executable's full path.
static char *build_linux(const options_t *options)
{
    const char *app = options->app;
    const char *name = strcmp(app, "demo") == 0 ? "backbuffer" : app;
    char *out = format("platforms/linux/build/%s", options->configuration);
    char *executable = format("%s/%s", out, name);
    char *app_folder = format("apps/%s", app);

    list_t sources = {0};
    list_add(&sources, "platforms/posix/platform_posix.c");
    add_files("platforms/desktop", ".c", &sources);
    add_files("platforms/linux/src", ".c", &sources);
    add_app_sources(app_folder, false, &sources);

    const char *cc = getenv("CC");
    const char *cxx = getenv("CXX");
    cc = cc != NULL && *cc != '\0' ? cc : "cc";
    cxx = cxx != NULL && *cxx != '\0' ? cxx : "c++";

    // -ldl for dlopen (libdbus, platform_keep_screen_on) where glibc is older than 2.34.
    list_t libs = {0};
    const char *const base_libs[] = {"-lX11", "-lXext", "-lpthread", "-lm", "-ldl", NULL};
    list_add_many(&libs, base_libs);
    // RENDER where its header is installed, unless LINUX_XRENDER=0 (to time the CPU's scaling).
    const char *xrender = getenv("LINUX_XRENDER");
    bool render_off = xrender != NULL && strcmp(xrender, "0") == 0;
    bool render = !render_off && is_file("/usr/include/X11/extensions/Xrender.h");
    if (render)
    {
        list_add(&libs, "-lXrender");
    }
    // XInput2, for a trackpad's pinch (2.4's gestures), where its header is installed.
    bool xinput = is_file("/usr/include/X11/extensions/XInput2.h");
    if (xinput)
    {
        list_add(&libs, "-lXi");
    }

    compile_t compile = {0};
    compile.objects_folder = format("%s/obj/%s", out, app);
    list_add(&compile.c, cc);
    list_add(&compile.c, "-std=gnu99");
    add_warnings(is_clang(cc), &compile.c);
    bool cxx_clang = is_clang(cxx);
    list_add(&compile.cpp, cxx);
    list_add(&compile.cpp, "-std=c++14");
    add_warnings(cxx_clang, &compile.cpp);
    if (cxx_clang)
    {
        list_add(&compile.cpp, "-Wc++20-designator");
    }

    list_t *common = &compile.common;
    if (options->debug)
    {
        const char *const flags[] = {"-O0", "-g", "-DDEBUG=1", NULL};
        list_add_many(common, flags);
    }
    else
    {
        const char *const flags[] = {"-O3", "-DNDEBUG=1", NULL};
        list_add_many(common, flags);
    }
    list_add(common, render ? "-DLINUX_XRENDER=1" : "-DLINUX_XRENDER=0");
    list_add(common, xinput ? "-DLINUX_XINPUT=1" : "-DLINUX_XINPUT=0");
    add_shared_flags(&options->flags, NULL, app_folder, "-Iplatforms/linux/src", false, common);
    if (options->trace)
    {
        add_trace(common);
    }
    compile_t tracy = {0};
    if (options->tracy != NULL)
    {
        const char *const client[] = {cxx, "-std=c++17", "-O2", "-w", "-DNDEBUG=1", NULL};
        list_add_many(&tracy.cpp, client);
        add_tracy(options, "-isystem", &tracy, &compile);
    }

    list_t objects = {0};
    bool any_cpp = compile_all(&compile, &sources, job_count(options->jobs), &objects);

    list_t args = {0};
    list_add(&args, any_cpp ? cxx : cc);
    list_add(&args, "-o");
    list_add(&args, executable);
    list_add_all(&args, &objects);
    list_add_all(&args, &libs);
    run(&args);

    // The app's resources (PLATFORM_FILES_RESOURCES) beside it, named by it: every app is built
    // in the one folder.
    char *resources = format("%s_resources", executable);
    copy_resources(app_folder, resources);

    char cwd[PATH_MAX];
    char *built = format("%s/%s", getcwd(cwd, sizeof(cwd)) ? cwd : ".", executable);
    printf("built %s (RENDER: %s, pinch: %s)\n", built,
           render ? "yes" : render_off ? "no, LINUX_XRENDER=0" : "no, install libxrender-dev",
           xinput ? "yes" : "no, install libxi-dev");
    return built;
}
#endif

#if defined(_WIN32)
// cl's /W4 warns of what GCC's -Wall -Wextra doesn't, which the code isn't written to: narrowing
// conversions (4244, 4305, 4310), shadowing (4456, 4457), unreachable code (4702), and in
// Nuklear, which isn't ours to change, 4116, 4701 and 5287. Unused parameters and functions
// (4100, 4505) are left out as elsewhere.
static const char *const cl_warnings[] = {
    "/W4", "/WX", "/wd4100", "/wd4505", "/wd4244", "/wd4305", "/wd4310", "/wd4456", "/wd4457",
    "/wd4702", "/wd4116", "/wd4701", "/wd5287", NULL,
};

// Returns the executable's full path.
static char *build_windows(const options_t *options, const char *build_dir)
{
    const char *app = options->app;
    const char *name = strcmp(app, "demo") == 0 ? "backbuffer" : app;
    char *out = build_dir != NULL ? format("%s/%s", build_dir, options->configuration)
                                  : format("platforms/windows/build/%s", options->configuration);
    char *executable = format("%s/%s.exe", out, name);
    char *app_folder = format("apps/%s", app);

    // compiler.bat checks CC and sets up Visual Studio's environment for it.
    const char *cc = getenv("CC");
    cc = cc != NULL && *cc != '\0' ? cc : "clang-cl";
    bool clang = _stricmp(cc, "clang-cl") == 0;
    if (!clang && _stricmp(cc, "cl") != 0)
    {
        fail("CC must be clang-cl or cl, not %s", cc);
    }

    list_t sources = {0};
    add_files("platforms/desktop", ".c", &sources);
    add_files("platforms/windows/src", ".c", &sources);
    add_app_sources(app_folder, false, &sources);

    compile_t compile = {0};
    compile.objects_folder = format("%s/obj/%s", out, app);
    compile.msvc = true;
    list_add(&compile.c, cc);
    list_add(&compile.c, "/std:c11");
    list_add(&compile.cpp, cc);
    // cl takes C++14's designated initialisers only as C++20's.
    list_add(&compile.cpp, clang ? "/std:c++14" : "/std:c++20");
    list_add(&compile.cpp, "/EHsc");
    if (clang)
    {
        list_add(&compile.cpp, "-Wc++20-designator");
    }

    list_t *common = &compile.common;
    list_add(common, "/nologo");
    list_add(common, "/utf-8");
    if (options->debug)
    {
        // Debug information in each object (/Z7), not a PDB the compiles share, which ccache
        // can't cache and parallel compiles would contend for; the link writes the program's.
        const char *const flags[] = {"/Od", "/Z7", "/MTd", "/DDEBUG=1", NULL};
        list_add_many(common, flags);
    }
    else
    {
        const char *const flags[] = {"/O2", "/MT", "/DNDEBUG=1", NULL};
        list_add_many(common, flags);
    }
    if (clang)
    {
        // clang-cl's /W4 is clang's -Wall -Wextra, and its -Wall /Wall: -Weverything.
        const char *const flags[] = {"/W4", "/WX", NULL};
        list_add_many(common, flags);
        list_add_many(common, clang_warnings + 3);
    }
    else
    {
        list_add_many(common, cl_warnings);
    }
    list_add(common, "/D_CRT_SECURE_NO_WARNINGS");
    add_shared_flags(&options->flags, NULL, app_folder, "-Iplatforms/windows/src", !clang, common);
    if (options->trace)
    {
        if (!clang)
        {
            fail("--trace needs clang-cl: cl can't build SR_PROBE_HOOKS");
        }
        add_trace(common);
    }
    compile_t tracy = {0};
    if (options->tracy != NULL)
    {
        if (!clang)
        {
            fail("--tracy needs clang-cl: cl can't build SR_PROBE_HOOKS");
        }
        // The C runtime the app takes. The client's #pragmas name the libraries it links.
        const char *const client[] = {cc, "/nologo", "/std:c++17", "/EHsc", "/O2", "/w",
                                      "/DNDEBUG=1", options->debug ? "/MTd" : "/MT", NULL};
        list_add_many(&tracy.cpp, client);
        add_tracy(options, "-imsvc", &tracy, &compile);
    }

    // clang-cl and cl link C++ the same as C.
    list_t objects = {0};
    compile_all(&compile, &sources, job_count(options->jobs), &objects);

    // The icon (assets/backbuffer.rc), by the Windows SDK's resource compiler.
    char *resource = format("%s/backbuffer.res", compile.objects_folder);
    const char *const rc[] = {"rc", "/nologo", "/fo", resource,
                              "platforms\\windows\\assets\\backbuffer.rc", NULL};
    list_t args = {0};
    list_add_many(&args, rc);
    run(&args);

    // A windowed program that still starts at main() (see main_windows.c).
    char *output_flag = format("/Fe%s", executable);
    args.count = 0;
    list_add(&args, cc);
    list_add(&args, "/nologo");
    list_add(&args, output_flag);
    list_add_all(&args, &objects);
    const char *const link[] = {resource, "user32.lib", "gdi32.lib", "dwmapi.lib", "/link",
                                "/SUBSYSTEM:WINDOWS", "/ENTRY:mainCRTStartup", NULL};
    list_add_many(&args, link);
    if (options->debug)
    {
        list_add(&args, "/DEBUG");
    }
    run(&args);

    // The app's resources (PLATFORM_FILES_RESOURCES) beside it, named by it: every app is built
    // in the one folder.
    char *resources = format("%s/%s_resources", out, name);
    copy_resources(app_folder, resources);

    char cwd[PATH_MAX];
    char *built = build_dir != NULL ? executable
                                    : format("%s/%s", getcwd(cwd, sizeof(cwd)) ? cwd : ".", executable);
    for (char *c = built; *c != '\0'; c++)
    {
        *c = *c == '/' ? '\\' : *c;
    }
    printf("built %s (%s)\n", built, cc);
    return built;
}
#endif

// What build check builds: the configurations named (configurations.txt) and examples, or all
// of them if none is named; lib/ and apps/ from root, unless it is NULL; into out.
typedef struct
{
    const char *root;
    const char *out;
    bool sanitize;
    bool coverage;
    const char *jobs;
    list_t names;
} check_t;

// How every check build compiles and links: the command that compiles a C source, before the
// shared flags, the command that links, before the objects, and the compiler's kind.
typedef struct
{
    list_t compile;
    list_t link;
    bool msvc;
    bool includes_only;
} check_tools_t;

#if defined(_WIN32)
#define CHECK_PLATFORM_SOURCE "platforms/windows/src/platform_windows.c"
#define CHECK_EXECUTABLE ".exe"

static void check_tools(const check_t *check, check_tools_t *tools)
{
    if (check->sanitize || check->coverage)
    {
        fail("--sanitize and --coverage are for macOS and Linux");
    }
    const char *cc = getenv("CC");
    cc = cc != NULL && *cc != '\0' ? cc : "clang-cl";
    bool clang = _stricmp(cc, "clang-cl") == 0;
    if (!clang && _stricmp(cc, "cl") != 0)
    {
        fail("CC must be clang-cl or cl, not %s", cc);
    }
    tools->msvc = true;
    tools->includes_only = !clang;
    // Asserts on (no NDEBUG). No fused multiply-adds, which would change the hashes: cl
    // contracts only under /fp:contract, clang-cl unless told not to, through -Xclang, which
    // ccache caches, where it refuses /clang:.
    const char *const flags[] = {"/std:c11", "/nologo", "/utf-8", "/O2", "/MT", NULL};
    list_add(&tools->compile, cc);
    list_add_many(&tools->compile, flags);
    if (clang)
    {
        const char *const clang_flags[] = {"-Xclang", "-ffp-contract=off", "/W4", "/WX", NULL};
        list_add_many(&tools->compile, clang_flags);
        list_add_many(&tools->compile, clang_warnings + 3);
    }
    else
    {
        list_add_many(&tools->compile, cl_warnings);
    }
    list_add(&tools->compile, "/D_CRT_SECURE_NO_WARNINGS");
    list_add(&tools->link, cc);
    list_add(&tools->link, "/nologo");
}

static void add_link(const check_tools_t *tools, const char *executable, const list_t *objects,
                     commands_t *links)
{
    list_t args = {0};
    list_add_all(&args, &tools->link);
    char *output_flag = format("/Fe%s", executable);
    list_add(&args, output_flag);
    free(output_flag);
    list_add_all(&args, objects);
    command_t command = {args, format("%s.log", executable), NULL};
    commands_add(links, command);
}
#else
#define CHECK_PLATFORM_SOURCE "platforms/posix/platform_posix.c"
#define CHECK_EXECUTABLE ""

static void check_tools(const check_t *check, check_tools_t *tools)
{
    if (check->sanitize && check->coverage)
    {
        fail("--sanitize or --coverage, not both");
    }
    // CC, but for coverage: clang, whose llvm-profdata and llvm-cov coverage.sh runs. On the
    // Mac, the real clang, as the apps build (build_macos), with the SDK named.
    const char *cc = getenv("CC");
    char *compiler = cc != NULL && *cc != '\0' && !check->coverage ? format("%s", cc) : NULL;
    list_t flags = {0};
#if defined(__APPLE__)
    if (compiler == NULL)
    {
        compiler = first_line_of("xcrun -f clang");
        char *sdk = first_line_of("xcrun --sdk macosx --show-sdk-path");
        if (compiler == NULL || sdk == NULL)
        {
            fail("no clang or SDK: install the Command Line Tools (xcode-select --install)");
        }
        list_add(&flags, "-isysroot");
        list_add(&flags, sdk);
    }
#else
    if (compiler == NULL)
    {
        compiler = format("%s", check->coverage ? "clang" : "cc");
    }
#endif
    bool clang = is_clang(compiler);
    if (check->coverage)
    {
        const char *const coverage[] = {"-O1", "-g", "-fprofile-instr-generate",
                                        "-fcoverage-mapping", NULL};
        list_add_many(&flags, coverage);
    }
    else
    {
        // No fused multiply-adds, so that every compiler draws the same pixels. Asserts on.
        const char *const optimise[] = {"-O2", "-ffp-contract=off", NULL};
        list_add_many(&flags, optimise);
    }
    if (check->sanitize)
    {
        const char *const sanitize[] = {"-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                                        NULL};
        list_add_many(&flags, sanitize);
    }
    list_add(&flags, "-pthread");
    list_add(&tools->compile, compiler);
    list_add(&tools->compile, "-std=gnu99");
    list_add_all(&tools->compile, &flags);
    add_warnings(clang, &tools->compile);
    if (check->sanitize && !clang)
    {
        // GCC's -Wstringop-overflow misfires on ASan's instrumentation (in Nuklear's charts).
        list_add(&tools->compile, "-Wno-stringop-overflow");
    }
    list_add(&tools->link, compiler);
    list_add_all(&tools->link, &flags);
}

static void add_link(const check_tools_t *tools, const char *executable, const list_t *objects,
                     commands_t *links)
{
    list_t args = {0};
    list_add_all(&args, &tools->link);
    list_add(&args, "-o");
    list_add(&args, executable);
    list_add_all(&args, objects);
    list_add(&args, "-lm");
    command_t command = {args, format("%s.log", executable), NULL};
    commands_add(links, command);
}
#endif

// The path in the check's root, as a new string.
static char *in_root(const check_t *check, const char *path)
{
    return check->root != NULL ? format("%s/%s", check->root, path) : format("%s", path);
}

// How one configuration's sources, or one example's own, compile: with the app's folder (or
// none), the defines, the objects into the folder.
static compile_t check_compile(const check_t *check, const check_tools_t *tools,
                               const char *app_folder, const list_t *defines,
                               const char *objects_folder)
{
    compile_t compile = {0};
    list_add_all(&compile.c, &tools->compile);
    add_shared_flags(defines, check->root, app_folder, NULL, tools->includes_only,
                     &compile.common);
    compile.objects_folder = objects_folder;
    compile.msvc = tools->msvc;
    return compile;
}

// Adds the files that the app's sources.txt names from outside its folder, such as apps/shared's,
// in the root: none in a revision from before sources.txt, whose apps have their own.
static void add_shared_sources(const check_t *check, const char *app, list_t *sources)
{
    char *app_sources = format("apps/%s/sources.txt", app);
    char *path = in_root(check, app_sources);
    list_t lines = {0};
    read_lines(path, "", &lines);
    for (int32_t i = 0; i < lines.count; i++)
    {
        char *source = in_root(check, lines.items[i]);
        list_add(sources, source);
        free(source);
    }
    free(path);
    free(app_sources);
}

// The configuration's defines (configurations.txt) added to the list; false if there is no
// such configuration.
static bool configuration_defines(const char *name, list_t *defines)
{
    list_t lines = {0};
    if (!read_lines("tools/check/configurations.txt", "", &lines))
    {
        fail("no tools/check/configurations.txt");
    }
    for (int32_t i = 0; i < lines.count; i++)
    {
        char *words = lines.items[i];
        size_t length = strcspn(words, " \t");
        if (length != strlen(name) || strncmp(words, name, length) != 0)
        {
            continue;
        }
        for (char *word = strtok(words + length, " \t"); word != NULL; word = strtok(NULL, " \t"))
        {
            list_add(defines, word);
        }
        return true;
    }
    return false;
}

// Adds the compiles and the link of a configuration's check driver: the demo's scenes and what
// they need, without the app around them (app.c), for check.c is the app.
static void add_check_driver(const check_t *check, const check_tools_t *tools,
                             const char *ccache, const char *name, commands_t *compiles,
                             commands_t *links)
{
    list_t defines = {0};
    if (!configuration_defines(name, &defines))
    {
        fail("no configuration %s in tools/check/configurations.txt", name);
    }
    char *folder = format("%s/%s", check->out, name);
    char *objects_folder = format("%s/obj", folder);
    make_folders(objects_folder);
    char *demo = in_root(check, "apps/demo");
    compile_t compile = check_compile(check, tools, demo, &defines, objects_folder);

    list_t sources = {0};
    list_t scenes = {0};
    add_files(demo, ".c", &scenes);
    char *app = format("%s/app.c", demo);
    for (int32_t i = 0; i < scenes.count; i++)
    {
        if (strcmp(scenes.items[i], app) != 0)
        {
            list_add(&sources, scenes.items[i]);
        }
    }
    add_shared_sources(check, "demo", &sources);
    const char *const driver[] = {"tools/check/platform_host.c", CHECK_PLATFORM_SOURCE,
                                  "platforms/desktop/platform_convert.c",
                                  "platforms/desktop/platform_files.c",
                                  "platforms/desktop/thread_pool.c", "tools/check/check.c",
                                  "tools/check/check_assets.c", "tools/check/check_scene.c",
                                  "tools/check/check_sprites.c", "tools/check/check_probes.c", NULL};
    list_add_many(&sources, driver);

    list_t objects = {0};
    for (int32_t i = 0; i < sources.count; i++)
    {
        char *object = object_of(&compile, sources.items[i]);
        add_compile(&compile, ccache, sources.items[i], object, compiles);
        list_add(&objects, object);
        free(object);
    }
    char *executable = format("%s/check" CHECK_EXECUTABLE, folder);
    add_link(tools, executable, &objects, links);
}

// Adds the compiles and links of the examples (examples.txt), each built with examples.c in
// the esp32 configuration's defines into out/examples/<example>/<example>. The platform's files
// and those of apps/shared compile once for them all; each example's own, with its folder. The
// scripts are this tree's, as examples.c is, whatever the root.
static void add_examples(const check_t *check, const check_tools_t *tools, const char *ccache,
                         commands_t *compiles, commands_t *links)
{
    list_t defines = {0};
    configuration_defines("esp32", &defines);
    list_add(&defines, "-DNK_BACKBUFFER_WIDGETS=1");  // for their scripts to name widgets
    list_t examples = {0};
    if (!read_lines("tools/check/examples.txt", "", &examples))
    {
        fail("no tools/check/examples.txt");
    }
    char *folder = format("%s/examples", check->out);
    char *objects_folder = format("%s/obj", folder);
    make_folders(objects_folder);
    compile_t shared = check_compile(check, tools, NULL, &defines, objects_folder);
    // The platform's files with the code that runs scripts (platform_desktop.h).
    list_t platform_defines = {0};
    list_add_all(&platform_defines, &defines);
    list_add(&platform_defines, "-DREPORT_SNAPSHOT=1");
    compile_t scripted = check_compile(check, tools, NULL, &platform_defines, objects_folder);

    const char *const platform[] = {"tools/check/examples.c", CHECK_PLATFORM_SOURCE,
                                    "platforms/desktop/platform_convert.c",
                                    "platforms/desktop/platform_desktop.c",
                                    "platforms/desktop/platform_files.c",
                                    "platforms/desktop/thread_pool.c", NULL};
    list_t platform_objects = {0};
    for (int32_t i = 0; platform[i] != NULL; i++)
    {
        char *object = object_of(&scripted, platform[i]);
        add_compile(&scripted, ccache, platform[i], object, compiles);
        list_add(&platform_objects, object);
        free(object);
    }
    list_t compiled = {0};
    for (int32_t e = 0; e < examples.count; e++)
    {
        const char *example = examples.items[e];
        char *example_path = format("apps/%s", example);
        char *app_folder = in_root(check, example_path);
        compile_t own = check_compile(check, tools, app_folder, &defines, objects_folder);
        list_t objects = {0};
        list_t sources = {0};
        add_files(app_folder, ".c", &sources);
        for (int32_t i = 0; i < sources.count; i++)
        {
            char *object = object_of(&own, sources.items[i]);
            add_compile(&own, ccache, sources.items[i], object, compiles);
            list_add(&objects, object);
            free(object);
        }
        sources.count = 0;
        add_shared_sources(check, example, &sources);
        for (int32_t i = 0; i < sources.count; i++)
        {
            char *object = object_of(&shared, sources.items[i]);
            bool done = false;
            for (int32_t j = 0; j < compiled.count && !done; j++)
            {
                done = strcmp(compiled.items[j], sources.items[i]) == 0;
            }
            if (!done)
            {
                add_compile(&shared, ccache, sources.items[i], object, compiles);
                list_add(&compiled, sources.items[i]);
            }
            list_add(&objects, object);
            free(object);
        }
        list_add_all(&objects, &platform_objects);
        char *executable_folder = format("%s/%s", folder, example);
        make_folders(executable_folder);
        char *resources = format("%s/resources", executable_folder);
        copy_resources(app_folder, resources);
        free(resources);
        char *script = format("tools/check/scripts/%s.txt", example);
        char *script_copy = format("%s/script.txt", executable_folder);
        copy_or_remove(script, script_copy);
        free(script);
        free(script_copy);
        char *executable = format("%s/%s" CHECK_EXECUTABLE, executable_folder, example);
        add_link(tools, executable, &objects, links);
        free(executable);
        free(executable_folder);
        free(app_folder);
        free(example_path);
    }
}

// Builds the check drivers and the examples named: every compile at once, jobs at a time, then
// every link. Exits if one fails.
static void build_check(const check_t *check)
{
    check_tools_t tools = {0};
    check_tools(check, &tools);
    list_t names = {0};
    if (check->names.count > 0)
    {
        list_add_all(&names, &check->names);
    }
    else
    {
        list_t lines = {0};
        read_lines("tools/check/configurations.txt", "", &lines);
        for (int32_t i = 0; i < lines.count; i++)
        {
            lines.items[i][strcspn(lines.items[i], " \t")] = '\0';
            list_add(&names, lines.items[i]);
        }
        list_add(&names, "examples");
    }
    char *ccache = find_ccache();
    commands_t compiles = {0};
    commands_t links = {0};
    for (int32_t i = 0; i < names.count; i++)
    {
        if (strcmp(names.items[i], "examples") == 0)
        {
            add_examples(check, &tools, ccache, &compiles, &links);
        }
        else
        {
            add_check_driver(check, &tools, ccache, names.items[i], &compiles, &links);
        }
    }
    int32_t jobs = job_count(check->jobs);
    if (!run_all(compiles.items, compiles.count, jobs) || !run_all(links.items, links.count, jobs))
    {
        exit(1);
    }
    free(ccache);
}

// Compiles the sources into the folder, as the check driver's compile, with the flags.
static void build_objects(const char *out, const list_t *sources, const list_t *flags,
                          const char *jobs)
{
    check_t check = {0};
    check_tools_t tools = {0};
    check_tools(&check, &tools);
    compile_t compile = check_compile(&check, &tools, NULL, flags, out);
    list_t objects = {0};
    compile_all(&compile, sources, job_count(jobs), &objects);
}

// The name that a line includes, as a new string, or NULL if it isn't an #include of one.
static char *included_name(const char *line, bool *quoted)
{
    line += strspn(line, " \t");
    if (*line != '#')
    {
        return NULL;
    }
    line++;
    line += strspn(line, " \t");
    if (strncmp(line, "include", 7) != 0)
    {
        return NULL;
    }
    line += 7;
    line += strspn(line, " \t");
    *quoted = *line == '"';
    if (!*quoted && *line != '<')
    {
        return NULL;
    }
    line++;
    return format("%.*s", (int)strcspn(line, *quoted ? "\"\r\n" : ">\r\n"), line);
}

// Where a file that the one at the path includes is, as a new string, or NULL if it is in none of
// the folders.
static char *find_included(const char *path, const char *name, bool quoted, const list_t *folders)
{
    if (quoted)
    {
        char *folder = folder_of(path);
        char *beside = format("%s/%s", folder, name);
        free(folder);
        if (is_file(beside))
        {
            return beside;
        }
        free(beside);
    }
    for (int32_t i = 0; i < folders->count; i++)
    {
        char *found = format("%s/%s", folders->items[i], name);
        if (is_file(found))
        {
            return found;
        }
        free(found);
    }
    return NULL;
}

// Writes a source to the file with what it includes in place, but for what is joined already, to
// which it adds itself. #line keeps the names that the compiler gives errors and __FILE__.
static void join_source(FILE *file, const char *path, const list_t *folders, list_t *joined)
{
    list_add(joined, path);
    FILE *source = fopen(path, "rb");
    if (source == NULL)
    {
        fail("can't read %s: %s", path, strerror(errno));
    }
    const char *file_name = path;
    for (const char *c = path; *c != '\0'; c++)
    {
        file_name = is_separator(*c) ? c + 1 : file_name;
    }
    fprintf(file, "#line 1 \"%s\"\n", file_name);
    char line[4096];
    int32_t line_number = 1;
    bool at_start = true;
    while (fgets(line, sizeof(line), source) != NULL)
    {
        bool quoted = false;
        char *name = at_start ? included_name(line, &quoted) : NULL;
        char *found = name != NULL ? find_included(path, name, quoted, folders) : NULL;
        if (quoted && found == NULL)
        {
            fail("%s:%d: no %s in the folders given", path, (int)line_number, name);
        }
        at_start = ends_with(line, "\n");
        line_number += at_start;
        if (found == NULL)
        {
            fputs(line, file);
        }
        else
        {
            bool again = false;
            for (int32_t i = 0; i < joined->count; i++)
            {
                again |= strcmp(joined->items[i], found) == 0;
            }
            if (!again)
            {
                join_source(file, found, folders, joined);
            }
            fprintf(file, "#line %d \"%s\"\n", (int)line_number, file_name);
        }
        free(name);
        free(found);
    }
    if (!at_start)
    {
        fputc('\n', file);
    }
    if (ferror(source) != 0)
    {
        fail("can't read %s: %s", path, strerror(errno));
    }
    fclose(source);
}

// Joins a source with what it includes into one file, which is only replaced once it is whole.
static void join(const char *out, const char *source, const list_t *flags)
{
    list_t common = {0};
    add_shared_flags(flags, NULL, NULL, NULL, true, &common);
    // Those given first, as they are the caller's own.
    list_t folders = {0};
    for (int32_t pass = 0; pass < 2; pass++)
    {
        const list_t *from = pass == 0 ? flags : &common;
        for (int32_t i = 0; i < from->count; i++)
        {
            if (strncmp(from->items[i], "-I", 2) == 0)
            {
                list_add(&folders, from->items[i] + 2);
            }
        }
    }
    char *folder = folder_of(out);
    make_folders(folder);
    free(folder);
    char *unfinished = format("%s.new", out);
    FILE *file = fopen(unfinished, "wb");
    if (file == NULL)
    {
        fail("can't write %s: %s", unfinished, strerror(errno));
    }
    list_t joined = {0};
    join_source(file, source, &folders, &joined);
    bool written = ferror(file) == 0;
    written = fclose(file) == 0 && written;
    remove(out);
    if (!written || rename(unfinished, out) != 0)
    {
        fail("can't write %s: %s", out, strerror(errno));
    }
    free(unfinished);
}

// The path as the caller gave it, from the folder it ran the program in, and relative to the
// checkout when it is inside it: a new string.
static char *from_caller(const char *caller, const char *repo, const char *path)
{
#if defined(_WIN32)
    bool absolute = is_separator(path[0]) || (path[0] != '\0' && path[1] == ':');
#else
    bool absolute = path[0] == '/';
#endif
    char *full = absolute ? format("%s", path) : format("%s/%s", caller, path);
    size_t length = strlen(repo);
    if (strncmp(full, repo, length) == 0 && is_separator(full[length]))
    {
        char *inside = format("%s", full + length + 1);
        free(full);
        return inside;
    }
    return full;
}

// Whether the argument is a compiler flag: -X, or /X on Windows as well.
static bool is_flag(const char *argument)
{
#if defined(_WIN32)
    return argument[0] == '-' || argument[0] == '/';
#else
    return argument[0] == '-';
#endif
}

// Whether the argument asks for the usage.
static bool is_help(const char *argument)
{
#if defined(_WIN32)
    if (strcmp(argument, "/?") == 0 || _stricmp(argument, "/help") == 0)
    {
        return true;
    }
#endif
    return strcmp(argument, "-h") == 0 || strcmp(argument, "--help") == 0 ||
           strcmp(argument, "-help") == 0 || strcmp(argument, "-?") == 0 ||
           strcmp(argument, "help") == 0;
}

// Whether apps/<name> is an app: a folder with an app.c.
static bool is_app(const char *name)
{
    if (strpbrk(name, "/\\") != NULL)
    {
        return false;
    }
    char *app_c = format("apps/%s/app.c", name);
    bool app = is_file(app_c);
    free(app_c);
    return app;
}

// Prints the usage, as the platform's scripts take it, to the file. The platform is the one
// given, or this one's if that isn't one.
static void print_usage(FILE *file, const char *platform)
{
    if (platform != NULL && strcmp(platform, "check") == 0)
    {
        fputs("usage: tools/build/bin/build-<system>-<machine> check [--sanitize|--coverage]\n"
              "         [--root DIR] [--out DIR] [-j N] [configuration ...] [examples]\n"
              "  Builds the check driver in each configuration (tools/check/configurations.txt)\n"
              "  and the examples (examples.txt), all of them by default; tools/check's scripts\n"
              "  run it. build.c's top says where they go.\n",
              file);
        return;
    }
    if (platform != NULL && strcmp(platform, "objects") == 0)
    {
        fputs("usage: tools/build/bin/build-<system>-<machine> objects --out DIR [-j N]\n"
              "         [compiler flags...] SOURCE...\n"
              "  Compiles each SOURCE, a path in the checkout, into DIR, for a tool to link.\n",
              file);
        return;
    }
    if (platform != NULL && strcmp(platform, "join") == 0)
    {
        fputs("usage: tools/build/bin/build-<system>-<machine> join --out FILE [-I<folder>...]\n"
              "         SOURCE\n"
              "  Writes SOURCE, a path in the checkout, to FILE with what it includes in place.\n",
              file);
        return;
    }
#if defined(_WIN32)
    (void)platform;
    const char *scripts = "platforms\\windows\\build.bat", *run_script = "run.bat";
    const char *help = "/?, -h, --help";
    const char *environment = "CC=clang-cl or cl, CFLAGS, SR_JOBS, SR_CCACHE=0, BUILD_DIR";
#else
#if defined(__APPLE__)
    bool mac = platform == NULL || strcmp(platform, "linux") != 0;
#else
    bool mac = platform != NULL && strcmp(platform, "macos") == 0;
#endif
    const char *scripts = mac ? "platforms/macos/build.sh" : "platforms/linux/build.sh";
    const char *run_script = "run.sh";
    const char *help = "-h, --help, -?";
    const char *environment = mac ? "CFLAGS, SR_JOBS, SR_CCACHE=0, SR_SIGN"
                                  : "CC, CXX, CFLAGS, SR_JOBS, SR_CCACHE=0, LINUX_XRENDER=0";
#endif
    fprintf(file,
            "usage: %s [debug|release] [app] [-j N] [--trace | --tracy DIR] [compiler flags...]\n"
            "  %s takes the same arguments, builds, then starts the app.\n"
            "  debug|release   the configuration, release by default\n"
            "  app             a folder in apps/, demo (the test app) by default:\n"
            "                 ",
            scripts, run_script);
    list_t names = {0};
    list_folder("apps", &names);
    qsort(names.items, (size_t)names.count, sizeof(char *), compare_strings);
    int32_t column = 17;
    for (int32_t i = 0; i < names.count; i++)
    {
        if (!is_app(names.items[i]))
        {
            continue;
        }
        int32_t length = (int32_t)strlen(names.items[i]) + 1;
        if (column + length > 100)
        {
            fputs("\n                 ", file);
            column = 17;
        }
        fprintf(file, " %s", names.items[i]);
        column += length;
    }
    fprintf(file,
            "\n"
            "  -j N            compiles at once, SR_JOBS by default, else the cores less two\n"
            "  --trace         the app can record its probes: run it with --trace FILE.json\n"
            "  --tracy DIR     sends the probes to Tracy, from its checkout DIR\n"
            "  compiler flags  given to every compile, e.g. -DTEST_NUKLEAR=1; a pixel format\n"
            "                  (-DSR_PIXEL_XRGB8888) replaces SR_PIXEL_RGB565\n"
            "  %-15s this\n"
            "  environment     %s;\n"
            "                  CI=1 prints every command\n",
            help, environment);
}

// Starts the app built at the path, from the folder the program started in.
static void start_app(const char *built, const char *start_folder)
{
    if (chdir(start_folder) != 0)
    {
        fail("can't enter %s: %s", start_folder, strerror(errno));
    }
    printf("running %s\n", built);
    fflush(stdout);
#if defined(_WIN32)
    // As start does: the app runs on, and the build ends.
    list_t args = {0};
    list_add(&args, built);
    char *line = command_line(&args);
    STARTUPINFOA startup = {0};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION information;
    if (!CreateProcessA(built, line, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &information))
    {
        fail("can't run %s: error %lu", built, GetLastError());
    }
    CloseHandle(information.hThread);
    CloseHandle(information.hProcess);
#elif defined(__APPLE__)
    // open brings the app to the front, which a process started from a shell isn't.
    char *const open_args[] = {"open", (char *)built, NULL};
    execvp("open", open_args);
    fail("can't run open: %s", strerror(errno));
#else
    char *const app_args[] = {(char *)built, NULL};
    execv(built, app_args);
    fail("can't run %s: %s", built, strerror(errno));
#endif
}

int main(int argc, char **argv)
{
    // The program is in tools/build/bin/ of the checkout it builds.
    char self[PATH_MAX];
#if defined(_WIN32)
    DWORD self_length = GetModuleFileNameA(NULL, self, sizeof(self));
    if (self_length == 0 || self_length >= sizeof(self))
    {
        fail("can't find myself (%s): error %lu", argv[0], GetLastError());
    }
    // BUILD_DIR as the caller gave it, before the program moves to the checkout.
    const char *build_dir_given = getenv("BUILD_DIR");
    char *build_dir = NULL;
    if (build_dir_given != NULL && *build_dir_given != '\0')
    {
        build_dir = _fullpath(NULL, build_dir_given, 0);
    }
#else
    if (realpath(argv[0], self) == NULL)
    {
        fail("can't find myself (%s): %s", argv[0], strerror(errno));
    }
#endif
    char *repo = folder_of(self);
    for (int32_t i = 0; i < 3; i++)
    {
        char *parent = folder_of(repo);
        free(repo);
        repo = parent;
    }
    rebuild_self(self, repo, argv);
    // The caller's folder: the app runs in it with --run, and check's paths are given from it.
    char start_folder[PATH_MAX];
    if (getcwd(start_folder, sizeof(start_folder)) == NULL)
    {
        fail("can't find the current folder: %s", strerror(errno));
    }
    if (chdir(repo) != 0)
    {
        fail("can't enter %s: %s", repo, strerror(errno));
    }
    const char *ci = getenv("CI");
    on_ci = ci != NULL && *ci != '\0';

    options_t options = {false, NULL, NULL, NULL, false, false, NULL, {0}};
    const char *platform = argc > 1 ? argv[1] : NULL;
    for (int32_t i = 1; i < argc; i++)
    {
        if (is_help(argv[i]))
        {
            print_usage(stdout, platform);
            return 0;
        }
    }
    if (platform == NULL)
    {
        print_usage(stderr, NULL);
        return 1;
    }
    if (strcmp(platform, "check") == 0)
    {
        check_t check = {0};
        for (int32_t i = 2; i < argc; i++)
        {
            bool takes_value = strcmp(argv[i], "-j") == 0 || strcmp(argv[i], "--root") == 0 ||
                               strcmp(argv[i], "--out") == 0;
            if (takes_value && i + 1 >= argc)
            {
                fprintf(stderr, "build: %s needs a value\n", argv[i]);
                print_usage(stderr, platform);
                return 1;
            }
            if (strcmp(argv[i], "-j") == 0)
            {
                check.jobs = argv[++i];
            }
            else if (strncmp(argv[i], "-j", 2) == 0 && argv[i][2] != '\0')
            {
                check.jobs = argv[i] + 2;
            }
            else if (strcmp(argv[i], "--root") == 0)
            {
                check.root = from_caller(start_folder, repo, argv[++i]);
            }
            else if (strcmp(argv[i], "--out") == 0)
            {
                check.out = from_caller(start_folder, repo, argv[++i]);
            }
            else if (strcmp(argv[i], "--sanitize") == 0)
            {
                check.sanitize = true;
            }
            else if (strcmp(argv[i], "--coverage") == 0)
            {
                check.coverage = true;
            }
            else if (argv[i][0] != '-')
            {
                list_add(&check.names, argv[i]);
            }
            else
            {
                fprintf(stderr, "build: not a check option: %s\n", argv[i]);
                print_usage(stderr, platform);
                return 1;
            }
        }
        if (check.out == NULL)
        {
#if defined(_WIN32)
            check.out = build_dir != NULL ? format("%s/check", build_dir)
                                          : "tools/check/build/regression-windows";
#else
            check.out = check.sanitize ? "tools/check/build/sanitize"
                        : check.coverage ? "tools/check/build/coverage"
                                         : "tools/check/build/regression";
#endif
        }
        build_check(&check);
        return 0;
    }
    if (strcmp(platform, "objects") == 0)
    {
        const char *out = NULL;
        const char *jobs = NULL;
        list_t sources = {0};
        list_t flags = {0};
        for (int32_t i = 2; i < argc; i++)
        {
            bool is_out = strcmp(argv[i], "--out") == 0;
            if ((is_out || strcmp(argv[i], "-j") == 0) && i + 1 >= argc)
            {
                fail("%s needs a value", argv[i]);
            }
            if (is_out)
            {
                out = from_caller(start_folder, repo, argv[++i]);
            }
            else if (strcmp(argv[i], "-j") == 0)
            {
                jobs = argv[++i];
            }
            else
            {
                list_add(is_flag(argv[i]) ? &flags : &sources, argv[i]);
            }
        }
        if (out == NULL || sources.count == 0)
        {
            print_usage(stderr, platform);
            return 1;
        }
        build_objects(out, &sources, &flags, jobs);
        return 0;
    }
    if (strcmp(platform, "join") == 0)
    {
        const char *out = NULL;
        const char *source = NULL;
        list_t flags = {0};
        bool understood = true;
        for (int32_t i = 2; i < argc; i++)
        {
            if (strcmp(argv[i], "--out") == 0 && i + 1 < argc)
            {
                out = from_caller(start_folder, repo, argv[++i]);
            }
            else if (strncmp(argv[i], "-I", 2) == 0)
            {
                list_add(&flags, argv[i]);
            }
            else
            {
                understood &= source == NULL && argv[i][0] != '-';
                source = argv[i];
            }
        }
        if (!understood || out == NULL || source == NULL)
        {
            print_usage(stderr, platform);
            return 1;
        }
        join(out, source, &flags);
        return 0;
    }
    const char *cflags = getenv("CFLAGS");
    if (cflags != NULL)
    {
        // Compiler flags from the environment, before those given.
        char *words = format("%s", cflags);
        for (char *word = strtok(words, " \t\n"); word != NULL; word = strtok(NULL, " \t\n"))
        {
            list_add(&options.flags, word);
        }
        free(words);
    }
    // The configuration and the app in either order, before or among the flags.
    for (int32_t i = 2; i < argc; i++)
    {
        const char *argument = argv[i];
        const char *error = NULL;
        if (strcmp(argument, "-j") == 0)
        {
            if (i + 1 >= argc)
            {
                error = "-j needs a number";
            }
            else
            {
                options.jobs = argv[++i];
            }
        }
        else if (strncmp(argument, "-j", 2) == 0 && argument[2] != '\0')
        {
            options.jobs = argument + 2;
        }
        else if (strcmp(argument, "--trace") == 0)
        {
            options.trace = true;
        }
        else if (strcmp(argument, "--tracy") == 0)
        {
            if (i + 1 >= argc)
            {
                error = "--tracy needs the folder of a Tracy checkout";
            }
            else
            {
                options.tracy = from_caller(start_folder, repo, argv[++i]);
                char *client = format("%s/public/TracyClient.cpp", options.tracy);
                if (!is_file(client))
                {
                    error = format("no Tracy checkout in %s (no public/TracyClient.cpp)", argv[i]);
                }
                free(client);
            }
        }
        else if (strcmp(argument, "--run") == 0)
        {
            options.run = true;
        }
        else if (is_flag(argument))
        {
            list_add(&options.flags, argument);
        }
        else if (strcmp(argument, "debug") == 0 || strcmp(argument, "release") == 0)
        {
            if (options.configuration != NULL && strcmp(options.configuration, argument) != 0)
            {
                error = "debug or release, not both";
            }
            options.configuration = argument;
        }
        else if (options.app != NULL)
        {
            error = format("one app at a time, not %s and %s", options.app, argument);
        }
        else if (!is_app(argument))
        {
            error = format("not an app: %s (no apps/%s/app.c)", argument, argument);
        }
        else
        {
            options.app = argument;
        }
        if (error == NULL && options.trace && options.tracy != NULL)
        {
            error = "--trace or --tracy, not both";
        }
        if (error != NULL)
        {
            fprintf(stderr, "build: %s\n", error);
            print_usage(stderr, platform);
            return 1;
        }
    }
    options.configuration = options.configuration != NULL ? options.configuration : "release";
    options.debug = strcmp(options.configuration, "debug") == 0;
    options.app = options.app != NULL ? options.app : "demo";

    char *built = NULL;
#if defined(_WIN32)
    if (strcmp(platform, "windows") == 0)
    {
        built = build_windows(&options, build_dir);
    }
#else
    if (strcmp(platform, "macos") == 0)
    {
        built = build_macos(&options);
    }
    else if (strcmp(platform, "linux") == 0)
    {
        built = build_linux(&options);
    }
#endif
    else
    {
        fprintf(stderr, "build: not a platform: %s\n", platform);
        print_usage(stderr, NULL);
        return 1;
    }
    if (options.run)
    {
        start_app(built, start_folder);
    }
    return 0;
}
