#!/usr/bin/env python3
"""Makes the generated fonts in apps/content/fonts and prints sr_3d.h's debug glyphs.

  tools/fonts/make_fonts.py --fontconvert FONTCONVERT --noto DIR --font8x8 FONT8X8_BASIC_H
  tools/fonts/make_fonts.py --font8x8 FONT8X8_BASIC_H --debug-font

- The Noto fonts: FONTCONVERT is Adafruit GFX's fontconvert (fontconvert/fontconvert.c in
  github.com/adafruit/Adafruit-GFX-Library), with metrics (metrics.c, here) in the same folder,
  each built against FreeType:
      cc -o metrics metrics.c $(pkg-config --cflags --libs freetype2)
  DIR holds
  NotoSans.ttf, NotoSansMono.ttf, NotoSerif.ttf and OFL.txt from github.com/google/fonts
  (ofl/notosans, ofl/notosansmono, ofl/notoserif: the upright [wdth,wght] files, renamed; the
  three OFL.txt are the same). Each header ends with the OFL, which has to go with every copy.
- font8x8_basic: font8x8_basic.h from github.com/dhepper/font8x8 (public domain), drawn in the
  colours of ROW_COLORS into a pixmap font.
- --debug-font prints sr_3d_debug_font's tables (font8x8's ' ' to '9', each glyph cropped) to
  paste into sr_3d.h.
"""

import argparse
import os
import re
import subprocess
import sys

FONTS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "apps", "content", "fonts")

# (file in --noto, size in points, our name, its name in the credit, its folder in google/fonts)
# The sizes are those where FreeType's autohinter, which these unhinted fonts get, gives every
# stem and bar one width: 1 pixel to 8pt (7pt for Serif), 2 at 12 and 13pt. Between them stems
# take 2 pixels and bars 1, and the strokes look uneven.
NOTO_FONTS = [
    ("NotoSans.ttf", 8, "noto_sans_regular_8pt_7b", "Noto Sans Regular", "notosans"),
    ("NotoSans.ttf", 13, "noto_sans_regular_13pt_7b", "Noto Sans Regular", "notosans"),
    ("NotoSansMono.ttf", 8, "noto_sans_mono_regular_8pt_7b", "Noto Sans Mono Regular", "notosansmono"),
    ("NotoSansMono.ttf", 13, "noto_sans_mono_regular_13pt_7b", "Noto Sans Mono Regular", "notosansmono"),
    ("NotoSerif.ttf", 7, "noto_serif_regular_7pt_7b", "Noto Serif Regular", "notoserif"),
    ("NotoSerif.ttf", 12, "noto_serif_regular_12pt_7b", "Noto Serif Regular", "notoserif"),
]

# font8x8_basic's colour for each of its 8 rows, top to bottom: none may be black, which as
# 0 is the pixmap's chroma key. Each is exact in 565, so that the font draws the same from an
# asset pack, whose pixmaps are 565, in an XRGB8888 build.
ROW_COLORS = [0xFFF7A5, 0xFFE373, 0xFFCB42, 0xFFAA31, 0xFF8A29, 0xF76521, 0xD64518, 0xAD3010]


def header_start(name, credit):
    guard = name.upper()
    return f"""{credit}
#ifndef {guard}_H_
#define {guard}_H_

#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {{
#endif

const sr_font_t* {name}(void);

#ifdef  __cplusplus
}}
#endif

#endif // {guard}_H_

// Compiled once in the file that defines {guard}_IMPLEMENTATION,
// however many of its includes reach this header.
#if defined({guard}_IMPLEMENTATION) && !defined({guard}_IMPLEMENTED_)
#define {guard}_IMPLEMENTED_

"""


def header_end(name):
    return f"""
const sr_font_t* {name}(void)
{{
    return &{name}_;
}}

#endif // {name.upper()}_IMPLEMENTATION
"""


def char_comment(code):
    return f"0x{code:02X} '{chr(code)}'"


def bytes_table(data):
    lines = []
    for i in range(0, len(data), 12):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in data[i:i + 12]) + ",")
    return "\n".join(lines)


def glyph_table(glyphs, first):
    # glyphs: (x, y, width, height, x_advance, x_offset, y_offset)
    lines = []
    for i, g in enumerate(glyphs):
        cells = f"{g[0]:6d}, {g[1]:4d}, {g[2]:3d}, {g[3]:3d}, {g[4]:3d}, {g[5]:4d}, {g[6]:4d}"
        lines.append(f"    {{ {cells} }},   // {char_comment(first + i)}")
    return "\n".join(lines)


def concat_font(name, data, glyphs, first, last, y_advance, baseline):
    return (f"static const uint8_t {name}_bitmaps[] PROGMEM = {{\n{bytes_table(data)}\n}};\n\n"
            f"static const sr_glyph_t {name}_glyphs[] PROGMEM = {{\n{glyph_table(glyphs, first)}\n}};\n\n"
            f"static sr_font_t {name}_ PROGMEM = {{\n"
            f"    (uint8_t *){name}_bitmaps,\n"
            f"    (sr_glyph_t *){name}_glyphs,\n"
            f"    0x{first:02X},\n"
            f"    0x{last:02X},\n"
            f"    {y_advance},\n"
            f"    {baseline},\n"
            f"    sr_font_concat_bitmaps\n"
            f"}};\n")


def run_fontconvert(fontconvert, ttf, size):
    out = subprocess.run([fontconvert, ttf, str(size)], check=True, capture_output=True, text=True).stdout
    bitmaps = out[out.index("Bitmaps[]"):out.index("};")]
    data = [int(b, 16) for b in re.findall(r"0x([0-9A-Fa-f]{2})", bitmaps)]
    glyphs = []
    for m in re.finditer(r"\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+)\s*\}", out):
        offset, width, height, x_advance, x_offset, y_offset = (int(v) for v in m.groups())
        glyphs.append((offset, 0, width, height, x_advance, x_offset, y_offset))
    first, last, y_advance = re.search(r"0x([0-9A-F]{2}), 0x([0-9A-F]{2}), (\d+) \};", out).groups()
    return data, glyphs, int(first, 16), int(last, 16), int(y_advance)


def ascender(fontconvert, ttf, size):
    # fontconvert doesn't print it: FreeType's ascender at its DPI, from the metrics tool beside it.
    metrics = os.path.join(os.path.dirname(fontconvert), "metrics")
    out = subprocess.run([metrics, ttf, str(size)], check=True, capture_output=True, text=True).stdout
    return int(float(re.search(r"ascender (-?[\d.]+)", out).group(1)))


def make_noto(fontconvert, noto_dir):
    ofl = open(os.path.join(noto_dir, "OFL.txt")).read().rstrip("\n").splitlines()
    copyright_line = ofl[0]
    licence = "\n/*\n" + "\n".join(("    " + l).rstrip() for l in ofl) + "\n*/\n"
    for ttf, size, name, title, folder in NOTO_FONTS:
        path = os.path.join(noto_dir, ttf)
        data, glyphs, first, last, y_advance = run_fontconvert(fontconvert, path, size)
        # fontconvert's baseline row is the glyphs' bottom row, one above FreeType's.
        baseline = ascender(fontconvert, path, size) - 1
        credit = (f"// {title} {size}pt, ' ' to '~', from Google's {ttf[:-4]}[wdth,wght].ttf\n"
                  f"// (github.com/google/fonts, ofl/{folder}), by tools/fonts/make_fonts.py.\n"
                  f"// {copyright_line}\n"
                  f"// Under the SIL Open Font License 1.1, at the end of this file: keep it with every copy.\n")
        text = header_start(name, credit) + concat_font(name, data, glyphs, first, last, y_advance, baseline) + header_end(name) + licence
        open(os.path.join(FONTS_DIR, name + ".h"), "w").write(text)
        print(f"{name}.h: y_advance {y_advance}, baseline {baseline}")


def read_font8x8(path):
    text = open(path).read()
    rows = re.findall(r"\{\s*((?:0x[0-9A-Fa-f]{2},?\s*){8})\}", text)
    glyphs = [[int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", r)] for r in rows]
    assert len(glyphs) == 128, len(glyphs)
    return glyphs


def make_font8x8_pixmap(font8x8):
    glyphs = read_font8x8(font8x8)
    name = "font8x8_basic"
    first, last = 0x20, 0x7E
    count = last - first + 1
    width = count * 8
    credit = ("// font8x8_basic: Daniel Hepper's font8x8 (github.com/dhepper/font8x8, from Marcel Sondaar's\n"
              "// and IBM's VGA fonts), public domain, ' ' to '~' in a pixmap, each row in a colour of its own,\n"
              "// by tools/fonts/make_fonts.py.\n")
    out = [header_start(name, credit)]
    out.append(f"#define {name}_pixmap_width {width}\n#define {name}_pixmap_height 8\n\n")
    out.append("// Each row's colour, and _ for the chroma key (0).\n")
    for row, color in enumerate(ROW_COLORS):
        out.append(f"#define C{row} sr_pixel(0xff{color:06X})\n")
    out.append("#define _ 0\n\n")
    out.append(f"static const sr_pixel_t {name}_pixmap[] PROGMEM = {{\n")
    for row in range(8):
        out.append(f"    // row {row}\n")
        for code in range(first, last + 1):
            bits = glyphs[code][row]
            cells = ", ".join((f"C{row}" if bits >> x & 1 else " _") for x in range(8))
            out.append(f"    {cells},   // {char_comment(code)}\n")
    out.append("};\n\n")
    for row in range(8):
        out.append(f"#undef C{row}\n")
    out.append("#undef _\n\n")
    out.append(f"""static const sr_backbuffer_t {name}_backbuffer PROGMEM = {{
    (uint8_t *){name}_pixmap,
    {name}_pixmap_width,
    {name}_pixmap_height,
    {name}_pixmap_width * sizeof({name}_pixmap[0]),
    0,
    0,
    {name}_pixmap_width - 1,
    {name}_pixmap_height - 1,
    (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_keyed | sr_backbuffer_type_external),
    0,
}};

""")
    # Rows 0 to 6 hold capitals, the baseline row is 6 and descenders reach row 7.
    table = [(i * 8, 0, 8, 8, 8, 0, -6) for i in range(count)]
    out.append(f"static const sr_glyph_t {name}_glyphs[] PROGMEM = {{\n{glyph_table(table, first)}\n}};\n\n")
    out.append(f"""static sr_font_t {name}_ PROGMEM = {{
    (sr_backbuffer_t *)&{name}_backbuffer,
    (sr_glyph_t *){name}_glyphs,
    0x{first:02X},
    0x{last:02X},
    9,
    6,
    sr_font_pixmap
}};
""")
    out.append(header_end(name))
    open(os.path.join(FONTS_DIR, name + ".h"), "w").write("".join(out))
    print(f"{name}.h: {count} glyphs, pixmap {width}x8")


def debug_font(font8x8):
    # font8x8's ' ' to '9', each glyph cropped to its pixels and packed as fontconvert packs them.
    glyphs = read_font8x8(font8x8)
    data = []
    table = []
    for code in range(0x20, 0x3A):
        rows = glyphs[code]
        pixels = [(x, y) for y in range(8) for x in range(8) if rows[y] >> x & 1]
        if not pixels:
            table.append((len(data), 0, 1, 1, 8, 0, 0))
            data.append(0)
            continue
        x0, x1 = min(p[0] for p in pixels), max(p[0] for p in pixels)
        y0, y1 = min(p[1] for p in pixels), max(p[1] for p in pixels)
        bits = [rows[y] >> x & 1 for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
        bits += [0] * (-len(bits) % 8)
        table.append((len(data), 0, x1 - x0 + 1, y1 - y0 + 1, 8, x0, y0 - 6))
        data += [sum(bits[i + j] << (7 - j) for j in range(8)) for i in range(0, len(bits), 8)]
    print("static const uint8_t sr_3d_debug_font_bitmaps[] PROGMEM = {")
    print(bytes_table(data))
    print("};")
    print("static const sr_glyph_t sr_3d_debug_font_glyphs[] PROGMEM = {")
    print(glyph_table(table, 0x20))
    print("};")
    print("static const sr_font_t sr_3d_debug_font = { (uint8_t*)sr_3d_debug_font_bitmaps, "
          "(sr_glyph_t*)sr_3d_debug_font_glyphs, 0x20, 0x39, 9, 6, sr_font_concat_bitmaps };")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--fontconvert", help="Adafruit GFX's fontconvert, with metrics (metrics.c) beside it")
    parser.add_argument("--noto", help="the folder of the Noto TTFs and OFL.txt")
    parser.add_argument("--font8x8", required=True, help="font8x8_basic.h")
    parser.add_argument("--debug-font", action="store_true", help="print sr_3d.h's debug font instead")
    args = parser.parse_args()
    if args.debug_font:
        debug_font(args.font8x8)
        return
    if not args.fontconvert or not args.noto:
        sys.exit("--fontconvert and --noto are needed to make the fonts")
    make_noto(args.fontconvert, args.noto)
    make_font8x8_pixmap(args.font8x8)


if __name__ == "__main__":
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    main()
