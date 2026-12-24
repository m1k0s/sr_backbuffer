// Sends the probes (SR_PROBE_BEGIN) and the default allocator's blocks to Tracy, a profiler that
// shows them on a timeline, in builds with build.sh's --tracy (DESKTOP_TRACY). The build program
// compiles Tracy's client from the checkout given, with TRACY_ON_DEMAND: it records only while a
// viewer is connected.
//
//     git clone https://github.com/wolfpld/tracy ../tracy
//     platforms/macos/run.sh --tracy ../tracy
//
// docs/live_profiling.md is the whole guide.
//
// The viewer (tracy-profiler) and the command line's tracy-capture must speak the client's
// version of the protocol: build them with CMake from the same checkout (its profiler/ and
// capture/ folders), or check out the tag of the release that a prebuilt one came from. The
// viewer lists the apps running on this machine and the local network, as the client announces
// itself there and takes a connection from any machine that reaches it: add
// -DTRACY_ONLY_LOCALHOST to keep it to this one. A flag that names a TRACY_ switch reaches the
// client too. TRACY_PORT in the app's environment sets its port.
//
// An app that exits as it starts, on Windows without a word, may be in a virtual machine whose
// processor has no invariant TSC, which Tracy insists on: build with -DTRACY_TIMER_QPC there.
#include "platform_desktop.h"

#if DESKTOP_TRACY

#include <stdio.h>
#include <string.h>
#include <tracy/TracyC.h>

// Tracy reads a zone's location by its address, for as long as the program runs: each probe's,
// by its index, filled in by the first run of it.
static struct ___tracy_source_location_data locations[SR_PROBES_MAX];

enum { LOCATION_EMPTY, LOCATION_FILLING, LOCATION_READY };
static uint32_t location_states[SR_PROBES_MAX];

// The probe's location, or NULL if it has none: one past SR_PROBES_MAX, or one that another
// thread is filling in now.
static const struct ___tracy_source_location_data* find_location(const sr_probe_t* probe)
{
    if (probe->index >= SR_PROBES_MAX) { return NULL; }
    uint32_t* state = &location_states[probe->index];
    struct ___tracy_source_location_data* location = &locations[probe->index];
    uint32_t seen = __atomic_load_n(state, __ATOMIC_ACQUIRE);
    if (seen == LOCATION_EMPTY && __atomic_compare_exchange_n(state, &seen, LOCATION_FILLING, false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE))
    {
        location->name = probe->name;
        location->function = probe->function;
        location->file = probe->file;
        location->line = probe->line;
        __atomic_store_n(state, LOCATION_READY, __ATOMIC_RELEASE);
        return location;
    }
    return seen == LOCATION_READY ? location : NULL;
}

// The run's hook keeps Tracy's context for the zone.
typedef char context_fits_hook[sizeof(TracyCZoneCtx) <= sizeof(((sr_probe_scope_t*)0)->hook) ? 1 : -1];

void sr_probe_hook_begin(sr_probe_scope_t* scope)
{
    const sr_probe_t* probe = scope->probe;
    const struct ___tracy_source_location_data* location = find_location(probe);
    TracyCZoneCtx context;
    memset(&context, 0, sizeof(context));
    if (location != NULL)
    {
        context = ___tracy_emit_zone_begin(location, 1);
    }
    else if (TracyCIsConnected)
    {
        // Slower: a copy of the location, which Tracy frees.
        const uint64_t copy = ___tracy_alloc_srcloc_name(probe->line, probe->file, strlen(probe->file), probe->function, strlen(probe->function), probe->name, strlen(probe->name), 0);
        context = ___tracy_emit_zone_begin_alloc(copy, 1);
    }
    memcpy(scope->hook, &context, sizeof(context));
}

void sr_probe_hook_end(sr_probe_scope_t* scope)
{
    TracyCZoneCtx context;
    memcpy(&context, scope->hook, sizeof(context));
    ___tracy_emit_zone_end(context);
}

void desktop_profiler_frame(void)
{
    // Tracy hears only of the blocks allocated while it is connected: this has them all.
    static const char plot[] = "allocated";
    static bool configured = false;
    if (!configured)
    {
        TracyCPlotConfig(plot, TracyPlotFormatMemory, 1, 1, 0);
        configured = true;
    }
    const sr_allocator_t allocator = desktop_allocator();
    sr_allocator_usage_t usage;
    if (sr_allocator_usage(&allocator, &usage)) { TracyCPlotI(plot, (int64_t)usage.used); }
    TracyCFrameMark;
}

void desktop_profiler_allocated(const void* block, size_t size)
{
    TracyCAlloc(block, size);
}

void desktop_profiler_freed(const void* block, size_t size)
{
    SR_UNUSED(size);
    TracyCFree(block);
}

void desktop_profiler_thread(uint32_t thread)
{
    char name[24] = "app";
    if (thread != 0) { snprintf(name, sizeof(name), "worker %u", (unsigned)thread); }
    TracyCSetThreadName(name);
}

#endif
