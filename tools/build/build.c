// The desktops' build program: builds an app in apps/ with the platform's own compiler, a
// number of compiles at a time, then links and packages it.
//
//   tools/build/bin/build macos|linux [debug|release] [app] [-j N] [compiler flags...]
//
// The platform scripts (platforms/<name>/build.sh) run it after tools/build/bootstrap.sh has
// compiled it; it rebuilds itself when this file is newer than it. Release is the default
// configuration and the test app (demo, whose executable is backbuffer) the default app. An
// app builds from its folder's .c and .cpp files (and .m on the Mac), the files its sources.txt
// names and the platform's own; it takes the flags in platforms/desktop/build_flags.txt, then the compiler
// flags given here, which may name a pixel format (SR_PIXEL_*) in place of SR_PIXEL_RGB565.
//
// Every build compiles every source and lets ccache skip the unchanged ones, where ccache is on
// PATH and SR_CCACHE isn't 0. Jobs: -j N, else SR_JOBS, else every core on a CI runner (CI
// set) and the cores less two elsewhere; on Apple silicon only the performance cores count. It
// prints each command on a CI runner, and otherwise only errors and its last line.
//
// The Mac: platforms/macos/build/<configuration>/<app>.app, signed with the hardened runtime
// and get-task-allow by SR_SIGN's identity ("Apple Development" by default, - for an ad hoc
// signature, none for none), and a .dSYM beside it in release. Needs only the Command Line
// Tools.
//
// Linux: platforms/linux/build/<configuration>/<app>, its resources/ copied beside it as
// <app>_resources. Builds with CC and CXX (cc and c++ by default), and takes CFLAGS before the
// flags given; clang takes the Mac's warnings, gcc -Wall -Wextra. Needs the X11 and MIT-SHM
// headers (libx11-dev, libxext-dev); with libxrender-dev the frame is scaled on the X server
// unless LINUX_XRENDER is 0, and with libxi-dev a trackpad's pinch is a zoom.
//
// It depends on nothing in the repository but the lists it reads, so that a change to the code
// it builds can't break it.
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _XOPEN_SOURCE 700
#endif

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif

extern char **environ;

// How the program compiles itself; tools/build/bootstrap.sh holds the same flags.
#define SELF_COMPILER "cc"
#define SELF_FLAGS "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror"

// At most this many compiles at once: Windows waits on at most 64 processes.
#define MAX_JOBS 64

// The oldest macOS the apps run on.
#define MACOS_MINIMUM "14.4"

static const char *usage =
    "usage: build <platform> [debug|release] [app] [-j N]\n"
    "             [compiler flags, e.g. -DTEST_NUKLEAR=1 ...]\n"
    "  platform: macos or linux\n";

// A growing list of strings, each owned by the list.
typedef struct
{
    char **items;
    int32_t count;
    int32_t capacity;
} list_t;

// A command and the file its output goes to (NULL: the program's own output).
typedef struct
{
    list_t args;
    char *log;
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

// The path's folder, as a new string.
static char *folder_of(const char *path)
{
    const char *slash = strrchr(path, '/');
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
        if (*c == '/' || *c == '\0')
        {
            char end = *c;
            *c = '\0';
            if (mkdir(partial, 0755) != 0 && errno != EEXIST)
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

static void write_file(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL || fputs(text, file) < 0 || fclose(file) != 0)
    {
        fail("can't write %s: %s", path, strerror(errno));
    }
}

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

// Adds the folder's files whose names end in the extension, in name order, as folder/name.
static void add_files(const char *folder, const char *extension, list_t *files)
{
    DIR *directory = opendir(folder);
    if (directory == NULL)
    {
        return;
    }
    list_t found = {0};
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL)
    {
        char *path = format("%s/%s", folder, entry->d_name);
        if (ends_with(entry->d_name, extension) && entry->d_name[0] != '.' && is_file(path))
        {
            list_add(&found, path);
        }
        free(path);
    }
    closedir(directory);
    if (found.count > 0)
    {
        qsort(found.items, (size_t)found.count, sizeof(char *), compare_strings);
    }
    list_add_all(files, &found);
}

// The program's full path on PATH, as a new string, or NULL.
static char *find_on_path(const char *name)
{
    const char *path = getenv("PATH");
    while (path != NULL && *path != '\0')
    {
        const char *end = strchr(path, ':');
        size_t length = end ? (size_t)(end - path) : strlen(path);
        char *candidate = format("%.*s/%s", (int)length, length ? path : ".", name);
        if (access(candidate, X_OK) == 0 && is_file(candidate))
        {
            return candidate;
        }
        free(candidate);
        path = end ? end + 1 : NULL;
    }
    return NULL;
}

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

// Prints a finished command's output and deletes it.
static void print_log(const char *log)
{
    FILE *file = fopen(log, "rb");
    if (file == NULL)
    {
        return;
    }
    char buffer[4096];
    size_t length;
    while ((length = fread(buffer, 1, sizeof(buffer), file)) > 0)
    {
        fwrite(buffer, 1, length, stderr);
    }
    fclose(file);
    remove(log);
}

static pid_t start(const command_t *command)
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
    pid_t child;
    char **args = command->args.items;
    int error = posix_spawnp(&child, args[0], &actions, NULL, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    if (error != 0)
    {
        fprintf(stderr, "build: can't run %s: %s\n", command->args.items[0], strerror(error));
        return -1;
    }
    return child;
}

// Runs the commands, at most jobs at a time, in the order given. After one fails it starts no
// more, and returns false once those running have finished.
static bool run_all(const command_t *commands, int32_t count, int32_t jobs)
{
    pid_t running[MAX_JOBS];
    int32_t running_index[MAX_JOBS];
    int32_t running_count = 0;
    int32_t next = 0;
    bool failed = false;
    while (running_count > 0 || (next < count && !failed))
    {
        while (running_count < jobs && next < count && !failed)
        {
            pid_t child = start(&commands[next]);
            if (child < 0)
            {
                failed = true;
                break;
            }
            running[running_count] = child;
            running_index[running_count] = next;
            running_count++;
            next++;
        }
        if (running_count == 0)
        {
            break;
        }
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
        for (int32_t i = 0; i < running_count; i++)
        {
            if (running[i] != child)
            {
                continue;
            }
            const command_t *command = &commands[running_index[i]];
            if (command->log != NULL)
            {
                print_log(command->log);
            }
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
            {
                if (!failed && !on_ci)
                {
                    // Locally the failed command isn't printed before it runs: name it.
                    fputs("build: failed: ", stderr);
                    fflush(stderr);
                    print_command(&command->args);
                }
                failed = true;
            }
            running_count--;
            running[i] = running[running_count];
            running_index[i] = running_index[running_count];
            break;
        }
    }
    return !failed;
}

// Runs one command, its output the program's own; exits if it fails.
static void run(const list_t *args)
{
    command_t command = {*args, NULL};
    if (!run_all(&command, 1, 1))
    {
        exit(1);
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
        cores = (int32_t)sysconf(_SC_NPROCESSORS_ONLN);
    }
    int32_t jobs = on_ci ? cores : cores - 2;
    return jobs < 1 ? 1 : jobs > MAX_JOBS ? MAX_JOBS : jobs;
}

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
    command_t command = {args, NULL};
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

// The compile flags every clang build takes: Xcode's warning settings as flags, beside -Wall
// and -Wextra. ObjC's apply to .m files alone; clang takes them for C as well.
static const char *const clang_warnings[] = {
    "-Wall", "-Wextra", "-Werror",
    "-Werror=return-type", "-Wdocumentation", "-Wunreachable-code", "-Wparentheses", "-Wswitch",
    "-Wunused-variable", "-Wunused-value", "-Wempty-body", "-Wuninitialized",
    "-Wconditional-uninitialized", "-Wconstant-conversion", "-Wint-conversion",
    "-Wbool-conversion", "-Wenum-conversion", "-Wnon-literal-null-conversion",
    "-Wshorten-64-to-32", "-Wpointer-sign", "-Winfinite-recursion", "-Wcomma",
    "-Wstrict-prototypes", "-Wunguarded-availability", "-Wdeprecated-declarations",
    "-Wno-missing-braces", "-Wno-trigraphs", "-Wno-unknown-pragmas", "-Wno-four-char-constants",
    "-Wno-newline-eof",
    // Objective-C
    "-Werror=deprecated-objc-isa-usage", "-Werror=objc-root-class", "-Wimplicit-retain-self",
    "-Wduplicate-method-match", "-Wobjc-literal-conversion", "-Wundeclared-selector",
    "-Wdeprecated-implementations", "-Wprotocol", "-Wblock-capture-autoreleasing",
    "-Wno-arc-repeated-use-of-weak", "-Wno-objc-interface-ivars", "-Wno-implicit-atomic-properties",
    NULL,
};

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

typedef struct
{
    bool debug;
    const char *configuration;
    const char *app;
    const char *jobs;
    list_t flags;
} options_t;

// How an app's sources compile: the command that starts each kind's (the compiler and its own
// flags), the flags every source takes, and where the objects go.
typedef struct
{
    list_t c;
    list_t cpp;
    list_t objc;
    list_t common;
    const char *objects_folder;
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
            setenv("CCACHE_BASEDIR", cwd, 1);
        }
    }
    return ccache;
}

// The flags every app takes on every platform, after the platform's own: the default pixel
// format unless the flags name one, the app's folder, the platform's sources folder, then
// build_flags.txt. The given flags follow them.
static void add_shared_flags(const options_t *options, const char *app_folder,
                             const char *platform_include, list_t *common)
{
    bool pixel_named = false;
    for (int32_t i = 0; i < options->flags.count; i++)
    {
        pixel_named |= strstr(options->flags.items[i], "SR_PIXEL_") != NULL;
    }
    if (!pixel_named)
    {
        list_add(common, "-DSR_PIXEL_RGB565");
    }
    char *app_include = format("-I%s", app_folder);
    list_add(common, app_include);
    free(app_include);
    list_add(common, platform_include);
    if (!read_lines("platforms/desktop/build_flags.txt", "", common))
    {
        fail("no platforms/desktop/build_flags.txt: run from a checkout");
    }
}

// Compiles the sources, jobs at a time, adding their objects to the list; exits if one fails.
// True if any of them is C++, which the link then needs.
static bool compile_all(const compile_t *compile, const list_t *sources, int32_t jobs,
                        list_t *objects)
{
    char *ccache = find_ccache();
    const char *objects_folder = compile->objects_folder;
    make_folders(objects_folder);
    command_t *compiles = allocate((size_t)sources->count * sizeof(command_t));
    bool any_cpp = false;
    for (int32_t i = 0; i < sources->count; i++)
    {
        const char *source = sources->items[i];
        if (!is_file(source))
        {
            fail("no such source: %s", source);
        }
        // Each object named by its source's path, so two sources of one name don't collide.
        char *object = format("%s/%s", objects_folder, source);
        for (char *c = object + strlen(objects_folder) + 1; *c != '\0'; c++)
        {
            *c = *c == '/' ? '_' : *c;
        }
        char *dot = strrchr(object, '.');
        strcpy(dot, ".o");
        list_add(objects, object);

        list_t args = {0};
        if (ccache != NULL)
        {
            list_add(&args, ccache);
        }
        if (ends_with(source, ".cpp"))
        {
            list_add_all(&args, &compile->cpp);
            any_cpp = true;
        }
        else if (ends_with(source, ".m"))
        {
            list_add_all(&args, &compile->objc);
        }
        else
        {
            list_add_all(&args, &compile->c);
        }
        list_add_all(&args, &compile->common);
        const char *const tail[] = {"-c", source, "-o", object, NULL};
        list_add_many(&args, tail);
        compiles[i].args = args;
        compiles[i].log = format("%s.log", object);
        free(object);
    }
    if (!run_all(compiles, sources->count, jobs))
    {
        exit(1);
    }
    free(ccache);
    return any_cpp;
}

static void build_macos(const options_t *options)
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
    add_shared_flags(options, app_folder, "-Iplatforms/macos/src", common);
    list_add_all(common, &options->flags);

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
    char *app_resources = format("%s/resources", app_folder);
    if (is_directory(app_resources))
    {
        char *bundle_resources = format("%s/resources", resources);
        const char *const copy_resources[] = {"cp", "-R", app_resources, bundle_resources, NULL};
        args.count = 0;
        list_add_many(&args, copy_resources);
        run(&args);
    }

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
    printf("built %s/%s\n", getcwd(cwd, sizeof(cwd)) ? cwd : ".", bundle);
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

static void build_linux(const options_t *options)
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
    add_shared_flags(options, app_folder, "-Iplatforms/linux/src", common);
    list_add_all(common, &options->flags);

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
    const char *const remove_resources[] = {"rm", "-rf", resources, NULL};
    args.count = 0;
    list_add_many(&args, remove_resources);
    run(&args);
    char *app_resources = format("%s/resources", app_folder);
    if (is_directory(app_resources))
    {
        const char *const copy_resources[] = {"cp", "-R", app_resources, resources, NULL};
        args.count = 0;
        list_add_many(&args, copy_resources);
        run(&args);
    }

    char cwd[PATH_MAX];
    printf("built %s/%s (RENDER: %s, pinch: %s)\n", getcwd(cwd, sizeof(cwd)) ? cwd : ".",
           executable,
           render ? "yes" : render_off ? "no, LINUX_XRENDER=0" : "no, install libxrender-dev",
           xinput ? "yes" : "no, install libxi-dev");
}

int main(int argc, char **argv)
{
    // The program is tools/build/bin/build in the checkout it builds.
    char self[PATH_MAX];
    if (realpath(argv[0], self) == NULL)
    {
        fail("can't find myself (%s): %s", argv[0], strerror(errno));
    }
    char *repo = folder_of(self);
    for (int32_t i = 0; i < 3; i++)
    {
        char *parent = folder_of(repo);
        free(repo);
        repo = parent;
    }
    rebuild_self(self, repo, argv);
    if (chdir(repo) != 0)
    {
        fail("can't enter %s: %s", repo, strerror(errno));
    }
    const char *ci = getenv("CI");
    on_ci = ci != NULL && *ci != '\0';

    options_t options = {false, "release", "demo", NULL, {0}};
    int32_t i = 1;
    if (i >= argc)
    {
        fputs(usage, stderr);
        return 1;
    }
    const char *platform = argv[i++];
    bool linux_build = strcmp(platform, "linux") == 0;
    const char *cflags = getenv("CFLAGS");
    if (linux_build && cflags != NULL)
    {
        // Linux's compiler flags from the environment, before those given.
        char *words = format("%s", cflags);
        for (char *word = strtok(words, " \t\n"); word != NULL; word = strtok(NULL, " \t\n"))
        {
            list_add(&options.flags, word);
        }
        free(words);
    }
    if (i < argc && (strcmp(argv[i], "debug") == 0 || strcmp(argv[i], "release") == 0))
    {
        options.configuration = argv[i++];
        options.debug = strcmp(options.configuration, "debug") == 0;
    }
    if (i < argc && argv[i][0] != '-')
    {
        options.app = argv[i++];
    }
    for (; i < argc; i++)
    {
        if (strcmp(argv[i], "-j") == 0)
        {
            if (i + 1 >= argc)
            {
                fprintf(stderr, "build: -j needs a number\n%s", usage);
                return 1;
            }
            options.jobs = argv[++i];
        }
        else if (strncmp(argv[i], "-j", 2) == 0 && argv[i][2] != '\0')
        {
            options.jobs = argv[i] + 2;
        }
        else if (argv[i][0] == '-')
        {
            list_add(&options.flags, argv[i]);
        }
        else
        {
            fprintf(stderr, "build: not a compiler flag: %s\n%s", argv[i], usage);
            return 1;
        }
    }
    char *app_folder = format("apps/%s", options.app);
    if (strchr(options.app, '/') != NULL || !is_directory(app_folder))
    {
        fprintf(stderr, "build: no app in apps/%s\n%s", options.app, usage);
        return 1;
    }

    if (strcmp(platform, "macos") == 0)
    {
        build_macos(&options);
    }
    else if (linux_build)
    {
        build_linux(&options);
    }
    else
    {
        fprintf(stderr, "build: not a platform: %s\n%s", platform, usage);
        return 1;
    }
    return 0;
}
