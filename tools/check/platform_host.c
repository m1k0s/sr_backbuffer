// The platform hooks the check driver needs (see platform.h) beyond what
// platforms/posix/platform_posix.c (the clock and the thread pool) provides: log lines on
// stdout when CHECK_LOG is set.
#include <stdio.h>
#include <stdlib.h>
#include "platform.h"

void platform_log(const char* text)
{
    if (getenv("CHECK_LOG") != NULL)
    {
        fputs(text, stdout);
    }
}
