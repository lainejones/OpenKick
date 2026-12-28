/* SPDX-License-Identifier: MPL-2.0 */
/* DiskRepair and DiskDefrag: what PFS3 (pfs.c) and SFS (sfs.c) have in common. Included by diskrepair.c. Everything counts in sectors of 512 bytes, whatever the size of the file system's blocks. */

#define TOP (~0UL)
struct Item { ULONG id, up, at; UWORD off; BYTE type; UBYTE flags; };          /* a file or drawer: its number, its drawer (an index into nd), where its entry is */
static struct Item *nd; static ULONG nnd, mnd;
struct Info { UBYTE name[110], note[82]; ULONG size, over, prot; struct DateStamp date; };      /* name and note end with a 0; over: the size above 4 GB */
static const struct Other {
    const char *what;
    void (*run)(void);
    BOOL (*info)(ULONG i, struct Info *x);                              /* FALSE: the entry is no longer there */
    BOOL (*each)(ULONG i, BOOL (*f)(ULONG at, ULONG n));                /* the pieces of a file, in order, until f says FALSE */
    BOOL (*soft)(ULONG i, char *to);                                    /* where a soft link leads, up to 255 characters */
} *other;

static BOOL getn(ULONG k, ULONG n, void *to) { UBYTE *p = to; BOOL ok = TRUE; for (; n--; k++, p += 512) if (!get(k, (ULONG *)p)) ok = FALSE; return ok; }
static void putn(ULONG k, ULONG n, void *from) { UBYTE *p = from; Block b; for (; n--; k++, p += 512) if (!get(k, b) || memcmp(b, p, 512)) put(k, (ULONG *)p, -1); }
static BOOL peek(ULONG k, ULONG off, ULONG n, void *to)         /* n bytes from off on */
{
    UBYTE *p = to; Block b; BOOL ok = TRUE;
    for (k += off >> 9, off &= 511; n; k++, off = 0) { ULONG l = 512 - off < n ? 512 - off : n; if (!get(k, b)) ok = FALSE; CopyMem((UBYTE *)b + off, p, l); p += l; n -= l; }
    return ok;
}
static void sort(ULONG *a, LONG n) { LONG g, i, j; for (g = 1; g < n / 3; g = g * 3 + 1); for (; g; g /= 3) for (i = g; i < n; i++) { ULONG v = a[i]; for (j = i; j >= g && a[j - g] > v; j -= g) a[j] = a[j - g]; a[j] = v; } }
static ULONG addnode(ULONG id, ULONG up, ULONG at, ULONG off, LONG type)
{
    if (nnd == mnd) { ULONG m = mnd ? mnd * 2 : 512; struct Item *n = mem(m * sizeof(*n)); if (!n) return 0; if (nd) { CopyMem(nd, n, nnd * sizeof(*n)); FreeVec(nd); } nd = n; mnd = m; }
    nd[nnd].id = id; nd[nnd].up = up; nd[nnd].at = at; nd[nnd].off = off; nd[nnd].type = type; nd[nnd].flags = 0; return nnd++;
}
static char *npath(ULONG i)
{
    static char p[2][500]; static int which; static struct Info x; char *s = p[which ^= 1] + 499; int deep = 0, l;
    *s = 0;
    while (i != TOP && nd[i].up != TOP && deep++ < 60) {
        if (!other->info(i, &x)) strcpy((char *)x.name, "?");
        l = strlen((char *)x.name); if (s - p[which] < l + 2) break;
        if (*s) *--s = '/';
        s -= l; CopyMem(x.name, s, l); i = nd[i].up;
    }
    return *s ? s : "(root)";
}
static UBYTE upi(UBYTE c) { return (c >= 'a' && c <= 'z') || (c >= 224 && c <= 254 && c != 247) ? c - 32 : c; }
static BOOL samename(const UBYTE *a, const UBYTE *b) { while (*a && upi(*a) == upi(*b)) a++, b++; return !*a && !*b; }
static BOOL goodname(const UBYTE *n, ULONG l) { ULONG i; if (!l || l > 107) return FALSE; for (i = 0; i < l; i++) if (!n[i] || n[i] == '/' || n[i] == ':') return FALSE; return TRUE; }
/* the same name twice in a drawer: nd[from] to the end. f is called with the second one */
static void twice(ULONG from, void (*f)(ULONG))
{
    static struct Info x, y; ULONG n = nnd - from, i, j, *key;
    if (n < 2 || n > 65535 || !(key = mem(n * 4))) return;
    for (i = 0; i < n; i++) { ULONG h = 5381; UBYTE *s = x.name; other->info(from + i, &x); while (*s) h = h * 33 + upi(*s++); key[i] = h << 16 | i; }
    sort(key, n);
    for (i = 0; i < n; i++) for (j = i + 1; j < n && key[j] >> 16 == key[i] >> 16; j++) {
        ULONG a = from + (key[i] & 0xffff), b = from + (key[j] & 0xffff);
        if (other->info(a, &x) && other->info(b, &y) && samename(x.name, y.name)) { fault("%s: this name is there twice", npath(b)); f(b); }
    }
    FreeVec(key);
}

#include "pfs.c"
#include "sfs.c"

/* which of them is it? 0: OFS or FFS, or nothing that is known. asked: 'P' or 'S', when the user says so */
static ULONG envtype, envblock = 1;            /* what the drive is set up for */
static const struct Other *others(const ULONG *boot, char asked)
{
    Block b; ULONG t = boot[0] >> 8, i; if (asked) return asked == 'P' ? &pfs : &sfs;
    for (i = 0; i < 2; i++, t = envtype >> 8) {
        if (pfsid(t << 8)) return &pfs;
        if (t == 0x534653) return &sfs;
        if (t == 0x444f53) return 0;
        if (get(2, b) && pfsid(b[0]) && sane(b)) return &pfs;
        for (t = 1; t <= 64; t *= 2) if (get((total / t - 1) * t, b) && b[0] == 0x53465300 && b[13] == t * 512 && b[2] == total / t - 1) return &sfs;
    }
    return 0;
}
static void others_free(void)
{
    int i; void *p[] = { nd, pX, pD, pA, pI, pS, pT, pM, abk, taken, isdirn, refd, rmap, pl, sR, sB, sT, sC, sH, sp, ex, sn, copies, pool[0], pool[1], pool[2] };
    for (i = 0; i < (int)(sizeof(p) / sizeof(*p)); i++) FreeVec(p[i]);
}
