#pragma once

/**
 *  @file
 *  Pixel-font data structures & metrics.
 */

#include <stdint.h>

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *	Font data format type.
 */
typedef enum
{
    sr_font_concact_bitmaps = 0,    ///< Adafruit GFX compatible (concatenated bitmaps)
    sr_font_bitmap = 1,             ///< @todo Texture atlas (backbuffer_type_bitmap)
    sr_font_pixmap = 2              ///< @todo Texture atlas (backbuffer_type_pixmap)
} sr_font_data_format_t;

/**
 *	Glyph data type.
 */
typedef struct
{
    uint16_t offset;                ///< Glyph byte offset into bitmap
    uint8_t width;                  ///< Glyph dimensions in pixels
    uint8_t height;                 ///< Glyph dimensions in pixels
    uint8_t x_advance;              ///< Distance to advance cursor (x axis)
    int8_t x_offset;                ///< X distance from cursor pos to upper-left corner
    int8_t y_offset;                ///< Y distance from cursor pos to upper-left corner
} sr_glyph_t;

/**
 *	Font data type.
 */
typedef struct
{
    uint8_t *data;                  ///< Glyph bitmap data
    sr_glyph_t *glyphs;             ///< Glyph array
    uint8_t first;                  ///< ASCII extents (first char)
    uint8_t last;                   ///< ASCII extents (last char)
    uint8_t y_advance;              ///< Newline distance (y axis)
    uint8_t baseline;               ///< Baseline distance (y axis)
    sr_font_data_format_t format;   ///< Glyph bitmap data format
} sr_font_t;

/**
 *	Calculate the width & height of (potentially multi-line) text for a particulare font.
 *  @param font the font.
 *  @param length   the text length.
 *  @param text the text.
 *  @param[out] w   returns the computed width.
 *  @param[out] h   returns the computed height.
 */
void sr_font_text_size(const sr_font_t* const font, uint16_t length, const char* text, uint16_t* w, uint16_t* h);

#ifndef PROGMEM
#define PROGMEM
#endif

#ifdef  __cplusplus
}
#endif
