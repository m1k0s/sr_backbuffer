#ifndef CHECK_PROBES_H_
#define CHECK_PROBES_H_

#include <stdbool.h>

// Checks sr_backbuffer.h's probes (check_probes.c) in builds with SR_PROBES and SR_PROBE_HOOKS:
// false, saying why on stderr, if any goes wrong. It resets their counts.
bool check_probes(void);

// Checks that the scenes and the Nuklear demo ran the library's probes: once they are drawn, and
// before the perf suite, which resets the counts.
bool check_probes_ran(void);

// Checks, once everything is drawn, the perf suite too, that the probes' runs nested and ended on
// every thread.
bool check_probes_end(void);

#endif
