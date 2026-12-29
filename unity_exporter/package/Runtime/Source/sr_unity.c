// The library that IL2CPP compiles into an iOS, Android or Web player: without asserts, for all but a
// Development Build, which has sr_unity_development.c in its place (Editor/PlayerLibraries.cs).
// sr_unity_source.h is the whole of it, which unity_exporter/native/build.sh makes.
#undef NDEBUG
#define NDEBUG 1
#if defined(__has_include) && __has_include("sr_unity_source.h")
#include "sr_unity_source.h"
#else
// It isn't built, which the first call from C# says. A game that has none builds all the same.
const void* sr_unity_library(void);
const void* sr_unity_library(void) { return (void*)0; }
#endif
