#include <assert.h>
#include "font.h"

void font_text_bounds(uint16_t length, const char* text, const font_t* const font, int16_t& left, int16_t& top, int16_t& right, int16_t& bottom)
{
    assert(font != nullptr);

    left = 0x7fff;
    top = 0x7fff;
    right = 0x8000;
    bottom = 0x8000;

    int16_t x = 0;
    int16_t y = 0;

    for(uint16_t i = 0; i < length; ++i, ++text)
    {
        char c = *text;
        if (c == '\n')
        {
            y += font->y_advance;
            x = 0;
            continue;
        }
        assert(c >= font->first && c <= font->last);
        const glyph_t& glyph = font->glyphs[c - font->first];
        int16_t glyph_x0 = x + glyph.x_offset;
        int16_t glyph_y0 = y + glyph.y_offset;
        int16_t glyph_x1 = x + glyph.width - 1;
        int16_t glyph_y1 = y + glyph.height - 1;
        if (left > glyph_x0) left = glyph_x0; else if (right < glyph_x1) right = glyph_x1;
        if (top > glyph_y0) top = glyph_y0; else if (bottom < glyph_y1) bottom = glyph_y1;
        x += glyph.x_advance;
    }
}
