#ifndef CHECK_SCENE_H_
#define CHECK_SCENE_H_

#include <stdbool.h>

// Checks sr_3d_scene.h's storage of nodes and its tree (check_scene.c): false, saying why on
// stderr, if either goes wrong.
bool check_scene(void);

#endif
