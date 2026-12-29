// The library that IL2CPP compiles into an iOS, Android or Web player that is a Development Build: with
// asserts, which are exceptions in C#. sr_unity.c is the others'.
#undef NDEBUG
#if defined(__has_include) && __has_include("sr_unity_source.h")
#include "sr_unity_source.h"
#else
// It isn't built, which the first call from C# says. A game that has none builds all the same.
const void* sr_unity_library(void);
const void* sr_unity_library(void) { return (void*)0; }
#endif
