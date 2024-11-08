#include <stddef.h>
#include <assert.h>
#include "sr_font.h"

void sr_font_text_size(const sr_font_t* const font, uint16_t length, const char* text, uint16_t* w, uint16_t* h)
{
    assert(w != NULL);
    assert(h != NULL);

    if (length == 0)
    {
        *w = 0;
        *h = 0;
        return;
    }

    assert(font != NULL);
    assert(text != NULL);

    *w = 0;
    *h = font->y_advance;

    uint16_t w_line = 0;

    for (uint16_t i = 0; i < length; ++i, ++text)
    {
        char c = *text;
        if (c == '\n')
        {
            if (w_line > *w)
            {
                *w = w_line;
            }
            w_line = 0;
            *h += font->y_advance;
            continue;
        }
        if (c == '\r')
        {
            continue;
        }
        assert(c >= font->first && c <= font->last);
        const sr_glyph_t* glyph = &font->glyphs[c - font->first];
        w_line += glyph->x_advance;
    }

    if (w_line > *w)
    {
        *w = w_line;
    }
}
