#ifndef CHECK_SCENE_H_
#define CHECK_SCENE_H_

#include <stdbool.h>

// Checks sr_3d_scene.h's storage of nodes, its tree, its nodes' world transforms and the order it
// draws in (check_scene.c): false, saying why on stderr, if any goes wrong.
bool check_scene(void);

#endif
