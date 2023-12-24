#include <assert.h>
#include "font.h"

void font_text_bounds(const font_t* const font, uint16_t length, const char* text, int16_t* x, int16_t* y, uint16_t* w, uint16_t* h)
{
    assert(font != NULL);

    if (length == 0)
    {
        *x = 0;
        *y = 0;
        *w = 0;
        *h = 0;
        return;
    }

    assert(text != NULL);

    int16_t left = 32767;
    int16_t top = 32767;
    int16_t right = -32768;
    int16_t bottom = -32768;

    int16_t _x = 0;
    int16_t _y = font->baseline;
    for(uint16_t i = 0; i < length; ++i, ++text)
    {
        char c = *text;
        if (c == '\n')
        {
            _y += font->y_advance;
            _x = 0;
            continue;
        }
        if (c == '\r')
        {
            continue;
        }
        assert(c >= font->first && c <= font->last);
        const glyph_t* glyph = &font->glyphs[c - font->first];
        int16_t x0 = _x + glyph->x_offset;
        int16_t y0 = _y + glyph->y_offset;
        int16_t x1 = x0 + glyph->width - 1;
        int16_t y1 = y0 + glyph->height - 1;
        if (x0 < left) left = x0;
        if (y0 < top) top = y0;
        if (x1 > right) right = x1;
        if (y1 > bottom) bottom = y1;
        _x += glyph->x_advance;
    }
    *x = left;
    *y = top;
    *w = right - left + 1;
    *h = bottom - top + 1;
}
