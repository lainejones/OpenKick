/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: programs from files (LoadSeg and its like). Written from the autodocs, from the published description of the file format and from what 3.1's
 * library answers (tests/dosload.c), see docs/dos.md */
#include "dos.h"
#include <dos/doshunks.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define SysBase (*(struct ExecBase **)4)

/* glue.S: the caller's functions, with the registers they want */
LONG callread(LONG f, BPTR h, APTR buf, LONG n, struct DosLibrary *dos);
ULONG *callalloc(LONG f, ULONG size, ULONG flags);
void callfree(LONG f, APTR p, ULONG size);

#define BUFFER 4096
#define MARK 0xabcd             /* the second long of a program with overlays */
/* a hunk in memory: its size, the next one, the contents. As seen from the long with the next one: */
#define SIZE(h) ((h)[-1])
/* the first hunk of a program with overlays: */
enum { NEXT, JUMP, MAGIC, OFILE, OTABLE, OHUNKS, OGV, OLAST };

struct in { UBYTE *at, *end, *buf; LONG size; BPTR h; LONG read; struct DosLibrary *dos; BOOL bad; };

/* at least this much in the buffer; 0 at the end of the file */
static BOOL need(struct in *f, LONG n)
{
    LONG have = f->end - f->at, r;
    if (have >= n) return 1;
    if (have) CopyMem(f->at, f->buf, have);
    f->at = f->buf; f->end = f->buf + have;
    while (f->end - f->buf < n) {
        r = callread(f->read, f->h, f->end, f->size - (f->end - f->buf), f->dos);
        if (r <= 0) { if (r < 0) f->bad = 1; else seterr(ERROR_BAD_HUNK); return 0; }
        f->end += r;
    }
    return 1;
}

/* 0 at the end of the file, and f->bad */
static ULONG get(struct in *f) { ULONG *p; if (!need(f, 4)) { f->bad = 1; return 0; } p = (ULONG *)f->at; f->at += 4; return *p; }

/* large pieces go straight to their place. to = 0: skip */
static BOOL take(struct in *f, UBYTE *to, ULONG n)
{
    while (n) {
        ULONG k = f->end - f->at; LONG r;
        if (!k && to && n >= f->size) {
            r = callread(f->read, f->h, to, n, f->dos);
            if (r <= 0) { if (!r) seterr(ERROR_BAD_HUNK); f->bad = 1; return 0; }
            to += r; n -= r; continue;
        }
        if (!k) { if (!need(f, 1)) { f->bad = 1; return 0; } continue; }
        if (k > n) k = n;
        if (to) { CopyMem(f->at, to, k); to += k; }
        f->at += k; n -= k;
    }
    return 1;
}

static void clear(UBYTE *p, ULONG n)       /* n and p in whole longs */
{
    ULONG *l = (ULONG *)p, k;
    for (n >>= 2, k = n >> 3; k; k--) { *l++ = 0; *l++ = 0; *l++ = 0; *l++ = 0; *l++ = 0; *l++ = 0; *l++ = 0; *l++ = 0; }
    for (n &= 7; n; n--) *l++ = 0;
}

/* the relocations of the hunk h, longs or words */
static BOOL relocs(struct in *f, ULONG *h, ULONG *table, LONG lo, LONG room, BOOL small, BOOL rel)
{
    UBYTE *base = (UBYTE *)(h + 1); ULONG most = SIZE(h) - 8, words = 0;
    most = most >= 4 ? most - 4 : 0;
    for (;;) {
        ULONG n, to, add;
        if (small) { if (!need(f, 2)) return 0; n = *((UWORD *)f->at); f->at += 2; words++; } else { n = get(f); if (f->bad) return 0; }
        if (!n) break;
        if (small) { if (!need(f, 2)) return 0; to = *((UWORD *)f->at); f->at += 2; words += n + 1; } else { to = get(f); if (f->bad) return 0; }
        if (to >= room || !table[to] || SIZE(h) < 12) return 0;
        add = (ULONG)BADDR(table[to]) + 4;
        while (n) {
            LONG k; ULONG o;
            if (!need(f, small ? 2 : 4)) return 0;
            k = (f->end - f->at) >> (small ? 1 : 2);
            if (k > n) k = n;
            n -= k;
            if (small) {
                UWORD *q = (UWORD *)f->at;
                do { o = *q++; if (o > most || o & 1) return 0; *(ULONG *)(base + o) += rel ? add - (ULONG)(base + o) : add; } while (--k);
                f->at = (UBYTE *)q;
            } else {
                ULONG *q = (ULONG *)f->at;
                do { o = *q++; if (o > most || (UBYTE)o & 1) return 0; *(ULONG *)(base + o) += add; } while (--k);
                f->at = (UBYTE *)q;
            }
        }
    }
    if (words & 1) { if (!need(f, 2)) return 0; f->at += 2; }
    return 1;
}

static void unload(BPTR s, LONG ff) { while (s) { ULONG *h = BADDR(s); s = h[NEXT]; callfree(ff, h - 1, SIZE(h)); } }

/* func: Read(), AllocMem() and FreeMem(). table: the hunks of the program that this is a part of, or 0.
 * The answer is negative when the file must stay open: more of the program follows */
BPTR o_InternalLoadSeg(BPTR file, BPTR hunks, LONG *func, LONG *stack, struct DosLibrary *DOSBase)
{
    struct in f; ULONG *table = BADDR(hunks), *own = 0, *cur = 0, *last = 0, v, n; ULONG small[64]; LONG lo, hi, i, room, err; BPTR first = 0; BOOL have = 0, any = 0, more = 0;
    f.size = BUFFER;
    if (!(f.buf = AllocMem(BUFFER, MEMF_PUBLIC))) { f.buf = (UBYTE *)small; f.size = sizeof(small); }
    f.at = f.end = f.buf; f.h = file; f.read = func[0]; f.dos = DOSBase; f.bad = 0;
    seterr(0);
    if (get(&f) != HUNK_HEADER) { if (!f.bad || IoErr() == ERROR_BAD_HUNK) seterr(ERROR_OBJECT_WRONG_TYPE); goto out; }
    if (get(&f)) goto wrong;                                    /* names of libraries: never came to be */
    n = get(&f); lo = get(&f); hi = get(&f);
    if (f.bad) goto out;
    if (table) room = (SIZE(table) - 8) >> 2;
    else {
        if (n > 0x100000) { seterr(ERROR_NO_FREE_STORE); goto out; }
        room = n; v = n * 4 + 8;
        if (!(own = callalloc(func[1], v, MEMF_PUBLIC))) { seterr(ERROR_NO_FREE_STORE); goto out; }
        *own++ = v; table = own; clear((UBYTE *)table, v - 4);
    }
    if (lo < 0 || hi < lo || hi >= room) goto wrong;
    for (i = lo; i <= hi; i++) {
        ULONG flags;
        v = get(&f); flags = MEMF_PUBLIC | (v >> 30 == 1 ? MEMF_CHIP : v >> 30 == 2 ? MEMF_FAST : 0);
        if (v >> 30 == 3) flags = get(&f);
        if (f.bad) goto out;
        v &= 0x3fffffff;
        if (v > 0x1fffffff || !(cur = callalloc(func[1], v * 4 + 8, flags))) { seterr(ERROR_NO_FREE_STORE); goto out; }
        *cur++ = v * 4 + 8; *cur = 0; table[i] = MKBADDR(cur);
        if (last) *last = MKBADDR(cur); else first = MKBADDR(cur);
        last = cur;
    }
    for (i = lo;;) {
        ULONG type = get(&f);
        if (f.bad) {
            f.bad = 0; if (IoErr() != ERROR_BAD_HUNK) goto out;
            if (have || !any) goto wrong;
            for (; i <= hi; i++) { cur = BADDR(table[i]); clear((UBYTE *)(cur + 1), SIZE(cur) - 8); }   /* hunks at the end may be missing */
            break;
        }
        if (type & 0x20000000) type = HUNK_DEBUG;               /* the ones that are only for those who know them */
        type &= 0x1fffffff;
        if (have && (type == HUNK_CODE || type == HUNK_DATA || type == HUNK_BSS || type == HUNK_OVERLAY || type == HUNK_BREAK)) { have = 0; i++; }
        if (i > hi) {                                           /* all there. 3.1 wants nothing behind it, we do not look */
            if (type == HUNK_END) continue;
            if (type == HUNK_BREAK) more = 1;
            if (type != HUNK_OVERLAY || !own) break;
            n = get(&f); cur = BADDR(first); v = n * 4 + 8;
            if (f.bad || lo || n > 0x100000 || SIZE(cur) < OLAST * 4 + 4) goto wrong;
            if (!(last = callalloc(func[1], v, MEMF_PUBLIC))) { seterr(ERROR_NO_FREE_STORE); goto out; }
            *last++ = v;
            if (!take(&f, (UBYTE *)last, v - 4)) { callfree(func[2], last - 1, v); goto out; }
            cur[OFILE] = file; cur[OTABLE] = (ULONG)last; cur[OHUNKS] = MKBADDR(table); cur[OGV] = (ULONG)DOSBase->dl_GV;
            own = 0; more = 1;
            break;
        }
        cur = BADDR(table[i]);
        switch (type) {
        case HUNK_CODE: case HUNK_DATA: case HUNK_BSS:
            n = (get(&f) & 0x3fffffff) << 2; v = SIZE(cur) - 8;
            if (f.bad || n > v) goto wrong;
            if (type == HUNK_BSS) n = 0;
            if (n && !take(&f, (UBYTE *)(cur + 1), n)) goto out;
            clear((UBYTE *)(cur + 1) + n, v - n);
            have = any = 1;
            break;
        case HUNK_RELOC32: case HUNK_RELOC32SHORT: case HUNK_DREL32: case HUNK_RELRELOC32:
            if (!have && type == HUNK_RELOC32) { if (get(&f) || f.bad) goto wrong; break; }
            if (!have || !relocs(&f, cur, table, lo, room, type != HUNK_RELOC32, type == HUNK_RELRELOC32)) goto wrong;
            break;
        case HUNK_SYMBOL:
            while ((n = get(&f) & 0xffffff)) if (!take(&f, 0, n * 4 + 4)) goto out;
            if (f.bad) goto out;
            break;
        case HUNK_NAME: case HUNK_DEBUG:
            n = get(&f) & 0x3fffffff;
            if (f.bad || !take(&f, 0, n * 4)) goto out;
            break;
        case HUNK_END:
            if (have) { have = 0; i++; }
            break;
        default: goto wrong;
        }
    }
    seterr(0);
    goto done;
wrong:
    seterr(ERROR_BAD_HUNK);
out:
    err = IoErr();
    if (first && !own) for (i = lo; i <= hi; i++) table[i] = 0;
    unload(first, func[2]); first = 0; seterr(err);
done:
    err = IoErr();
    if (own) callfree(func[2], own - 1, own[-1]);
    if (f.size == BUFFER) FreeMem(f.buf, BUFFER);
    if (first) CacheClearU();
    seterr(err);
    return more ? -first : first;
}

/* does it have overlays, and are the file and the tables ours? */
static BOOL overlaid(ULONG *h)
{
    ULONG *t;
    if (SIZE(h) < OLAST * 4 + 4 || h[MAGIC] != MARK || !h[OFILE] || !h[OTABLE] || h[OTABLE] & 1) return 0;
    t = BADDR(h[OHUNKS]);
    return t && TypeOfMem(t) && TypeOfMem((APTR)h[OTABLE]) && t[0] == MKBADDR(h);
}

LONG o_InternalUnLoadSeg(BPTR s, LONG ff, struct DosLibrary *DOSBase)
{
    ULONG *h = BADDR(s), *t;
    if (!s) return 0;
    if (overlaid(h)) {
        Close(h[OFILE]);
        t = BADDR(h[OHUNKS]); callfree(ff, t - 1, SIZE(t));
        t = (ULONG *)h[OTABLE]; callfree(ff, t - 1, SIZE(t));
    }
    unload(s, ff);
    return DOSTRUE;
}

/* calls go through the vectors, somebody may have changed them */
#define VECTOR(lib, off) ((LONG)(lib) - (off))
LONG o_UnLoadSeg(BPTR s, struct DosLibrary *DOSBase) { return o_InternalUnLoadSeg(s, VECTOR(SysBase, 210), DOSBase); }

/* without a name: a part of a program with overlays, from the file where it stands */
BPTR o_LoadSeg(STRPTR name, BPTR hunks, BPTR file, struct DosLibrary *DOSBase)
{
    LONG func[3], e, stack = 0; BPTR s;
    func[0] = VECTOR(DOSBase, 42); func[1] = VECTOR(SysBase, 198); func[2] = VECTOR(SysBase, 210);
    if (name) { hunks = 0; if (!(file = Open(name, MODE_OLDFILE))) return 0; }
    s = o_InternalLoadSeg(file, hunks, func, &stack, DOSBase);
    if (s < 0) { s = -s; if (name && SIZE((ULONG *)BADDR(s)) >= OLAST * 4 + 4 && ((ULONG *)BADDR(s))[OFILE] == file) return s; }
    if (name) { e = IoErr(); Close(file); seterr(e); }
    return s;
}
BPTR o_NewLoadSeg(STRPTR name, struct TagItem *tags, struct DosLibrary *DOSBase) { return LoadSeg(name); }
