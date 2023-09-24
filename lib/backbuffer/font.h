#pragma once

#include <stdint.h>

typedef enum
{
    font_concact_bitmaps = 0,   ///< Adafruit GFX compatible (concatenated bitmaps)
    font_bitmap = 1,            ///< Texture atlas (backbuffer_bitmap_t)
    font_pixmap = 2             ///< Texture atlas (backbuffer_pixmap_t)
} font_data_format_t;

struct glyph_t
{
    uint16_t offset;            ///< Glyph byte offset into bitmap
    uint8_t width;              ///< Glyph dimensions in pixels
    uint8_t height;             ///< Glyph dimensions in pixels
    uint8_t x_advance;          ///< Distance to advance cursor (x axis)
    int8_t x_offset;            ///< X dist from cursor pos to UL corner
    int8_t y_offset;            ///< Y dist from cursor pos to UL corner
};

struct font_t
{
    uint8_t *data;              ///< Glyph bitmap data
    glyph_t *glyphs;            ///< Glyph array
    uint8_t first;              ///< ASCII extents (first char)
    uint8_t last;               ///< ASCII extents (last char)
    uint8_t y_advance;          ///< Newline distance (y axis)
    uint8_t baseline;           ///< distance (y axis)
    font_data_format_t format;  ///< Glyph bitmap data format
};

void font_text_bounds(const font_t* const font, uint16_t length, const char* text, uint16_t& w, uint16_t& h);
