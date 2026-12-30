// sr_unity.c in SR_PIXEL_RGB565, for a project that has it among its scripting define symbols
// (Editor/PlayerLibraries.cs).
#undef NDEBUG
#define NDEBUG 1
#define SR_PIXEL_RGB565
#if defined(__has_include) && __has_include("sr_unity_source.h")
#include "sr_unity_source.h"
#else
// It isn't built, which the first call from C# says. A game that has none builds all the same.
const void* sr_unity_library(void);
const void* sr_unity_library(void) { return (void*)0; }
#endif
