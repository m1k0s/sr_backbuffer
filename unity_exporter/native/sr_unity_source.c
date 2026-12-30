// The C# bindings' library as one source, for the players that IL2CPP compiles it into: iOS's,
// Android's and the Web's. build.sh (build.bat on Windows) joins it with all that it includes into
// package/Runtime/Source/sr_unity_source.h, as Unity gives such a player's compiler no folders to
// find headers in and no flags. Whoever includes that defines NDEBUG to leave the asserts out, and
// SR_PIXEL_RGB565 for that format.
#if !defined(SR_PIXEL_RGB565)
#define SR_PIXEL_XRGB8888
#endif
// It is linked with what calls it, not found by its name, and exported it would keep the whole library in
// a game that never calls it.
#define SR_UNITY_EXPORT __attribute__((visibility("hidden")))
#define SR_ASSETS_WRITER 1
#define SR_BACKBUFFER_IMPLEMENTATION
#define SR_3D_SCENE_IMPLEMENTATION
#define SR_ASSETS_IMPLEMENTATION
#include "sr_unity_3d.c"
#include "sr_unity.c"
#include "generated/exports.c"
#include "thread_pool.c"
