/* SPDX-License-Identifier: MPL-2.0 */
/* okicon.library: colour icons to pixels. Every length is checked: icon files come from anywhere.
 * GlowIcons (IFF FORM ICON, OS 3.5), their ARGB chunks, NewIcons (tool types), PNG (RFC 1950, 1951, 2083). tools/iconref.py is the reference. */
#include "decode.h"

static void clear(void *p, ULONG n)                      /* p from d_alloc or in a struct: at an even address */
{
    ULONG *l = p; UBYTE *b;
    for (; n >= 4; n -= 4) *l++ = 0;
    for (b = (UBYTE *)l; n; n--) *b++ = 0;
}

/* ------------------------------------------------------------------ inflate */

#define FAST 9                                          /* codes up to this length are found in one step */
struct Huff { UWORD fast[1 << FAST]; UWORD count[16], sym[288]; };      /* fast: length << 9 | symbol, 0 = longer */
struct Inf { const UBYTE *p, *end; ULONG acc; int n; UBYTE *out, *stop, *start; struct Huff lit, dist; UBYTE len[320]; int fixed; };

static void need(struct Inf *z, int k) { while (z->n < k) { z->acc |= (ULONG)(z->p < z->end ? *z->p : 0) << z->n; z->p++; z->n += 8; } }
static ULONG bits(struct Inf *z, int k) { ULONG v; if (!k) return 0; need(z, k); v = z->acc & ((1UL << k) - 1); z->acc >>= k; z->n -= k; return v; }

static int build(struct Huff *h, const UBYTE *len, int n)
{
    UWORD next[16], off[16]; int i, k, left = 1, code = 0;
    clear(h, sizeof(*h));
    for (i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    for (off[0] = off[1] = 0, i = 1; i < 16; i++) {
        left = (left << 1) - h->count[i]; if (left < 0) return 0;       /* more codes than there can be */
        code = (code + (i > 1 ? h->count[i - 1] : 0)) << 1; next[i] = code;
        if (i < 15) off[i + 1] = off[i] + h->count[i];
    }
    for (i = 0; i < n; i++) if ((k = len[i])) {
        h->sym[off[k]++] = i;
        if (k <= FAST) {
            UWORD c = next[k], r = 0; int j;
            for (j = 0; j < k; j++) { r = r << 1 | (c & 1); c >>= 1; }
            for (; r < 1 << FAST; r += 1 << k) h->fast[r] = k << 9 | i;
        }
        next[k]++;
    }
    return 1;
}

static int symbol(struct Inf *z, const struct Huff *h)
{
    UWORD e; int code = 0, first = 0, index = 0, k; ULONG a;
    need(z, 15);
    if ((e = h->fast[z->acc & ((1 << FAST) - 1)])) { z->acc >>= e >> 9; z->n -= e >> 9; return e & 511; }
    for (a = z->acc, k = 1; k < 16; k++) {
        code |= a & 1; a >>= 1;
        if (code - h->count[k] < first) { z->acc >>= k; z->n -= k; return h->sym[index + code - first]; }
        index += h->count[k]; first = (first + h->count[k]) << 1; code <<= 1;
    }
    return -1;
}

static const UWORD lbase[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const UBYTE lext[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const UWORD dbase[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const UBYTE order[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

/* zlib stream p to exactly size bytes; more in the stream is not looked at */
static UBYTE *inflate(void *ctx, const UBYTE *p, ULONG n, ULONG size)
{
    struct Inf *z = d_alloc(ctx, sizeof(*z)); int last, type, i, k, s;
    if (!z || n < 6 || (p[0] & 15) != 8 || p[1] & 32) return 0;
    clear(z, sizeof(*z));
    if (!(z->start = z->out = d_alloc(ctx, size))) return 0;
    z->stop = z->out + size; z->p = p + 2; z->end = p + n;
    do {
        last = bits(z, 1); type = bits(z, 2);
        if (type == 0) {
            ULONG l;
            z->p -= z->n >> 3; z->n = 0; z->acc = 0;                    /* whole bytes back; the rest of a byte is lost */
            if (z->p + 4 > z->end) return 0;
            l = z->p[0] | z->p[1] << 8; z->p += 4;
            if (l > (ULONG)(z->end - z->p)) return 0;
            while (l-- && z->out < z->stop) *z->out++ = *z->p++;
            if (z->out == z->stop) return z->start;
            continue;
        }
        if (type == 3) return 0;
        if (type == 1 && z->fixed) ;                                    /* some files have hundreds of these blocks */
        else if (type == 1) {
            z->fixed = 1;
            for (i = 0; i < 288; i++) z->len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            build(&z->lit, z->len, 288);
            for (i = 0; i < 30; i++) z->len[i] = 5;
            build(&z->dist, z->len, 30);
        } else {
            int nl = bits(z, 5) + 257, nd = bits(z, 5) + 1, nc = bits(z, 4) + 4;
            z->fixed = 0;
            if (nl > 286 || nd > 30) return 0;
            clear(z->len, 19);
            for (i = 0; i < nc; i++) z->len[order[i]] = bits(z, 3);
            if (!build(&z->lit, z->len, 19)) return 0;
            for (i = 0; i < nl + nd; ) {
                if ((s = symbol(z, &z->lit)) < 0) return 0;
                if (s < 16) { z->len[i++] = s; continue; }
                if (s == 16) { if (!i) return 0; s = z->len[i - 1]; k = 3 + bits(z, 2); }
                else { k = s == 17 ? 3 + bits(z, 3) : 11 + bits(z, 7); s = 0; }
                if (i + k > nl + nd) return 0;
                while (k--) z->len[i++] = s;
            }
            if (!build(&z->dist, z->len + nl, nd) || !build(&z->lit, z->len, nl)) return 0;
        }
        for (;;) {
            if ((s = symbol(z, &z->lit)) < 0 || z->p > z->end + 4) return 0;
            if (s < 256) { *z->out++ = s; if (z->out == z->stop) return z->start; continue; }
            if (s == 256) break;
            if ((s -= 257) > 28) return 0;
            k = lbase[s] + bits(z, lext[s]);
            if ((s = symbol(z, &z->dist)) < 0 || s > 29) return 0;
            { ULONG d = dbase[s] + bits(z, s < 2 ? 0 : (s >> 1) - 1); const UBYTE *from;
              if (d > (ULONG)(z->out - z->start)) return 0;
              from = z->out - d;
              if (k > z->stop - z->out) k = z->stop - z->out;
              while (k--) *z->out++ = *from++;
              if (z->out == z->stop) return z->start; }
        }
    } while (!last && z->p <= z->end + 4);
    return 0;                                                           /* ended before size bytes */
}

ULONG d_crc(const UBYTE *p, ULONG n)
{
    ULONG c = 0xFFFFFFFF; int i;
    while (n--) { c ^= *p++; for (i = 0; i < 8; i++) c = c & 1 ? c >> 1 ^ 0xEDB88320 : c >> 1; }
    return ~c;
}

/* ------------------------------------------------------------------ PNG */

static const UBYTE sig[] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
static int same(const UBYTE *a, const UBYTE *b, int n) { while (n--) if (*a++ != *b++) return 0; return 1; }

/* one picture; *used = bytes of the file it took */
static int png(void *ctx, const UBYTE *x, ULONG len, struct Pic *pic, ULONG *used)
{
    ULONG o = 8, n, total = 0, row, w = 0, h = 0, i, y; const UBYTE *pal = 0, *trns = 0, *head = 0, *r, *one = 0; ULONG npal = 0, ntrns = 0; UBYTE *z, *prev, *out; int parts = 0, bd, ct, ch, bpp;
    if (len < 8 + 25 || !same(x, sig, 8)) return 0;
    for (; o + 12 <= len; o += 12 + n) {
        const UBYTE *k = x + o + 4, *c = x + o + 8;
        n = GET32(x + o); if (n > len - o - 12) { o = len; break; }
        if (same(k, (const UBYTE *)"IHDR", 4) && n >= 13) head = c;
        else if (same(k, (const UBYTE *)"PLTE", 4)) { pal = c; npal = n; }
        else if (same(k, (const UBYTE *)"tRNS", 4)) { trns = c; ntrns = n; }
        else if (same(k, (const UBYTE *)"IDAT", 4)) { total += n; one = c; parts++; }
        else if (same(k, (const UBYTE *)"IEND", 4)) { o += 12 + n; break; }
    }
    *used = o;
    if (!head || !parts) return 0;
    w = GET32(head); h = GET32(head + 4); bd = head[8]; ct = head[9];
    if (!w || !h || w > MAXSIDE || h > MAXSIDE || head[12] || (ct == 3 && !pal)) return 0;      /* interlaced ones are not read */
    if (bd != 1 && bd != 2 && bd != 4 && bd != 8 && bd != 16) return 0;
    switch (ct) { case 0: case 3: ch = 1; break; case 2: ch = 3; break; case 4: ch = 2; break; case 6: ch = 4; break; default: return 0; }
    if ((ch > 1 && bd < 8) || (ct == 3 && bd > 8)) return 0;
    if (parts > 1) {                                                    /* the packed data in one piece */
        ULONG q; UBYTE *t = d_alloc(ctx, total); if (!t) return 0; one = t;
        for (q = 8; q < o; q += 12 + n) { n = GET32(x + q); if (same(x + q + 4, (const UBYTE *)"IDAT", 4)) for (i = 0; i < n; i++) *t++ = x[q + 8 + i]; }
    }
    bpp = ch * bd >> 3; if (!bpp) bpp = 1;
    row = (w * ch * bd + 7) >> 3;
    if (!(z = inflate(ctx, one, total, (row + 1) * h)) || !(out = d_alloc(ctx, w * h * 4)) || !(prev = d_alloc(ctx, row))) return 0;
    clear(prev, row);
    pic->w = w; pic->h = h; pic->pix = out; pic->pal = 0;
    for (r = z, y = 0; y < h; y++, r += row + 1) {
        UBYTE *l = (UBYTE *)r + 1; ULONG b = bpp;
        switch (r[0]) {
        case 0: break;
        case 1: for (i = b; i < row; i++) l[i] += l[i - b]; break;
        case 2: for (i = 0; i < row; i++) l[i] += prev[i]; break;
        case 3: for (i = 0; i < row; i++) l[i] += ((i >= b ? l[i - b] : 0) + prev[i]) >> 1; break;
        case 4: for (i = 0; i < row; i++) {
                WORD a = i >= b ? l[i - b] : 0, u = prev[i], c = i >= b ? prev[i - b] : 0, pa = u - c, pb = a - c, pc = pa + pb;
                if (pa < 0) pa = -pa; if (pb < 0) pb = -pb; if (pc < 0) pc = -pc;
                l[i] += pa <= pb && pa <= pc ? a : pb <= pc ? u : c; }
            break;
        default: return 0;
        }
        prev = l;
        for (i = 0; i < w; i++, out += 4) {
            const UBYTE *s = l + (bd < 8 ? 0 : i * bpp); int v, st = bd >> 3;
            if (ct == 3 || (ct == 0 && bd < 8)) {
                if (bd == 8) v = *s; else { ULONG bit = i * bd; v = l[bit >> 3] >> (8 - bd - (bit & 7)) & ((1 << bd) - 1); }
                if (ct == 3) { const UBYTE *p = pal + v * 3; out[0] = (ULONG)v < ntrns ? trns[v] : 255; if ((ULONG)v * 3 + 3 <= npal) { out[1] = p[0]; out[2] = p[1]; out[3] = p[2]; } else out[1] = out[2] = out[3] = 0; }
                else { out[0] = 255; out[1] = out[2] = out[3] = bd == 4 ? v * 17 : bd == 2 ? v * 85 : v * 255; }
            } else if (ch < 3) { out[1] = out[2] = out[3] = s[0]; out[0] = ch == 2 ? s[st] : 255; }
            else { out[1] = s[0]; out[2] = s[st]; out[3] = s[2 * st]; out[0] = ch == 4 ? s[3 * st] : 255; }
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ GlowIcons */

/* 8 bit counts and values of depth bits in one stream */
static int unrle(const UBYTE *p, ULONG n, int depth, UBYTE *out, ULONG count)
{
    const UBYTE *end = p + n; UWORD acc = 0; int have = 0, c, i; UBYTE v = 0;
#define TAKE(to, k) { if (have < (k)) { if (p >= end) return 0; acc = acc << 8 | *p++; have += 8; } have -= (k); (to) = acc >> have & ((1 << (k)) - 1); }
    while (count) {
        TAKE(c, 8);
        if (c > 128) { TAKE(v, depth); for (i = 257 - c; i && count; i--, count--) *out++ = v; }
        else if (c < 128) for (i = c + 1; i && count; i--, count--) { TAKE(v, depth); *out++ = v; }
    }
    return 1;
}

static void copy(UBYTE *to, const UBYTE *from, ULONG n) { while (n--) *to++ = *from++; }

/* n colours of 3 bytes to A R G B */
static UBYTE *colours(void *ctx, const UBYTE *rgb, int n)
{
    UBYTE *p = d_alloc(ctx, 1024), *q = p; int i;
    if (!p) return 0;
    clear(p, 1024);
    for (i = 0; i < n; i++, q += 4) { q[0] = 255; q[1] = *rgb++; q[2] = *rgb++; q[3] = *rgb++; }
    for (; i < 256; i++, q += 4) q[0] = 255;
    return p;
}

static int glow(void *ctx, const UBYTE *x, ULONG len, struct Pic *pic)
{
    ULONG o = 12, end, n, w = 0, h = 0; int imag = 0, argb = 0; struct Pic a[2]; UBYTE *last = 0; int lastn = 0;
    if (len < 12 || !same(x, (const UBYTE *)"FORM", 4) || !same(x + 8, (const UBYTE *)"ICON", 4)) return 0;
    end = GET32(x + 4); end = end > len - 8 ? len : end + 8;
    for (; o + 8 <= end; o += 8 + n + (n & 1)) {
        const UBYTE *k = x + o, *c = k + 8;
        n = GET32(k + 4); if (n > end - o - 8) n = end - o - 8;
        if (same(k, (const UBYTE *)"FACE", 4) && n >= 2) { w = c[0] + 1; h = c[1] + 1; }
        else if (!w) continue;
        else if (same(k, (const UBYTE *)"IMAG", 4) && n >= 10 && imag < 2) {
            ULONG ncol = c[1] + 1, ni = GET16(c + 6) + 1UL, np = GET16(c + 8) + 1UL, all = w * h; UBYTE *pix; struct Pic *q = pic + imag; int depth = c[5];
            if (ni > n - 10) ni = n - 10;
            if (np > n - 10 - ni) np = n - 10 - ni;
            if (!(pix = d_alloc(ctx, all))) return 0;
            if (c[3] == 1) { if (depth < 1 || depth > 8 || !unrle(c + 10, ni, depth, pix, all)) break; }
            else if (ni < all) break; else copy(pix, c + 10, all);
            if (c[2] & 2) {
                const UBYTE *p = c + 10 + ni;
                if (!(last = d_alloc(ctx, 768))) return 0;
                lastn = ncol;
                if (c[4] == 1) { if (!unrle(p, np, 8, last, ncol * 3)) { last = 0; break; } }
                else if (np < ncol * 3) { last = 0; break; } else copy(last, p, ncol * 3);
            }
            if (!last || !(q->pal = colours(ctx, last, lastn))) break;
            if (c[2] & 1) clear(q->pal + c[0] * 4, 4);
            q->w = w; q->h = h; q->pix = pix; imag++;
        } else if (same(k, (const UBYTE *)"ARGB", 4) && n > 16 && argb < 2) {
            if (!(a[argb].pix = inflate(ctx, c + 10, n - 10, w * h * 4))) break;
            a[argb].w = w; a[argb].h = h; a[argb].pal = 0; argb++;
        }
    }
    if (!imag) { pic[0] = a[0]; if (argb > 1) pic[1] = a[1]; return argb; }
    return imag;
}

/* ------------------------------------------------------------------ NewIcons */

struct Seven { const UBYTE *s; ULONG acc; int n, zero; };
/* the next value of width bits of the line, -1 at its end: 7 bits for every character, runs of 0 for D1..FF. What is left over is lost */
static int seven(struct Seven *z, int width)
{
    while (z->n < width) {
        UBYTE c; int v = 0;
        if (z->zero) z->zero--;
        else {
            c = *z->s; if (!c) return -1; z->s++;
            if (c >= 0xD1) z->zero = c - 0xD1;
            else if (c >= 0xA1) v = c - 0x51;
            else if (c >= 0x20 && c <= 0x6F) v = c - 0x20;
            else return -1;
        }
        z->acc = z->acc << 7 | v; z->n += 7;
    }
    z->n -= width;
    return z->acc >> z->n & ((1 << width) - 1);
}

static const UBYTE *line(char **tt, int state, int nr)
{
    for (; *tt; tt++) { const UBYTE *t = (const UBYTE *)*tt; if (t[0] == 'I' && t[1] == 'M' && t[2] == '1' + state && t[3] == '=' && !nr--) return t + 4; }
    return 0;
}

static int newicon(void *ctx, char **tt, struct Pic *pic)
{
    int state, found = 0;
    for (state = 0; state < 2; state++) {
        const UBYTE *l = line(tt, state, 0); struct Seven z; ULONG w, h, ncol, i, all; int nr = 0, v, width = 1; UBYTE *rgb, *pix;
        if (!l) { if (!state) return 0; break; }
        for (i = 0; i < 5; i++) if (l[i] < 0x21) return found;
        w = l[1] - 0x21; h = l[2] - 0x21; ncol = ((ULONG)(l[3] - 0x21) << 6) + l[4] - 0x21; all = w * h;
        if (!w || !h || !ncol || ncol > 256 || !(rgb = d_alloc(ctx, 768)) || !(pix = d_alloc(ctx, all))) return found;
        z.s = l + 5; z.acc = z.n = z.zero = 0;
        for (i = 0; i < ncol * 3; ) {
            if ((v = seven(&z, 8)) >= 0) { rgb[i++] = v; continue; }
            if (*z.s || !(z.s = line(tt, state, ++nr))) return found;
            z.acc = z.n = z.zero = 0;
        }
        while (1UL << width < ncol) width++;
        for (i = 0; i < all; ) {
            /* the image begins on a line of its own */
            if (!i && nr >= 0) { if (!(z.s = line(tt, state, ++nr))) return found; z.acc = z.n = z.zero = 0; v = seven(&z, width); if (v < 0) return found; pix[i++] = v; continue; }
            if ((v = seven(&z, width)) >= 0) { pix[i++] = v; continue; }
            if (*z.s || !(z.s = line(tt, state, ++nr))) return found;
            z.acc = z.n = z.zero = 0;
        }
        if (!(pic[state].pal = colours(ctx, rgb, ncol))) return found;
        if (l[0] == 'B') clear(pic[state].pal, 4);
        pic[state].w = w; pic[state].h = h; pic[state].pix = pix; found++;
    }
    return found;
}

int d_decode(void *ctx, const UBYTE *data, ULONG len, char **tt, struct Pic *pic)
{
    int n; ULONG used;
    clear(pic, 2 * sizeof(*pic));
    if (len > 8 && same(data, sig, 8)) {
        if (!png(ctx, data, len, pic, &used)) return 0;
        return 1 + (used < len ? png(ctx, data + used, len - used, pic + 1, &used) : 0);
    }
    if (len && (n = glow(ctx, data, len, pic))) return n;
    return tt ? newicon(ctx, tt, pic) : 0;
}
