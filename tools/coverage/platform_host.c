// The platform hooks the coverage driver needs (see platform.h) beyond what
// platforms/posix/platform_posix.c (the clock and the thread pool) provides: log lines on
// stdout when COVERAGE_LOG is set.
#include <stdio.h>
#include <stdlib.h>
#include "platform.h"

void platform_log(const char* text)
{
    if (getenv("COVERAGE_LOG") != NULL)
    {
        fputs(text, stdout);
    }
}
