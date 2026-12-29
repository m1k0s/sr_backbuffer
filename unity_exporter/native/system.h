// What sr_view.c and sr_unity.c, the libraries that Unity loads, need of each system's compiler.
#ifndef SR_UNITY_SYSTEM_H_
#define SR_UNITY_SYSTEM_H_

#include <setjmp.h>

// Before a function that C# finds by its name. The libraries are built with the others hidden.
#if defined(_WIN32)
#define SR_UNITY_EXPORT __declspec(dllexport)
#else
#define SR_UNITY_EXPORT __attribute__((visibility("default")))
#endif

// Jumps back to a _setjmp(). POSIX's longjmp() may set the signal mask too, which _setjmp() doesn't keep.
#if defined(_WIN32)
#define SR_UNITY_JUMP(to) longjmp(to, 1)
#else
#define SR_UNITY_JUMP(to) _longjmp(to, 1)
#endif

// The file's name in a __FILE__, whose folders clang-cl may end with a backslash.
static inline const char* sr_unity_file_name(const char* path)
{
    const char* name = path;
    for (; *path != '\0'; ++path) { if (*path == '/' || *path == '\\') { name = path + 1; } }
    return name;
}

#endif // SR_UNITY_SYSTEM_H_
