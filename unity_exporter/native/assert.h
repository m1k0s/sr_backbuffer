// <assert.h> for the live view's library alone: build.sh puts this folder ahead of the system's
// headers. A failed assert would close Unity with the project open, so here it jumps back to the
// function of sr_view.c that Unity called, which returns what failed.
#include <stdint.h>

void sr_view_assert_failed(const char* expression, const char* file, int32_t line) __attribute__((noreturn));

#undef assert
#define assert(expression) ((expression) ? (void)0 : sr_view_assert_failed(#expression, __FILE__, __LINE__))
