#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""As fontes da tela: Sofia Sans Extra Condensed (OFL 1.1) em bitmaps de 4 bits por ponto, so Latin-1.
  gen_fonts.py DIR  ->  DIR/sf_fonts.h, DIR/sf_bank_data.h"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
APP = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1])
EXTRA = "ÁÂÃÇÉÊÍÓÔÕÚáâãçéêíóôõú"
CH = [chr(c) for c in range(32, 127)] + list(EXTRA)
SPEC = [("F16", 600, 16), ("F19", 700, 19), ("F22", 700, 22), ("F39", 700, 39)]
h = ["/* gerado por app/tools/gen_fonts.py */", "static const uint8_t SF_EXTRA[] = {%s};" % ",".join(str(ord(c)) for c in EXTRA)]
tot = 0
for name, wt, px in SPEC:
    f = ImageFont.truetype(str(APP / f"assets/fonts/SofiaSansExtraCondensed-{wt}.ttf"), px, layout_engine=ImageFont.Layout.BASIC)
    glyphs, data = [], bytearray()
    for c in CH:
        x0, y0, x1, y1 = f.getbbox(c, anchor="ls")
        w, hh = max(0, x1 - x0), max(0, y1 - y0)
        off = len(data)
        if c != " " and w and hh:
            im = Image.new("L", (w, hh), 0)
            ImageDraw.Draw(im).text((-x0, -y0), c, font=f, fill=255, anchor="ls")
            p = [min(15, (v + 8) // 17) for v in im.tobytes()]
            p += [0] * (len(p) & 1)
            data += bytes(p[i] | p[i + 1] << 4 for i in range(0, len(p), 2))
        else:
            w = hh = 0
        glyphs.append((off, x0, y0, w, hh, round(f.getlength(c) * 16)))
    cap = -f.getbbox("H", anchor="ls")[1]
    h.append(f"static const uint8_t {name}_D[] = {{{','.join(map(str, data))}}};")
    h.append(f"static const glyph_t {name}_G[] = {{{','.join('{%d,%d,%d,%d,%d,%d}' % g for g in glyphs)}}};")
    h.append(f"static const font_t {name} = {{{name}_G, {name}_D, {cap}}};")
    tot += len(data) + 12 * len(glyphs)
(out / "sf_fonts.h").write_text("\n".join(h) + "\n")
b = (APP / "assets/fabrica.bank").read_bytes()
(out / "sf_bank_data.h").write_text("/* gerado: o banco de fabrica */\nstatic const uint8_t SF_FACTORY[%d] __attribute__((aligned(4))) = {%s};\n" % (len(b), ",".join(map(str, b))))
print(f"gen_fonts: fontes {tot} B, banco {len(b)} B")
