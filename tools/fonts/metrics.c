// Prints a font's scaled line metrics at fontconvert's DPI: height, ascender, descender in pixels.
#include <ft2build.h>
#include <stdio.h>
#include <stdlib.h>
#include FT_FREETYPE_H

int main(int argc, char* argv[])
{
    FT_Library library;
    FT_Face face;
    if (argc < 3 || FT_Init_FreeType(&library) || FT_New_Face(library, argv[1], 0, &face))
    {
        return 1;
    }
    FT_Set_Char_Size(face, atoi(argv[2]) << 6, 0, 141, 0);
    printf("height %.2f ascender %.2f descender %.2f (units: asc %d desc %d em %d)\n",
           face->size->metrics.height / 64.0, face->size->metrics.ascender / 64.0,
           face->size->metrics.descender / 64.0, face->ascender, face->descender, face->units_per_EM);
    return 0;
}
