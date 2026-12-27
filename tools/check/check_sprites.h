#ifndef CHECK_SPRITES_H_
#define CHECK_SPRITES_H_

#include <stdbool.h>

// Checks that sprite sheets with a table of frames draw and are picked as the same frames stored
// whole (check_sprites.c): false, saying why on stderr, if any aren't.
bool check_sprites(void);

#endif
