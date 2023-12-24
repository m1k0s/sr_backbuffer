#pragma once

#include <stdint.h>

#ifdef  __cplusplus
extern "C" {
#endif

typedef enum
{
    font_concact_bitmaps = 0,   ///< Adafruit GFX compatible (concatenated bitmaps)
    font_bitmap = 1,            ///< Texture atlas (backbuffer_bitmap_t)
    font_pixmap = 2             ///< Texture atlas (backbuffer_pixmap_t)
} font_data_format_t;

typedef struct
{
    uint16_t offset;            ///< Glyph byte offset into bitmap
    uint8_t width;              ///< Glyph dimensions in pixels
    uint8_t height;             ///< Glyph dimensions in pixels
    uint8_t x_advance;          ///< Distance to advance cursor (x axis)
    int8_t x_offset;            ///< X dist from cursor pos to UL corner
    int8_t y_offset;            ///< Y dist from cursor pos to UL corner
} glyph_t;

typedef struct
{
    uint8_t *data;              ///< Glyph bitmap data
    glyph_t *glyphs;            ///< Glyph array
    uint8_t first;              ///< ASCII extents (first char)
    uint8_t last;               ///< ASCII extents (last char)
    uint8_t y_advance;          ///< Newline distance (y axis)
    uint8_t baseline;           ///< Baseline distance (y axis)
    font_data_format_t format;  ///< Glyph bitmap data format
} font_t;

void font_text_bounds(const font_t* const font, uint16_t length, const char* text, int16_t* x, int16_t* y, uint16_t* w, uint16_t* h);

#ifndef PROGMEM
#define PROGMEM
#endif

#ifdef  __cplusplus
}
#endif
