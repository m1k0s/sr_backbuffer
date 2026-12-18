#ifndef CHECK_SCENE_H_
#define CHECK_SCENE_H_

#include <stdbool.h>

// Checks sr_3d_scene.h's storage of nodes (check_scene.c): false, saying why on stderr, if it goes
// wrong.
bool check_scene_storage(void);

#endif
