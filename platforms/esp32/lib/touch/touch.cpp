#if defined(TOUCH_CST816) || defined(TOUCH_FT3X68)

#include <stddef.h>
#include "touch.h"

// The drivers in the build, tried in this order: the addresses differ (0x15 and 0x38), so at
// most one answers.
typedef struct
{
    bool (*init)(int32_t sda, int32_t scl);
    int32_t (*read)(touch_point_t* points, bool* key);
} touch_driver_t;

static const touch_driver_t touch_drivers[] =
{
#if defined(TOUCH_FT3X68)
    { &touch_ft3x68_init, &touch_ft3x68_read },
#endif
#if defined(TOUCH_CST816)
    { &touch_cst816_init, &touch_cst816_read },
#endif
};

// The driver whose controller answered, or NULL.
static const touch_driver_t* touch_driver = NULL;

bool touch_init(int32_t sda, int32_t scl)
{
    for (uint32_t i = 0; i < sizeof(touch_drivers) / sizeof(touch_drivers[0]); ++i)
    {
        if (touch_drivers[i].init(sda, scl))
        {
            touch_driver = &touch_drivers[i];
            return true;
        }
    }
    return false;
}

int32_t touch_read(touch_point_t* points, bool* key)
{
    if (touch_driver == NULL)
    {
        *key = false;
        return -1;
    }
    return touch_driver->read(points, key);
}

#endif
