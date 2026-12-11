#!/usr/bin/env python3
"""Makes common/misc_fonts.h: the printable ASCII letters (32..126) of four
X11 "Misc Fixed" bitmap fonts (5x8, 6x9, 7x14, 8x13), which are public
domain ("Public domain font. Share and enjoy."). Run with the fonts' PCF
files (any KOI8 or ISO8859 copy: the ASCII half is the same):

    python3 make_misc_fonts.py 5x8.pcf.gz 6x9.pcf.gz 7x14.pcf.gz 8x13.pcf.gz > common/misc_fonts.h
"""
import gzip, re, sys
from PIL import PcfFontFile

def load(path):
    f = gzip.open(path) if path.endswith('.gz') else open(path, 'rb')
    font = PcfFontFile.PcfFontFile(f)
    info = getattr(font, 'info', {})
    assert b'Public domain' in info.get(b'COPYRIGHT', b''), path + ': not the public domain Misc Fixed font'
    # (PIL counts some of these fonts' letters one off: the space must be blank)
    def ink(c):
        g = font.glyph[c]
        return g and g[3] is not None and any(g[3].getpixel((x, y)) for x in range(g[3].size[0]) for y in range(g[3].size[1]))
    # where the space is: blank, and '!' after it (with A, B, C in their places)
    def a_like(c):
        g = font.glyph[c]
        return g and g[3] is not None
    off = None
    for o in (0, -1, 1, -2, 2):
        if not ink(32 + o) and ink(33 + o) and ink(65 + o):
            off = o
            break
    assert off is not None, path + ': where its letters start is not clear'
    glyph = [font.glyph[c + off] if 0 <= c + off < len(font.glyph) else None for c in range(256)]
    w = glyph[ord('M')][0][0]
    asc = max(-g[1][1] for g in glyph[32:127] if g)
    desc = max(g[1][3] for g in glyph[32:127] if g)
    h = asc + desc
    rows = []
    for c in range(32, 127):
        cell = [0] * h
        g = glyph[c]
        if g and g[3] is not None:
            (l, top, r, bottom), im = g[1], g[3]
            for y in range(im.size[1]):
                for x in range(im.size[0]):
                    if im.getpixel((x, y)):
                        cx, cy = l + x, asc + top + y
                        if 0 <= cx < 8 and 0 <= cy < h:
                            cell[cy] |= 0x80 >> cx
        rows.append(cell)
    return w, h, asc, rows

print('/* The printable ASCII letters of four X11 "Misc Fixed" bitmap fonts,')
print(' * which are public domain ("Public domain font. Share and enjoy.").')
print(' * Made by tools/fonts/make_misc_fonts.py; one byte a row, the leftmost')
print(' * dot the top bit, letters 32..126 in order. */')
print('#ifndef EB_MISC_FONTS_H\n#define EB_MISC_FONTS_H\n\n#include <stdint.h>\n')
print('typedef struct { int w, h, ascent; const uint8_t *rows; } eb_misc_font;\n')
names = []
for path in sys.argv[1:]:
    w, h, asc, rows = load(path)
    name = 'misc_%dx%d' % (w, h)
    names.append((name, w, h, asc))
    print('static const uint8_t %s_rows[95 * %d] = {' % (name, h))
    for c, cell in zip(range(32, 127), rows):
        ch = chr(c)
        comment = ch if ch not in '\\*/' else 'backslash' if ch == '\\' else repr(ch)
        print('    ' + ', '.join('0x%02X' % b for b in cell) + ',  /* %s */' % comment.replace('*/', ''))
    print('};')
print()
for name, w, h, asc in names:
    print('static const eb_misc_font %s = { %d, %d, %d, %s_rows };' % (name, w, h, asc, name))
print('\n#endif')
