"""Erzeugt LVGL-Schriften aus web/fonts/ShareTechMono-Regular.ttf (OFL). Einmalig, braucht freetype-py."""
from pathlib import Path

import freetype

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "firmware/lib/ui"
SIZES = (16, 20, 28)
EXTRA = "°±ÄÖÜßäöü"
ASCII = [chr(c) for c in range(32, 127)]


def font(size):
    face = freetype.Face(str(ROOT / "web/fonts/ShareTechMono-Regular.ttf"))
    face.set_pixel_sizes(0, size)
    bitmap, glyphs = [], ["    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},"]
    for ch in ASCII + sorted(EXTRA):
        face.load_char(ch, freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_LIGHT)
        g, b = face.glyph, face.glyph.bitmap
        start = len(bitmap)
        nibbles = [round(b.buffer[y * b.pitch + x] / 17) for y in range(b.rows) for x in range(b.width)]
        nibbles += [0] * (len(nibbles) % 2)
        bitmap += [a << 4 | c for a, c in zip(nibbles[::2], nibbles[1::2])]
        glyphs.append(f"    {{.bitmap_index = {start}, .adv_w = {round(g.linearHoriAdvance / 65536 * 16)}, .box_w = {b.width}, "
                      f".box_h = {b.rows}, .ofs_x = {g.bitmap_left}, .ofs_y = {g.bitmap_top - b.rows}}},")
    extra = [ord(c) for c in sorted(EXTRA)]
    ascent, descent = round(face.size.ascender / 64), round(-face.size.descender / 64)
    rows = "\n".join("    " + ", ".join(f"0x{v:02x}" for v in bitmap[i:i + 20]) + "," for i in range(0, len(bitmap), 20))
    return f"""// Erzeugt mit tools/gen_font.py aus Share Tech Mono (SIL OFL, siehe web/fonts/OFL.txt). Nicht von Hand ändern.
#ifdef ARDUINO
#include "fonts.h"

static const uint8_t bitmap[] = {{
{rows}
}};
static const lv_font_fmt_txt_glyph_dsc_t glyphs[] = {{
{chr(10).join(glyphs)}
}};
static const uint16_t extra[] = {{{", ".join(str(c - extra[0]) for c in extra)}}};
static const lv_font_fmt_txt_cmap_t cmaps[] = {{
    {{.range_start = 32, .range_length = {len(ASCII)}, .glyph_id_start = 1, .unicode_list = NULL, .glyph_id_ofs_list = NULL,
     .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}},
    {{.range_start = {extra[0]}, .range_length = {extra[-1] - extra[0] + 1}, .glyph_id_start = {len(ASCII) + 1}, .unicode_list = extra,
     .glyph_id_ofs_list = NULL, .list_length = {len(extra)}, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}}}};
static const lv_font_fmt_txt_dsc_t dsc = {{.glyph_bitmap = bitmap, .glyph_dsc = glyphs, .cmaps = cmaps, .cmap_num = 2, .bpp = 4}};
const lv_font_t bob_mono_{size} = {{.get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt, .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
                                .line_height = {ascent + descent}, .base_line = {descent}, .subpx = LV_FONT_SUBPX_NONE,
                                .underline_position = -2, .underline_thickness = 1, .dsc = &dsc}};
#endif
"""


for size in SIZES:
    (OUT / f"bob_mono_{size}.c").write_text(font(size), "utf-8", newline="\n")
header = "// LVGL-Schriften, erzeugt mit tools/gen_font.py. Zeichen: ASCII und " + EXTRA + "\n#pragma once\n#include <lvgl.h>\n\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
header += "".join(f"extern const lv_font_t bob_mono_{s};\n" for s in SIZES) + "#ifdef __cplusplus\n}\n#endif\n"
(OUT / "fonts.h").write_text(header, "utf-8", newline="\n")
print("Schriften", SIZES)
