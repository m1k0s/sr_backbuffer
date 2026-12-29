// <assert.h> for the libraries that Unity loads, and them alone: build.sh puts this folder ahead of
// the system's headers. A failed assert would close Unity with the project open, so here it jumps
// back to the function that Unity called, which returns what failed: sr_view.c and sr_unity.c each
// have a sr_unity_assert_failed(). With NDEBUG, as in what a released game ships, asserts are left out.
#include <stdint.h>

void sr_unity_assert_failed(const char* expression, const char* file, int32_t line) __attribute__((noreturn));

#undef assert
#if defined(NDEBUG)
#define assert(expression) ((void)0)
#else
#define assert(expression) ((expression) ? (void)0 : sr_unity_assert_failed(#expression, __FILE__, __LINE__))
#endif
