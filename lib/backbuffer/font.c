#include <assert.h>
#include "font.h"

void font_text_bounds(const font_t* const font, uint16_t length, const char* text, uint16_t* w, uint16_t* h)
{
    assert(font != NULL);

    if (length == 0)
    {
        *w = 0;
        *h = 0;
        return;
    }

    assert(text != NULL);

    int16_t left = 0x7fff;
    int16_t top = 0x7fff;
    int16_t right = 0x8000;
    int16_t bottom = 0x8000;

    int16_t x = 0;
    int16_t y = font->baseline;
    for(uint16_t i = 0; i < length; ++i, ++text)
    {
        char c = *text;
        if (c == '\n')
        {
            y += font->y_advance;
            x = 0;
            continue;
        }
        if (c == '\r')
        {
            continue;
        }
        assert(c >= font->first && c <= font->last);
        const glyph_t* glyph = &font->glyphs[c - font->first];
        int16_t x0 = x + glyph->x_offset;
        int16_t y0 = y + glyph->y_offset;
        int16_t x1 = x0 + glyph->width - 1;
        int16_t y1 = y0 + glyph->height - 1;
        if (x0 < left) left = x0;
        if (y0 < top) top = y0;
        if (x1 > right) right = x1;
        if (y1 > bottom) bottom = y1;
        x += glyph->x_advance;
    }
    assert(left >= 0 && top >= 0);
    *w = right + 1;
    *h = bottom + 1;
}
