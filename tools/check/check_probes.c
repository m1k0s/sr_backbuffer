// The checks of sr_backbuffer.h's probes, in builds with SR_PROBES and SR_PROBE_HOOKS (the probes
// configuration). The hooks are defined here: they check, for every run of every probe while the
// driver draws its scenes, that runs nest on their thread and that a run's hook keeps what it was
// given.
#include <stdio.h>
#include <string.h>
#include "platform.h"
#include "sr_backbuffer.h"
#include "check_probes.h"

#if SR_PROBES && SR_PROBE_HOOKS

#if defined(_MSC_VER)
#define THREAD_LOCAL __declspec(thread)
#else
#define THREAD_LOCAL __thread
#endif

#define DEPTH_MAX 32

// The runs under way on this thread, outermost first.
static THREAD_LOCAL const sr_probe_scope_t* open_runs[DEPTH_MAX];
static THREAD_LOCAL uint32_t depth;

// Over all threads.
static uint32_t begun;
static uint32_t ended;
static uint32_t errors;

static void error(const char* what, const sr_probe_t* probe)
{
    // The first few say enough.
    if (SR_ATOMIC_INCREMENT32(&errors) <= 10) { fprintf(stderr, "probes: %s: %s (%s:%u)\n", what, probe->name, probe->file, (unsigned)probe->line); }
}

void sr_probe_hook_begin(sr_probe_scope_t* scope)
{
    SR_ATOMIC_INCREMENT32(&begun);
    if (scope->probe->index == UINT32_MAX) { error("no index at its begin", scope->probe); }
    if (scope->hook[0] != 0 || scope->hook[1] != 0) { error("its hook didn't start as zeros", scope->probe); }
    if (depth < DEPTH_MAX) { open_runs[depth] = scope; }
    else { error("nested too deep", scope->probe); }
    ++depth;
    scope->hook[0] = depth;
    scope->hook[1] = (uint64_t)(uintptr_t)scope->probe;
}

void sr_probe_hook_end(sr_probe_scope_t* scope)
{
    SR_ATOMIC_INCREMENT32(&ended);
    if (scope->hook[0] != depth || scope->hook[1] != (uint64_t)(uintptr_t)scope->probe) { error("its hook lost what it was given", scope->probe); }
    if (depth == 0 || (depth <= DEPTH_MAX && open_runs[depth - 1] != scope)) { error("ended out of order", scope->probe); }
    if (depth > 0) { --depth; }
}

static const sr_probe_t* find(const char* name)
{
    const sr_probe_t* probe;
    for (uint32_t i = 0; (probe = sr_probe(i)) != NULL; ++i)
    {
        if (probe->index != i) { error("listed at another index", probe); }
        if (strcmp(probe->name, name) == 0) { return probe; }
    }
    return NULL;
}

static bool expect_calls(const char* name, uint32_t calls)
{
    const sr_probe_t* probe = find(name);
    const uint32_t counted = probe != NULL ? probe->calls : 0;
    if (counted == calls) { return true; }
    fprintf(stderr, "probes: %s counted %u calls, not %u\n", name, (unsigned)counted, (unsigned)calls);
    return false;
}

static uint32_t leave_early(uint32_t way)
{
    SR_PROBE_BEGIN(check_outer);
    for (uint32_t i = 0; i < 2; ++i)
    {
        SR_PROBE_BEGIN(check_inner);
        if (way == 0) { return i; }
        if (way == 1) { break; }
        if (way == 2) { continue; }
        SR_PROBE_END(check_inner);
    }
    SR_PROBE_END(check_outer);
    return way;
}

static void count_job(void* data, uint32_t index)
{
    SR_UNUSED(data);
    SR_UNUSED(index);
    SR_PROBE_BEGIN(check_shared);
    SR_PROBE_END(check_shared);
}

bool check_probes(void)
{
    bool ok = true;

    // By a return (1 inner run), a break (1), continues (2) and not at all (2).
    for (uint32_t way = 0; way < 4; ++way) { leave_early(way); }
    ok = expect_calls("check_outer", 4) && ok;
    ok = expect_calls("check_inner", 6) && ok;

    // One probe on every thread at once, from its first run on.
    const uint32_t runs = 200000;
    platform_run_parallel(&count_job, NULL, runs);
    ok = expect_calls("check_shared", runs) && ok;

    // Ticks past 32 bits: three runs of 0xf0000000 ticks and a few more each.
    static sr_probe_t probe = { "check_carry", __func__, __FILE__, __LINE__, UINT32_MAX, 0, 0, 0, 0, 0 };
    for (uint32_t i = 0; i < 3; ++i)
    {
        sr_probe_scope_t scope;
        sr_probe_begin(&scope, &probe);
        scope.start -= 0xf0000000u;
        sr_probe_end(&scope);
    }
    const sr_probe_t* carry = find("check_carry");
    if (carry == NULL || carry->ticks < 3 * (uint64_t)0xf0000000u || carry->ticks > 4 * (uint64_t)0xf0000000u)
    {
        fprintf(stderr, "probes: ticks past 32 bits counted wrong\n");
        ok = false;
    }

    sr_probes_reset();
    ok = expect_calls("check_shared", 0) && ok;
    if (probe.ticks != 0 || find("check_carry")->ticks != 0)
    {
        fprintf(stderr, "probes: ticks not reset\n");
        ok = false;
    }
    return ok;
}

bool check_probes_ran(void)
{
    // What the scenes and the Nuklear demo run on every platform.
    static const char* const names[] =
    {
        "present", "send", "band_draw", "band_send", "pool_work", "prepare_meshes", "prepare_mesh_job", "transform_mesh_job",
        "sort_triangles", "draw_triangles", "draw_band_job", "world_advance", "world_draw", "nk_render",
    };
    bool ok = true;
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i)
    {
        const sr_probe_t* probe = find(names[i]);
        if (probe == NULL || probe->calls == 0)
        {
            fprintf(stderr, "probes: %s never ran\n", names[i]);
            ok = false;
        }
    }
    return ok;
}

bool check_probes_end(void)
{
    bool ok = true;
    if (depth != 0 || begun != ended)
    {
        fprintf(stderr, "probes: %u runs began and %u ended\n", (unsigned)begun, (unsigned)ended);
        ok = false;
    }
    return ok && errors == 0;
}

#else

bool check_probes(void) { return true; }
bool check_probes_ran(void) { return true; }
bool check_probes_end(void) { return true; }

#endif
