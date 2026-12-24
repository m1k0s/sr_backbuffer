// Records the probes (SR_PROBE_BEGIN) and the default allocator's blocks for a few seconds, and
// writes them as a timeline that https://ui.perfetto.dev opens, in builds with build.sh's --trace
// (DESKTOP_TRACE); desktop_trace in platform_desktop.h has the options. docs/profiling.md is the
// guide, and tools/board.py's write_trace makes the same file of a board's recording: keep the
// tracks, counters and event fields of the two the same.
//
// Each thread of the pool, and the app's, writes its events to a buffer of its own, so nothing is
// locked. A recording starts and ends at the end of a frame (desktop_profiler_frame), when the
// workers are idle and no probe runs on them: the pool's semaphores order what the app's thread
// changes then with what the workers read later. Threads that aren't the pool's, such as the
// Windows presenter, record nothing.
#include "platform_desktop.h"

#include <string.h>

#if DESKTOP_TRACE

#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

// The most events a thread records, two for each run of a probe and one for each block allocated
// or freed: 16 bytes each.
#ifndef TRACE_EVENTS
#define TRACE_EVENTS 65536
#endif

#define TRACE_AFTER_MS 2000             // --trace-after's default
#define TRACE_LENGTH_MS 2000            // --trace-seconds'
#define TRACE_NO_THREAD UINT32_MAX

typedef struct
{
    uint64_t ns;                        // since the recording started
    uint64_t what;                      // the probe's index, or a block's bytes with TRACE_BLOCK
} trace_event_t;

#define TRACE_END ((uint64_t)1 << 63)   // the probe's run ended, or the block was freed
#define TRACE_BLOCK ((uint64_t)1 << 62)

// A thread's events, which only the thread itself writes while recording.
typedef struct
{
    trace_event_t* events;              // TRACE_EVENTS of them
    uint32_t count;
    uint32_t frames_count;              // of those, the ones in whole frames
    uint32_t open;                      // recorded runs that haven't ended
    uint32_t next_block;                // trace_write_counters' place
} trace_thread_t;

static struct
{
    const char* path;                   // NULL without --trace, and once the file is written
    FILE* file;
    trace_thread_t* threads;
    uint32_t threads_count;
    bool quits;                         // once written: no script, snapshot or recording to end first
    bool counting;                      // first_us is set
    bool recording;                     // changes only between frames, when the workers are idle
    uint32_t full;                      // not 0 once an event found no room: no more begin
    uint32_t frames;                    // whole ones recorded
    uint32_t after_ms;
    uint32_t length_ms;
    uint64_t first_us;                  // the app's clock (platform_micros64) at the end of the first frame
    uint64_t start_us;                  // and as the recording started
    uint64_t start_ns;                  // desktop_clock_ns then
    uint64_t allocated;                 // the default allocator's bytes then
} trace;

// The calling thread's index in trace.threads.
static __thread uint32_t trace_thread = TRACE_NO_THREAD;

// The calling thread, if there is room for this many events and for the ends of the runs that
// are open on it; otherwise NULL.
static trace_thread_t* trace_room(uint32_t events)
{
    if (!trace.recording || trace_thread >= trace.threads_count || __atomic_load_n(&trace.full, __ATOMIC_RELAXED) != 0) { return NULL; }
    trace_thread_t* thread = &trace.threads[trace_thread];
    if (thread->count + thread->open + events > TRACE_EVENTS)
    {
        __atomic_store_n(&trace.full, 1u, __ATOMIC_RELAXED);
        return NULL;
    }
    return thread;
}

void sr_probe_hook_begin(sr_probe_scope_t* scope)
{
    const uint32_t probe = scope->probe->index;
    if (probe >= SR_PROBES_MAX) { return; }
    trace_thread_t* thread = trace_room(2);
    if (thread == NULL) { return; }
    scope->hook[0] = 1;
    ++thread->open;
    trace_event_t* event = &thread->events[thread->count++];
    event->what = probe;
    event->ns = desktop_clock_ns() - trace.start_ns;
}

void sr_probe_hook_end(sr_probe_scope_t* scope)
{
    if (scope->hook[0] == 0) { return; }
    const uint64_t ns = desktop_clock_ns();
    trace_thread_t* thread = &trace.threads[trace_thread];
    --thread->open;
    trace_event_t* event = &thread->events[thread->count++];
    event->what = scope->probe->index | TRACE_END;
    event->ns = ns - trace.start_ns;
}

static void trace_block(size_t size, uint64_t flags)
{
    trace_thread_t* thread = trace_room(1);
    if (thread == NULL) { return; }
    trace_event_t* event = &thread->events[thread->count++];
    event->what = (uint64_t)size | TRACE_BLOCK | flags;
    event->ns = desktop_clock_ns() - trace.start_ns;
}

void desktop_profiler_allocated(const void* block, size_t size)
{
    SR_UNUSED(block);
    trace_block(size, 0);
}

void desktop_profiler_freed(const void* block, size_t size)
{
    SR_UNUSED(block);
    trace_block(size, TRACE_END);
}

void desktop_profiler_thread(uint32_t thread)
{
    trace_thread = thread;
}

// A string in the file, in quotes: a path on Windows has backslashes.
static void trace_write_string(const char* text)
{
    fputc('"', trace.file);
    for (const char* c = text; *c != '\0'; ++c)
    {
        if (*c == '"' || *c == '\\') { fputc('\\', trace.file); }
        fputc((uint8_t)*c < 0x20 ? ' ' : *c, trace.file);
    }
    fputc('"', trace.file);
}

// The fields every event has, its time in microseconds, after its phase and name.
static void trace_write_place(uint32_t thread, uint64_t ns)
{
    fprintf(trace.file, ", \"pid\": 1, \"tid\": %u, \"ts\": %" PRIu64 ".%03u", (unsigned)thread, ns / 1000u, (unsigned)(ns % 1000u));
}

// A thread's name, then its events. Workers that recorded nothing are left out.
static void trace_write_thread(uint32_t index)
{
    const trace_thread_t* thread = &trace.threads[index];
    if (index != 0 && thread->frames_count == 0) { return; }
    char name[24] = "app";
    if (index != 0) { snprintf(name, sizeof(name), "worker %u", (unsigned)index); }
    // The app's is the file's first event: every other starts with a comma.
    fprintf(trace.file, "%s{\"ph\": \"M\", \"name\": \"thread_name\", \"pid\": 1, \"tid\": %u, \"args\": {\"name\": \"%s\"}}", index != 0 ? ",\n" : "", (unsigned)index, name);
    for (uint32_t i = 0; i < thread->frames_count; ++i)
    {
        const trace_event_t* event = &thread->events[i];
        const bool ends = (event->what & TRACE_END) != 0;
        if ((event->what & TRACE_BLOCK) != 0)
        {
            fprintf(trace.file, ",\n{\"ph\": \"i\", \"s\": \"t\", \"name\": \"%s\"", ends ? "free" : "allocate");
            trace_write_place(index, event->ns);
            fprintf(trace.file, ", \"args\": {\"bytes\": %" PRIu64 "}}", event->what & ~(TRACE_BLOCK | TRACE_END));
            continue;
        }
        const sr_probe_t* probe = sr_probe((uint32_t)(event->what & ~TRACE_END));
        fprintf(trace.file, ",\n{\"ph\": \"%s\", \"name\": \"%s\"", ends ? "E" : "B", probe->name);
        trace_write_place(index, event->ns);
        if (!ends)
        {
            // Perfetto shows args; loc is where Tracy's importer reads the source line.
            char line[16];
            snprintf(line, sizeof(line), ":%u", (unsigned)probe->line);
            char file[DESKTOP_PATH_SIZE + sizeof(line)];
            snprintf(file, sizeof(file), "%.*s%s", DESKTOP_PATH_SIZE - 1, probe->file, line);
            fputs(", \"loc\": ", trace.file);
            trace_write_string(file);
            fprintf(trace.file, ", \"args\": {\"function\": \"%s\", \"file\": ", probe->function);
            trace_write_string(file);
            fputc('}', trace.file);
        }
        fputc('}', trace.file);
    }
}

// The bytes allocated, and their change since the start, as a few KB don't show on a graph of the
// total. Tracy's importer shows a name in _bytes as a size.
static void trace_write_counter(uint64_t ns, int64_t change)
{
    fputs(",\n{\"ph\": \"C\", \"name\": \"allocated\"", trace.file);
    trace_write_place(0, ns);
    fprintf(trace.file, ", \"args\": {\"allocated_bytes\": %" PRId64 "}},\n{\"ph\": \"C\", \"name\": \"allocated_change\"", (int64_t)trace.allocated + change);
    trace_write_place(0, ns);
    fprintf(trace.file, ", \"args\": {\"allocated_change_bytes\": %" PRId64 "}}", change);
}

// The counters after each block of every thread's, in the order they happened. Returns how many
// blocks were allocated and freed.
static void trace_write_counters(uint32_t* allocated, uint32_t* freed)
{
    int64_t change = 0;
    trace_write_counter(0, change);
    for (;;)
    {
        // The earliest of the threads' next blocks.
        trace_thread_t* first = NULL;
        for (uint32_t i = 0; i < trace.threads_count; ++i)
        {
            trace_thread_t* thread = &trace.threads[i];
            while (thread->next_block < thread->frames_count && (thread->events[thread->next_block].what & TRACE_BLOCK) == 0) { ++thread->next_block; }
            if (thread->next_block == thread->frames_count) { continue; }
            if (first == NULL || thread->events[thread->next_block].ns < first->events[first->next_block].ns) { first = thread; }
        }
        if (first == NULL) { return; }
        const trace_event_t* event = &first->events[first->next_block++];
        const int64_t size = (int64_t)(event->what & ~(TRACE_BLOCK | TRACE_END));
        const bool ends = (event->what & TRACE_END) != 0;
        change += ends ? -size : size;
        ++*(ends ? freed : allocated);
        trace_write_counter(event->ns, change);
    }
}

// Ends the recording, between two frames: writes the file and says what is in it.
static void trace_end(void)
{
    const uint64_t ns = desktop_clock_ns() - trace.start_ns;
    trace.recording = false;
    uint32_t events = 0;
    uint32_t threads = 0;
    fputs("{\"displayTimeUnit\": \"ns\", \"traceEvents\": [\n", trace.file);
    for (uint32_t i = 0; i < trace.threads_count; ++i)
    {
        trace_thread_t* thread = &trace.threads[i];
        // No whole frame: what there is of the first.
        if (trace.frames == 0) { thread->frames_count = thread->count; }
        events += thread->frames_count;
        threads += thread->frames_count != 0;
        trace_write_thread(i);
    }
    uint32_t allocated = 0;
    uint32_t freed = 0;
    trace_write_counters(&allocated, &freed);
    fputs("\n]}\n", trace.file);
    const bool failed = ferror(trace.file) != 0;
    const bool closed = fclose(trace.file) == 0;
    char line[DESKTOP_PATH_SIZE + 256];
    if (failed || !closed)
    {
        snprintf(line, sizeof(line), "trace: couldn't write %s\n", trace.path);
    }
    else
    {
        char frames[80] = "part of a frame, too long for TRACE_EVENTS,";
        if (trace.frames != 0) { snprintf(frames, sizeof(frames), "%u frames", (unsigned)trace.frames); }
        snprintf(line, sizeof(line), "trace: wrote %s, %s in %u.%02u s, %u events on %u threads, %u blocks allocated and %u freed%s\n", trace.path, frames,
                 (unsigned)(ns / 1000000000u), (unsigned)(ns % 1000000000u / 10000000u), (unsigned)events, (unsigned)threads, (unsigned)allocated, (unsigned)freed,
                 trace.full != 0 && trace.frames != 0 ? "; it stopped as a thread's TRACE_EVENTS were full" : "");
    }
    platform_log(line);
    for (uint32_t i = 0; i < trace.threads_count; ++i) { free(trace.threads[i].events); }
    free(trace.threads);
    trace.threads = NULL;
    trace.threads_count = 0;
    trace.path = NULL;
    if (trace.quits) { platform_quit(); }
}

// Gives up before a recording: closes the file, which has nothing in it, and removes it.
static void trace_give_up(const char* why)
{
    platform_log(why);
    fclose(trace.file);
    remove(trace.path);
    trace.path = NULL;
}

// Starts the recording, between two frames.
static void trace_start(void)
{
    // This starts the pool, whose threads then have their indices. Its memory isn't the default
    // allocator's, whose blocks are the app's.
    trace.threads_count = platform_thread_count();
    trace.threads = (trace_thread_t*)calloc(trace.threads_count, sizeof(trace_thread_t));
    bool made = trace.threads != NULL;
    for (uint32_t i = 0; made && i < trace.threads_count; ++i)
    {
        trace.threads[i].events = (trace_event_t*)malloc(TRACE_EVENTS * sizeof(trace_event_t));
        made = trace.threads[i].events != NULL;
    }
    if (!made)
    {
        for (uint32_t i = 0; trace.threads != NULL && i < trace.threads_count; ++i) { free(trace.threads[i].events); }
        free(trace.threads);
        trace.threads = NULL;
        trace.threads_count = 0;
        trace_give_up("trace: no memory for TRACE_EVENTS\n");
        platform_quit();
        return;
    }
    const sr_allocator_t allocator = desktop_allocator();
    sr_allocator_usage_t usage;
    if (sr_allocator_usage(&allocator, &usage)) { trace.allocated = usage.used; }
    trace.start_us = platform_micros64();
    trace.start_ns = desktop_clock_ns();
    trace.recording = true;
}

void desktop_profiler_frame(void)
{
    if (trace.path == NULL) { return; }
    const uint64_t now_us = platform_micros64();
    if (trace.recording)
    {
        const bool full = trace.full != 0;
        if (!full)
        {
            ++trace.frames;
            for (uint32_t i = 0; i < trace.threads_count; ++i) { trace.threads[i].frames_count = trace.threads[i].count; }
        }
        if (full || now_us - trace.start_us >= (uint64_t)trace.length_ms * 1000u) { trace_end(); }
        return;
    }
    if (!trace.counting)
    {
        trace.first_us = now_us;
        trace.counting = true;
    }
    if (now_us - trace.first_us >= (uint64_t)trace.after_ms * 1000u) { trace_start(); }
}

void desktop_loop_end(void)
{
    if (trace.path == NULL) { return; }
    trace.quits = false;
    if (trace.recording && (trace.frames != 0 || trace.full != 0))
    {
        trace_end();
    }
    else
    {
        trace.recording = false;
        trace_give_up("trace: the app quit before a frame was recorded: use a smaller --trace-after\n");
    }
}

// Seconds from the command line in milliseconds, with up to three decimals and a million at most:
// false if the text isn't that.
static bool trace_option_ms(const char* text, uint32_t* ms)
{
    uint32_t whole = 0;
    const char* c = text;
    for (; *c >= '0' && *c <= '9' && whole <= 1000000u; ++c) { whole = whole * 10 + (uint32_t)(*c - '0'); }
    if (c == text || whole > 1000000u) { return false; }
    uint32_t decimals = 0;
    if (*c == '.')
    {
        ++c;
        for (uint32_t scale = 100; scale != 0 && *c >= '0' && *c <= '9'; ++c, scale /= 10) { decimals += (uint32_t)(*c - '0') * scale; }
    }
    *ms = whole * 1000u + decimals;
    return *c == '\0';
}

void desktop_trace(int argc, const char* const argv[])
{
    const char* path = NULL;
    const char* wrong = NULL;
    trace.quits = true;
    trace.after_ms = TRACE_AFTER_MS;
    trace.length_ms = TRACE_LENGTH_MS;
    for (int32_t i = 1; i < (int32_t)argc; ++i)
    {
        const char* value = i + 1 < (int32_t)argc ? argv[i + 1] : "";
        if (strcmp(argv[i], "--trace") == 0)
        {
            path = value;
            ++i;
        }
        else if (strcmp(argv[i], "--trace-after") == 0)
        {
            if (!trace_option_ms(value, &trace.after_ms)) { wrong = "trace: --trace-after needs a number of seconds\n"; }
            ++i;
        }
        else if (strcmp(argv[i], "--trace-seconds") == 0)
        {
            if (!trace_option_ms(value, &trace.length_ms) || trace.length_ms == 0) { wrong = "trace: --trace-seconds needs a number of seconds above 0\n"; }
            ++i;
        }
        else if (strcmp(argv[i], "--script") == 0 || strcmp(argv[i], "--snap") == 0 || strcmp(argv[i], "--record") == 0)
        {
            // These quit the app themselves (desktop_snapshot).
            trace.quits = false;
            ++i;
        }
    }
    if (path == NULL && wrong == NULL) { return; }
    if (wrong == NULL && (path == NULL || path[0] == '\0')) { wrong = "trace: --trace needs a file name\n"; }
    if (wrong == NULL)
    {
        // Now rather than once recorded, so that a path that can't be written is known at once.
        trace.file = fopen(path, "wb");
        if (trace.file == NULL) { wrong = "trace: couldn't open the file\n"; }
    }
    if (wrong != NULL)
    {
        platform_log(wrong);
        platform_quit();
        return;
    }
    trace.path = path;
}

#else

// The option is read whatever the build, so that one built without the recorder says so and quits
// rather than run on for a script waiting for its file.
void desktop_trace(int argc, const char* const argv[])
{
    for (int32_t i = 1; i < (int32_t)argc; ++i)
    {
        if (strcmp(argv[i], "--trace") != 0) { continue; }
        platform_log("trace: --trace needs a build with build.sh's --trace\n");
        platform_quit();
        return;
    }
}

void desktop_loop_end(void) {}

#endif
