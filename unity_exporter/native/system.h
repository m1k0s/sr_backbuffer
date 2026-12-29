// What sr_view.c and sr_unity.c, the libraries that Unity loads, share: what they need of each system's
// compiler, and a pixel as Unity has it.
#ifndef SR_UNITY_SYSTEM_H_
#define SR_UNITY_SYSTEM_H_

#include <setjmp.h>
#include <stdint.h>

// Before a function that C# finds by its name. The libraries are built with the others hidden.
#if defined(SR_UNITY_EXPORT)
// sr_unity_source.c's.
#elif defined(_WIN32)
#define SR_UNITY_EXPORT __declspec(dllexport)
#else
#define SR_UNITY_EXPORT __attribute__((visibility("default")))
#endif

// Sets where SR_UNITY_JUMP() jumps back to, and is 0, or not 0 once it has. POSIX's setjmp() may keep
// the signal mask too, which takes longer. Emscripten's compiler knows setjmp() by that name alone.
#if defined(__EMSCRIPTEN__)
#define SR_UNITY_SET_JUMP(to) setjmp(to)
#else
#define SR_UNITY_SET_JUMP(to) _setjmp(to)
#endif

// Jumps back to an SR_UNITY_SET_JUMP().
#if defined(_WIN32) || defined(__EMSCRIPTEN__)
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

// An SR_PIXEL_RGB565 pixel as a BGRA32 texture of Unity's holds it, opaque. The low bits that 565 lacks are
// each channel's top ones again, so that white stays white.
static inline uint32_t sr_unity_bgra32_of_565(uint32_t pixel)
{
    const uint32_t red = pixel >> 11, green = (pixel >> 5) & 63, blue = pixel & 31;
    return 0xff000000u | (red << 3 | red >> 2) << 16 | (green << 2 | green >> 4) << 8 | (blue << 3 | blue >> 2);
}

#endif // SR_UNITY_SYSTEM_H_
