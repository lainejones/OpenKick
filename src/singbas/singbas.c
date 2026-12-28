/* SPDX-License-Identifier: MPL-2.0 */
/* Single precision without an FPU: IEEE 754, rounded to the nearest, to even in the middle.
 * Same results as a 68881, including denormals, infinities and "not a number" ($7FFFFFFF).
 * No instruction that a 68060 lacks: no 64 bit MULU.L or DIVU.L. With -m68000 (or -DSMALL_DIV, for the test on the PC) only the 16 bit ones. */
typedef unsigned int U;

#define INF  0x7F800000U
#define NAN  0x7FFFFFFFU
#define SIGN 0x80000000U

#ifdef __mc68000__
#define SMALL_DIV
static inline U mul16(U a, U b) { __asm__("mulu.w %1,%0" : "+d" (a) : "d" (b) : "cc"); return a; }
/* a / b with a rest, both in one register: a < b << 16 */
static inline U div16(U a, U b) { __asm__("divu.w %1,%0" : "+d" (a) : "d" (b) : "cc"); return a; }
#else
#define mul16(a, b) ((a) * (b))
#define div16(a, b) ((a) % (b) << 16 | (a) / (b))
#endif
#ifdef SMALL_DIV
/* 16 bits more of x / y: x < y, y has bit 31. The first guess, from y's upper half, is at most 2 too large */
static U digit(U *x, U y)
{
    U yh = y >> 16, a = *x, q, r, t;
    if (a >> 16 >= yh) { q = 0xFFFF; r = a - mul16(q, yh); }
    else { q = div16(a, yh); r = q >> 16; q &= 0xFFFF; }
    t = mul16(q, y & 0xFFFF);
    while (r < 0x10000 && r << 16 < t) { q--; t -= y & 0xFFFF; r += yh; }
    *x = (r << 16) - t;
    return q;
}
#endif

/* m: 1.x with its leading bit in bit 30 (any lower: it is moved up); bit 0 = something was lost below */
static U pack(U s, int e, U m)
{
    U r;
    if (!m) return s;
    while (!(m & 0x40000000)) { m <<= 1; e--; }
    if (e >= 255) return s | INF;
    if (e <= 0) {                               /* denormal */
        int n = 1 - e;
        if (n > 30) m = 1; else m = m >> n | ((m & ((1U << n) - 1)) != 0);
        e = 0;
    }
    r = m >> 7;
    m &= 0x7F;
    if (m > 0x40 || (m == 0x40 && (r & 1))) r++;
    return s | (e ? ((U)(e - 1) << 23) + r : r);        /* the leading bit, and a carry, go into the exponent */
}

/* splits a finite number that is not zero; the leading bit ends up in bit 30 */
static U open(U x, int *e)
{
    U m = (x & 0x7FFFFF) << 7;
    *e = (x >> 23) & 255;
    if (*e) return m | 0x40000000;
    *e = 1;
    while (!(m & 0x40000000)) { m <<= 1; --*e; }
    return m;
}

static U nan(U a, U b)          /* a 68881 passes one on, the first if there are two, as a quiet one */
{
    return ((a & 0x7FFFFFFF) > INF ? a : b) | 0x400000;
}
#define ISNAN(x) (((x) & 0x7FFFFFFF) > INF)

U s_add(U a, U b)
{
    U x = a & 0x7FFFFFFF, y = b & 0x7FFFFFFF, m, n, t;
    int e, f;
    if (x > INF || y > INF) return nan(a, b);
    if (x < y) { t = a; a = b; b = t; t = x; x = y; y = t; }
    if (x == INF) return y == INF && a != b ? NAN : a;
    if (!y) return x ? a : a & b;               /* -0 only from two of them */
    m = open(x, &e) >> 1;                       /* one bit of room for a carry */
    n = open(y, &f) >> 1;
    if ((f = e - f)) n = f > 30 ? 1 : n >> f | ((n & ((1U << f) - 1)) != 0);
    m = (a ^ b) & SIGN ? m - n : m + n;
    return m ? pack(a & SIGN, e + 1, m) : 0;
}

U s_mul(U a, U b)
{
    U x = a & 0x7FFFFFFF, y = b & 0x7FFFFFFF, s = (a ^ b) & SIGN, xh, xl, yh, yl, mid, lo, hi;
    int e, f;
    if (x > INF || y > INF) return nan(a, b);
    if (x == INF || y == INF) return x && y ? s | INF : NAN;
    if (!x || !y) return s;
    x = open(x, &e); y = open(y, &f);           /* bits 30-7 */
    xh = x >> 16; xl = x & 0xFFFF; yh = y >> 16; yl = y & 0xFFFF;
    lo = mul16(xl, yl);
    mid = mul16(xh, yl) + (lo >> 16);                 /* < 2^31 + 2^16 */
    hi = mul16(xl, yh);
    mid += hi;                                  /* < 2^32: both products are below 2^31 */
    hi = mul16(xh, yh) + (mid >> 16);                 /* 2^60 .. 2^62 over 2^32 */
    lo = (mid & 0xFFFF) | (lo & 0xFFFF);
    return pack(s, e + f - 127 + 2, hi | (lo != 0));    /* leading bit in 28 or 29 */
}

U s_div(U a, U b)
{
    U x = a & 0x7FFFFFFF, y = b & 0x7FFFFFFF, s = (a ^ b) & SIGN, q;
    int e, f;
    if (x > INF || y > INF) return nan(a, b);
    if (x == INF) return y == INF ? NAN : s | INF;
    if (y == INF) return s;
    if (!y) return x ? s | INF : NAN;
    if (!x) return s;
#ifdef SMALL_DIV
    x = open(x, &e); y = open(y, &f) << 1;      /* half of x / y, 32 bits of it */
    q = digit(&x, y) << 16; q |= digit(&x, y);
    return pack(s, e - f + 127, q >> 1 | (q & 1) | (x != 0));
#else
    int i;
    x = open(x, &e) >> 7; y = open(y, &f) >> 7; /* 24 bits each */
    q = 0;                                      /* 8 bits at a time: x stays below 2^32 */
    for (i = 0; i < 4; i++) { q = q << 8 | x / y; x = (x % y) << 8; }
    x >>= 2;                                    /* and 6 more: q = x / y * 2^30 */
    q = q << 6 | x / y;
    return pack(s, e - f + 127, q | (x % y != 0));
#endif
}

U s_flt(int i)
{
    U s = i < 0 ? SIGN : 0, m = i < 0 ? -(U)i : i;
    if (m & SIGN) return pack(s, 127 + 31, m >> 1 | (m & 1));
    return pack(s, 127 + 30, m);
}

int s_fix(U a)
{
    U x = a & 0x7FFFFFFF, m = (x & 0x7FFFFF) | 0x800000;
    int e = (int)(x >> 23) - 150;
    if (e >= 8) return a & SIGN ? 0x80000000 : 0x7FFFFFFF;
    if (e <= -24) return 0;
    m = e < 0 ? m >> -e : m << e;
    return a & SIGN ? -(int)m : (int)m;
}

static U whole(U a, U down)     /* down: the sign for which the size grows */
{
    U x = a & 0x7FFFFFFF, f;
    int e = (int)(x >> 23) - 127;
    if (e >= 23 || !x) return ISNAN(a) ? a | 0x400000 : a;
    if (e < 0) return (a & SIGN) == down ? down | 0x3F800000 : a & SIGN;
    f = 0x7FFFFFU >> e;
    if (!(a & f)) return a;
    if ((a & SIGN) == down) a += f;             /* the carry goes into the exponent, as it should */
    return a & ~f;
}
U s_floor(U a) { return whole(a, SIGN); }
U s_ceil(U a) { a = whole(a, 0); return a == SIGN ? 0 : a; }     /* never -0, like the original */
