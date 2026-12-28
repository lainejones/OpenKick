/* SPDX-License-Identifier: MPL-2.0 */
/* conlook.h: reads a console window back as text with its colours. For concmp.c and hancmp.c, which have the variables. */
static unsigned long crc(unsigned long c, const UBYTE *p, int n) { int i; while (n--) { c ^= *p++; for (i = 0; i < 8; i++) c = c & 1 ? c >> 1 ^ 0xedb88320UL : c >> 1; } return c; }
static void quote(const char *s, int n) { int i; for (i = 0; i < n; i++) { UBYTE c = s[i]; if (c < 32 || c > 126 || c == '\\') printf("\\%02x", c); else putchar(c); } }
static void glyphs(void)
{
    int c, y, x; for (c = 0; c < 256; c++) { int i = c >= font->tf_LoChar && c <= font->tf_HiChar ? c - font->tf_LoChar : font->tf_HiChar - font->tf_LoChar + 1; ULONG loc = ((ULONG *)font->tf_CharLoc)[i]; int o = loc >> 16;
        for (y = 0; y < 8; y++) { glyph[c][y] = 0; for (x = 0; x < 8; x++) if (((UBYTE *)font->tf_CharData)[y * font->tf_Modulo + (o + x) / 8] >> (7 - (o + x) % 8) & 1) glyph[c][y] |= 0x80 >> x; } }
}
static void picture(void)
{
    int cw = 8, ch = 8, cols = cu->cu_XMax + 1, rows = cu->cu_YMax + 1, r, c, y, x, x0 = cu->cu_XROrigin, y0 = cu->cu_YROrigin; unsigned long all = ~0UL;
    if (cols > 80) cols = 80; if (rows > 40) rows = 40;
    for (r = 0; r < rows; r++) {
        char text[90], at[200]; int plain = 1, empty = 1; unsigned long k = ~0UL;
        for (y = 0; y < ch; y++) { ReadPixelLine8(win->RPort, x0, y0 + r * ch + y, cols * cw, pix[y], &tmp); k = crc(k, pix[y], cols * cw); }
        for (c = 0; c < cols; c++) {
            UBYTE a = pix[0][c * cw], b = a, m[8]; int more = 0, g;
            for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) { UBYTE p = pix[y][c * cw + x]; if (p != a) { if (b == a) b = p; else if (p != b) more = 1; } }
            text[c] = '?'; at[c * 2] = '?'; at[c * 2 + 1] = '?';
            if (a == b) { text[c] = ' '; at[c * 2] = '-'; at[c * 2 + 1] = '0' + a; }
            else if (!more) {
                int inv; for (inv = 0; inv < 2; inv++) { UBYTE f = inv ? a : b, bg = inv ? b : a; for (y = 0; y < 8; y++) { m[y] = 0; for (x = 0; x < 8; x++) if (pix[y][c * cw + x] == f) m[y] |= 0x80 >> x; }
                    for (g = 33; g < 256; g++) { if (g == 127) g = 161; if (!memcmp(m, glyph[g], 8)) { text[c] = g < 127 ? g : '#'; at[c * 2] = '0' + f; at[c * 2 + 1] = '0' + bg; inv = 2; break; } } }
            }
            if (text[c] != ' ' || at[c * 2 + 1] != '0') empty = 0; if (!(at[c * 2 + 1] == '0' && (at[c * 2] == '1' || at[c * 2] == '-'))) plain = 0;
        }
        text[cols] = 0; at[cols * 2] = 0; all = crc(all, (UBYTE *)&k, 4);
        if (!plain) { int q = 0; for (c = 0; c < cols; c++) if (text[c] == '?') { UBYTE a = pix[0][c * cw]; if (q++ > 1) break; printf(" cell %d,%d first %d:", c, r, a); for (y = 0; y < 8; y++) { int v = 0; UBYTE o = a; for (x = 0; x < 8; x++) if (pix[y][c * cw + x] != a) { v |= 0x80 >> x; o = pix[y][c * cw + x]; } printf(" %02x/%d", v, o); } printf("\n"); } }
        if (!empty) { printf(" %2d|%s|\n", r, text); if (!plain) printf("    %s\n", at); }
    }
    /* the rest of the window: margins and borders */
    { unsigned long k = ~0UL; int yy; for (yy = 0; yy < win->Height; yy++) { ReadPixelLine8(win->RPort, 0, yy, win->Width, pix[0], &tmp); k = crc(k, pix[0], win->Width); } printf(" crc %08lx window %08lx\n", all & 0xffffffff, k & 0xffffffff);
      { int x1 = cu->cu_XRExtant, y1 = cu->cu_YRExtant, w = win->Width; long n[4]; memset(n, 0, sizeof(n)); for (yy = y0; yy < win->Height - win->BorderBottom; yy++) { ReadPixelLine8(win->RPort, 0, yy, w, pix[0], &tmp); for (x = win->BorderLeft - 2; x < w - win->BorderRight; x++) if (pix[0][x]) { if (yy > y1) n[2] += pix[0][x] * 100 + x; else if (x < x0) n[0] += pix[0][x] * 100 + yy; else if (x > x1) n[1] += pix[0][x] * 100 + yy; } } if (n[0] || n[1] || n[2]) printf(" margins left %ld right %ld bottom %ld\n", n[0], n[1], n[2]); } }
}
