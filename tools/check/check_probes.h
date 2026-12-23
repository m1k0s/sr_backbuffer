#ifndef CHECK_PROBES_H_
#define CHECK_PROBES_H_

#include <stdbool.h>

// Checks sr_backbuffer.h's probes (check_probes.c) in builds with SR_PROBES and SR_PROBE_HOOKS:
// false, saying why on stderr, if any goes wrong. It resets their counts.
bool check_probes(void);

// Checks, once everything is drawn, that the library's probes ran and nested on every thread.
bool check_probes_end(void);

#endif
