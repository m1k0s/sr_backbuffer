// ProggyClean 8pt, ' ' to '~', from Tristan Grimmer's ProggyClean.ttf
// (github.com/bluescan/proggyfonts) by Adafruit GFX's fontconvert. Under the MIT licence, at the
// end of this file: keep it with every copy, and in the notices of a product that includes it.

#ifndef PROGGY_CLEAN_8PT_7B_H_
#define PROGGY_CLEAN_8PT_7B_H_

#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

const sr_font_t* proggy_clean_8pt_7b(void);

#ifdef  __cplusplus
}
#endif

#endif // PROGGY_CLEAN_8PT_7B_H_

// Compiled once in the file that defines PROGGY_CLEAN_8PT_7B_IMPLEMENTATION,
// however many of its includes reach this header.
#if defined(PROGGY_CLEAN_8PT_7B_IMPLEMENTATION) && !defined(PROGGY_CLEAN_8PT_7B_IMPLEMENTED_)
#define PROGGY_CLEAN_8PT_7B_IMPLEMENTED_

static const uint8_t proggy_clean_8pt_7b_bitmaps[] PROGMEM = {
    0x00, 0xFD, 0xB6, 0x80, 0x14, 0x29, 0xF9, 0x42, 0x9F, 0x94, 0x28, 0x23,
    0xE9, 0x47, 0x14, 0xBE, 0x20, 0x45, 0x52, 0xA2, 0x81, 0x45, 0x4A, 0xA2,
    0x62, 0x49, 0x19, 0x96, 0x28, 0x9D, 0xE0, 0x29, 0x49, 0x24, 0x48, 0x80,
    0x89, 0x12, 0x49, 0x4A, 0x00, 0x25, 0x5D, 0x52, 0x00, 0x21, 0x3E, 0x42,
    0x00, 0x56, 0xF8, 0xC0, 0x08, 0x44, 0x22, 0x11, 0x08, 0x84, 0x00, 0x74,
    0x63, 0x5A, 0xC6, 0x2E, 0x23, 0x28, 0x42, 0x10, 0x9F, 0x74, 0x42, 0x22,
    0x22, 0x1F, 0x74, 0x42, 0x60, 0x86, 0x2E, 0x08, 0x62, 0x92, 0x8B, 0xF0,
    0x82, 0xFC, 0x21, 0xE0, 0x86, 0x2E, 0x32, 0x21, 0xE8, 0xC6, 0x2E, 0xF8,
    0x44, 0x22, 0x11, 0x08, 0x74, 0x62, 0xE8, 0xC6, 0x2E, 0x74, 0x63, 0x17,
    0x84, 0x4C, 0xCC, 0x50, 0x56, 0x0C, 0xCC, 0x0C, 0x0C, 0xFC, 0x0F, 0xC0,
    0xC0, 0xC0, 0xCC, 0xC0, 0x74, 0x42, 0x22, 0x10, 0x04, 0x38, 0x8A, 0x6D,
    0x5A, 0xB3, 0x90, 0x1E, 0x30, 0xC4, 0x92, 0x7A, 0x18, 0x61, 0xF2, 0x28,
    0xBE, 0x86, 0x18, 0x7E, 0x39, 0x18, 0x20, 0x82, 0x04, 0x4E, 0xF2, 0x28,
    0x61, 0x86, 0x18, 0xBC, 0xFC, 0x21, 0xE8, 0x42, 0x1F, 0xFC, 0x21, 0xE8,
    0x42, 0x10, 0x39, 0x18, 0x20, 0x9E, 0x14, 0x4E, 0x86, 0x18, 0x7F, 0x86,
    0x18, 0x61, 0xE9, 0x24, 0x97, 0x71, 0x11, 0x11, 0x1E, 0x86, 0x29, 0x28,
    0xE2, 0x48, 0xA1, 0x84, 0x21, 0x08, 0x42, 0x1F, 0xC7, 0x8E, 0xAD, 0x59,
    0x32, 0x60, 0xC1, 0xC7, 0x1A, 0x69, 0x96, 0x58, 0xE3, 0x31, 0x28, 0x61,
    0x86, 0x14, 0x8C, 0xF4, 0x63, 0x1F, 0x42, 0x10, 0x31, 0x28, 0x61, 0x86,
    0x14, 0x8D, 0x04, 0xF2, 0x28, 0xA2, 0xF2, 0x48, 0xA1, 0x7A, 0x18, 0x18,
    0x18, 0x18, 0x5E, 0xFE, 0x20, 0x40, 0x81, 0x02, 0x04, 0x08, 0x86, 0x18,
    0x61, 0x86, 0x18, 0x5E, 0x83, 0x05, 0x12, 0x22, 0x85, 0x04, 0x08, 0x83,
    0x26, 0x4D, 0x5A, 0xAD, 0x91, 0x22, 0x86, 0x14, 0x8C, 0x31, 0x28, 0x61,
    0x83, 0x05, 0x11, 0x41, 0x02, 0x04, 0x08, 0xFC, 0x10, 0x84, 0x21, 0x08,
    0x3F, 0xF2, 0x49, 0x24, 0x93, 0x80, 0x84, 0x10, 0x82, 0x10, 0x42, 0x08,
    0x40, 0xE4, 0x92, 0x49, 0x27, 0x80, 0x21, 0x14, 0xA8, 0xC4, 0xFE, 0x90,
    0x70, 0x5F, 0x18, 0xBC, 0x84, 0x21, 0xE8, 0xC6, 0x31, 0xF0, 0x74, 0x61,
    0x08, 0xB8, 0x08, 0x42, 0xF8, 0xC6, 0x31, 0x78, 0x74, 0x7F, 0x08, 0xB8,
    0x3A, 0x11, 0xE4, 0x21, 0x08, 0x40, 0x7C, 0x63, 0x18, 0xBC, 0x21, 0x70,
    0x84, 0x21, 0xE8, 0xC6, 0x31, 0x88, 0x43, 0x55, 0x40, 0x10, 0x03, 0x11,
    0x11, 0x11, 0xE0, 0x84, 0x21, 0x19, 0x53, 0x92, 0x88, 0xD5, 0x55, 0x40,
    0xED, 0x26, 0x4C, 0x99, 0x32, 0x40, 0xF4, 0x63, 0x18, 0xC4, 0x74, 0x63,
    0x18, 0xB8, 0xF4, 0x63, 0x18, 0xFA, 0x10, 0x80, 0x7C, 0x63, 0x18, 0xBC,
    0x21, 0x08, 0xB6, 0x61, 0x08, 0x40, 0x7C, 0x18, 0x20, 0xF8, 0x88, 0xF8,
    0x88, 0x87, 0x8C, 0x63, 0x18, 0xBC, 0x8C, 0x54, 0xA2, 0x10, 0x83, 0x26,
    0x4D, 0x56, 0xC8, 0x80, 0x8A, 0x88, 0x45, 0x44, 0x8C, 0x63, 0x18, 0xBC,
    0x21, 0x70, 0xF8, 0x44, 0x44, 0x7C, 0x19, 0x08, 0x42, 0x60, 0x84, 0x21,
    0x06, 0xFF, 0xE0, 0xC1, 0x08, 0x42, 0x0C, 0x84, 0x21, 0x30, 0x73, 0x38
};

static const sr_glyph_t proggy_clean_8pt_7b_glyphs[] PROGMEM = {
    {     0,    0,   1,   1,   7,    0,    0 },   // 0x20 ' '
    {     1,    0,   1,   8,   7,    3,   -7 },   // 0x21 '!'
    {     2,    0,   3,   3,   7,    2,   -8 },   // 0x22 '"'
    {     4,    0,   7,   8,   7,    0,   -7 },   // 0x23 '#'
    {    11,    0,   5,   9,   7,    1,   -7 },   // 0x24 '$'
    {    17,    0,   7,   8,   7,    0,   -7 },   // 0x25 '%'
    {    24,    0,   6,   8,   7,    1,   -7 },   // 0x26 '&'
    {    30,    0,   1,   3,   7,    3,   -8 },   // 0x27 '''
    {    31,    0,   3,  11,   7,    2,   -8 },   // 0x28 '('
    {    36,    0,   3,  11,   7,    2,   -8 },   // 0x29 ')'
    {    41,    0,   5,   5,   7,    1,   -5 },   // 0x2A '*'
    {    45,    0,   5,   5,   7,    1,   -5 },   // 0x2B '+'
    {    49,    0,   2,   4,   7,    1,   -1 },   // 0x2C ','
    {    50,    0,   5,   1,   7,    1,   -3 },   // 0x2D '-'
    {    51,    0,   1,   2,   7,    2,   -1 },   // 0x2E '.'
    {    52,    0,   5,  10,   7,    1,   -8 },   // 0x2F '/'
    {    59,    0,   5,   8,   7,    1,   -7 },   // 0x30 '0'
    {    64,    0,   5,   8,   7,    1,   -7 },   // 0x31 '1'
    {    69,    0,   5,   8,   7,    1,   -7 },   // 0x32 '2'
    {    74,    0,   5,   8,   7,    1,   -7 },   // 0x33 '3'
    {    79,    0,   6,   8,   7,    1,   -7 },   // 0x34 '4'
    {    85,    0,   5,   8,   7,    1,   -7 },   // 0x35 '5'
    {    90,    0,   5,   8,   7,    1,   -7 },   // 0x36 '6'
    {    95,    0,   5,   8,   7,    1,   -7 },   // 0x37 '7'
    {   100,    0,   5,   8,   7,    1,   -7 },   // 0x38 '8'
    {   105,    0,   5,   8,   7,    1,   -7 },   // 0x39 '9'
    {   110,    0,   1,   6,   7,    3,   -5 },   // 0x3A ':'
    {   111,    0,   2,   8,   7,    1,   -5 },   // 0x3B ';'
    {   113,    0,   6,   5,   7,    0,   -5 },   // 0x3C '<'
    {   117,    0,   6,   3,   7,    1,   -4 },   // 0x3D '='
    {   120,    0,   6,   5,   7,    1,   -5 },   // 0x3E '>'
    {   124,    0,   5,   8,   7,    1,   -7 },   // 0x3F '?'
    {   129,    0,   7,   8,   7,    0,   -7 },   // 0x40 '@'
    {   136,    0,   6,   8,   7,    1,   -7 },   // 0x41 'A'
    {   142,    0,   6,   8,   7,    1,   -7 },   // 0x42 'B'
    {   148,    0,   6,   8,   7,    1,   -7 },   // 0x43 'C'
    {   154,    0,   6,   8,   7,    1,   -7 },   // 0x44 'D'
    {   160,    0,   5,   8,   7,    1,   -7 },   // 0x45 'E'
    {   165,    0,   5,   8,   7,    1,   -7 },   // 0x46 'F'
    {   170,    0,   6,   8,   7,    1,   -7 },   // 0x47 'G'
    {   176,    0,   6,   8,   7,    1,   -7 },   // 0x48 'H'
    {   182,    0,   3,   8,   7,    2,   -7 },   // 0x49 'I'
    {   185,    0,   4,   8,   7,    1,   -7 },   // 0x4A 'J'
    {   189,    0,   6,   8,   7,    1,   -7 },   // 0x4B 'K'
    {   195,    0,   5,   8,   7,    1,   -7 },   // 0x4C 'L'
    {   200,    0,   7,   8,   7,    0,   -7 },   // 0x4D 'M'
    {   207,    0,   6,   8,   7,    1,   -7 },   // 0x4E 'N'
    {   213,    0,   6,   8,   7,    1,   -7 },   // 0x4F 'O'
    {   219,    0,   5,   8,   7,    1,   -7 },   // 0x50 'P'
    {   224,    0,   6,   9,   7,    1,   -7 },   // 0x51 'Q'
    {   231,    0,   6,   8,   7,    1,   -7 },   // 0x52 'R'
    {   237,    0,   6,   8,   7,    1,   -7 },   // 0x53 'S'
    {   243,    0,   7,   8,   7,    0,   -7 },   // 0x54 'T'
    {   250,    0,   6,   8,   7,    1,   -7 },   // 0x55 'U'
    {   256,    0,   7,   8,   7,    0,   -7 },   // 0x56 'V'
    {   263,    0,   7,   8,   7,    0,   -7 },   // 0x57 'W'
    {   270,    0,   6,   8,   7,    1,   -7 },   // 0x58 'X'
    {   276,    0,   7,   8,   7,    0,   -7 },   // 0x59 'Y'
    {   283,    0,   6,   8,   7,    1,   -7 },   // 0x5A 'Z'
    {   289,    0,   3,  11,   7,    2,   -8 },   // 0x5B '['
    {   294,    0,   5,  10,   7,    1,   -8 },   // 0x5C '\'
    {   301,    0,   3,  11,   7,    2,   -8 },   // 0x5D ']'
    {   306,    0,   5,   6,   7,    1,   -8 },   // 0x5E '^'
    {   310,    0,   7,   1,   7,    0,    1 },   // 0x5F '_'
    {   311,    0,   2,   2,   7,    2,   -8 },   // 0x60 '`'
    {   312,    0,   5,   6,   7,    1,   -5 },   // 0x61 'a'
    {   316,    0,   5,   9,   7,    1,   -8 },   // 0x62 'b'
    {   322,    0,   5,   6,   7,    1,   -5 },   // 0x63 'c'
    {   326,    0,   5,   9,   7,    1,   -8 },   // 0x64 'd'
    {   332,    0,   5,   6,   7,    1,   -5 },   // 0x65 'e'
    {   336,    0,   5,   9,   7,    1,   -8 },   // 0x66 'f'
    {   342,    0,   5,   9,   7,    1,   -5 },   // 0x67 'g'
    {   348,    0,   5,   9,   7,    1,   -8 },   // 0x68 'h'
    {   354,    0,   2,   9,   7,    2,   -8 },   // 0x69 'i'
    {   357,    0,   4,  11,   7,    1,   -8 },   // 0x6A 'j'
    {   363,    0,   5,   9,   7,    1,   -8 },   // 0x6B 'k'
    {   369,    0,   2,   9,   7,    2,   -8 },   // 0x6C 'l'
    {   372,    0,   7,   6,   7,    0,   -5 },   // 0x6D 'm'
    {   378,    0,   5,   6,   7,    1,   -5 },   // 0x6E 'n'
    {   382,    0,   5,   6,   7,    1,   -5 },   // 0x6F 'o'
    {   386,    0,   5,   9,   7,    1,   -5 },   // 0x70 'p'
    {   392,    0,   5,   9,   7,    1,   -5 },   // 0x71 'q'
    {   398,    0,   5,   6,   7,    1,   -5 },   // 0x72 'r'
    {   402,    0,   5,   6,   7,    1,   -5 },   // 0x73 's'
    {   406,    0,   4,   8,   7,    2,   -7 },   // 0x74 't'
    {   410,    0,   5,   6,   7,    1,   -5 },   // 0x75 'u'
    {   414,    0,   5,   6,   7,    1,   -5 },   // 0x76 'v'
    {   418,    0,   7,   6,   7,    0,   -5 },   // 0x77 'w'
    {   424,    0,   5,   6,   7,    1,   -5 },   // 0x78 'x'
    {   428,    0,   5,   9,   7,    1,   -5 },   // 0x79 'y'
    {   434,    0,   5,   6,   7,    1,   -5 },   // 0x7A 'z'
    {   438,    0,   5,  11,   7,    1,   -8 },   // 0x7B '{'
    {   445,    0,   1,  11,   7,    3,   -8 },   // 0x7C '|'
    {   447,    0,   5,  11,   7,    1,   -8 },   // 0x7D '}'
    {   454,    0,   7,   2,   7,    0,   -4 }    // 0x7E '~'
};

static sr_font_t proggy_clean_8pt_7b_ PROGMEM = {
    (uint8_t *)proggy_clean_8pt_7b_bitmaps,
    (sr_glyph_t *)proggy_clean_8pt_7b_glyphs,
    0x20,
    0x7E,
    13,
    9,
    sr_font_concat_bitmaps
};

const sr_font_t* proggy_clean_8pt_7b(void)
{
    return &proggy_clean_8pt_7b_;
}

#endif // PROGGY_CLEAN_8PT_7B_IMPLEMENTATION

/*
    MIT License

    Copyright (c) 2004, 2005 Tristan Grimmer

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.
*/
