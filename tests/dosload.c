/* SPDX-License-Identifier: MPL-2.0 */
/* dosload GROUP... [SEED COUNT] - LoadSeg() and its like, with program files made here. Run by tests/dostest.py.
 * Groups: load cut inner over rload lspeed */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/doshunks.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern struct ExecBase *SysBase;
static ULONG seed = 1; static int count = 200;
static ULONG rnd(ULONG n) { seed = seed * 1103515245 + 12345; return (seed >> 12 & 0xfffff) % n; }

#define END 0xdeaddead
#define NOP2 0x4e714e71
#define H HUNK_HEADER, 0
#define SHORTS(a, b) ((ULONG)(a) << 16 | (b))
static struct { char *n; ULONG f[40]; } files[] = {
    { "one", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0x11111111, 0x22222222, HUNK_END, END } },
    { "empty file", { END } }, { "not one", { 0x12345678, 1, 2, 3, END } }, { "text", { 0x48656c6c, 0x6f0a0a0a, END } }, { "only a header", { H, 1, 0, 0, 2, END } }, { "no end", { H, 1, 0, 0, 2, HUNK_CODE, 2, 1, 2, END } },
    { "hunk for no hunks", { H, 0, 0, 0, END } }, { "size 0", { H, 1, 0, 0, 0, HUNK_CODE, 0, HUNK_END, END } }, { "bss", { H, 1, 0, 0, 5, HUNK_BSS, 5, HUNK_END, END } }, { "bss, smaller", { H, 1, 0, 0, 5, HUNK_BSS, 3, HUNK_END, END } },
    { "more room than data", { H, 1, 0, 0, 6, HUNK_CODE, 2, 0x11111111, 0x22222222, HUNK_END, END } }, { "more data than room", { H, 1, 0, 0, 1, HUNK_CODE, 3, 1, 2, 3, HUNK_END, END } },
    { "three", { H, 3, 0, 2, 2, 1, 4, HUNK_CODE, 2, 4, 0, HUNK_RELOC32, 1, 1, 0, 1, 2, 4, 0, HUNK_END, HUNK_DATA, 1, 0, HUNK_RELOC32, 1, 0, 0, 0, HUNK_END, HUNK_BSS, 4, HUNK_END, END } },
    { "chip", { H, 2, 0, 1, 0x40000002, 2, HUNK_CODE, 2, 1, 2, HUNK_END, HUNK_DATA, 2, 3, 4, HUNK_END, END } }, { "fast", { H, 1, 0, 0, 0x80000002, HUNK_CODE, 2, 1, 2, HUNK_END, END } }, { "chip in the hunk only", { H, 1, 0, 0, 2, HUNK_CODE | 0x40000000, 2, 1, 2, HUNK_END, END } },
    { "own attributes", { H, 1, 0, 0, 0xc0000002, MEMF_CHIP | MEMF_PUBLIC, HUNK_CODE, 2, 1, 2, HUNK_END, END } }, { "impossible attributes", { H, 1, 0, 0, 0xc0000002, 0x4000 | MEMF_PUBLIC, HUNK_CODE, 2, 1, 2, HUNK_END, END } },
    { "short relocs", { H, 2, 0, 1, 2, 1, HUNK_CODE, 2, 0, 0, HUNK_RELOC32SHORT, SHORTS(2, 1), SHORTS(0, 4), SHORTS(0, 0), HUNK_END, HUNK_DATA, 1, 9, HUNK_END, END } }, { "short relocs, padded", { H, 2, 0, 1, 2, 1, HUNK_CODE, 2, 0, 0, HUNK_RELOC32SHORT, SHORTS(1, 1), SHORTS(4, 0), HUNK_END, HUNK_DATA, 1, 9, HUNK_END, END } },
    { "short relocs, 1015", { H, 2, 0, 1, 2, 1, HUNK_CODE, 2, 0, 0, HUNK_DREL32, SHORTS(1, 1), SHORTS(4, 0), HUNK_END, HUNK_DATA, 1, 9, HUNK_END, END } }, { "relative relocs", { H, 2, 0, 1, 2, 1, HUNK_CODE, 2, 0, 0, HUNK_RELRELOC32, SHORTS(1, 1), SHORTS(4, 0), HUNK_END, HUNK_DATA, 1, 9, HUNK_END, END } }, { "relative relocs, to itself", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_RELRELOC32, SHORTS(1, 0), SHORTS(4, 0), HUNK_END, END } },
    { "relocs to no hunk", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_RELOC32, 1, 1, 0, 0, HUNK_END, END } }, { "relocs, none", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_RELOC32, 0, HUNK_END, END } }, { "relocs before the code", { H, 1, 0, 0, 2, HUNK_RELOC32, 0, HUNK_CODE, 2, 0, 0, HUNK_END, END } },
    { "reloc16", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_RELOC16, 0, HUNK_END, END } }, { "reloc8", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_RELOC8, 0, HUNK_END, END } }, { "drel16", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_DREL16, 0, HUNK_END, END } }, { "1022", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, 1022, 0, HUNK_END, END } }, { "ext", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_EXT, 0, HUNK_END, END } },
    { "names, symbols, debug", { H, 1, 0, 0, 2, HUNK_NAME, 1, 0x61000000, HUNK_CODE, 2, 1, 2, HUNK_SYMBOL, 1, 0x62000000, 4, 0, HUNK_DEBUG, 2, 5, 6, HUNK_END, END } }, { "unit", { HUNK_UNIT, 0, HUNK_CODE, 1, 1, HUNK_END, END } }, { "unit inside", { H, 1, 0, 0, 2, HUNK_UNIT, 0, HUNK_CODE, 2, 1, 2, HUNK_END, END } }, { "debug first", { H, 1, 0, 0, 2, HUNK_DEBUG, 1, 7, HUNK_CODE, 2, 1, 2, HUNK_END, END } },
    { "unknown", { H, 1, 0, 0, 2, 1040, 1, 7, HUNK_CODE, 2, 1, 2, HUNK_END, END } }, { "unknown, advisory", { H, 1, 0, 0, 2, 1040 | 0x20000000, 1, 7, HUNK_CODE, 2, 1, 2, HUNK_END, END } }, { "code, advisory", { H, 1, 0, 0, 2, HUNK_CODE | 0x20000000, 2, 1, 2, HUNK_END, END } }, { "lib", { HUNK_LIB, 1, 0, HUNK_END, END } },
    { "no end between", { H, 2, 0, 1, 1, 1, HUNK_CODE, 1, 1, HUNK_DATA, 1, 2, HUNK_END, END } }, { "only an end", { H, 2, 0, 1, 1, 1, HUNK_END, HUNK_DATA, 1, 2, HUNK_END, END } }, { "end twice", { H, 2, 0, 1, 1, 1, HUNK_CODE, 1, 1, HUNK_END, HUNK_END, HUNK_DATA, 1, 2, HUNK_END, END } }, { "one hunk too few", { H, 2, 0, 1, 1, 1, HUNK_CODE, 1, 1, HUNK_END, END } }, { "one hunk too many", { H, 1, 0, 0, 1, HUNK_CODE, 1, 1, HUNK_END, HUNK_CODE, 1, 2, HUNK_END, END } },
    { "something behind", { H, 1, 0, 0, 1, HUNK_CODE, 1, 1, HUNK_END, 0x33333333, END } }, { "break behind", { H, 1, 0, 0, 1, HUNK_CODE, 1, 1, HUNK_END, HUNK_BREAK, END } }, { "table larger", { H, 5, 0, 1, 1, 1, HUNK_CODE, 1, 1, HUNK_END, HUNK_DATA, 1, 2, HUNK_END, END } }, { "library name", { HUNK_HEADER, 1, 0x61000000, 0, 1, 0, 0, 1, HUNK_CODE, 1, 1, HUNK_END, END } }, { "header twice", { H, 1, 0, 0, 1, H, 1, 0, 0, 1, HUNK_CODE, 1, 1, HUNK_END, END } },
    { "large hunk that is not there", { H, 1, 0, 0, 0x3000000, HUNK_CODE, 1, 1, HUNK_END, END } }, { "code cut off", { H, 1, 0, 0, 4, HUNK_CODE, 4, 1, 2, END } }, { "relocs cut off", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_RELOC32, 5, 0, 4, END } }, { "reloc at an odd place", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_RELOC32, 1, 0, 2, 0, HUNK_END, END } }, { "relocs in two", { H, 1, 0, 0, 2, HUNK_CODE, 2, 0, 0, HUNK_RELOC32, 1, 0, 4, 0, HUNK_RELOC32, 1, 0, 0, 0, HUNK_END, END } }, { 0 } };
#define N(f) ({ int n_ = 0; while ((f)[n_] != END) n_++; n_; })

static LONG ULS(BPTR s) { register LONG d1 __asm("d1") = s; register struct DosLibrary *a6 __asm("a6") = DOSBase; register LONG d0 __asm("d0"); __asm volatile("jsr a6@(-156:W)" : "=r"(d0), "+r"(d1) : "r"(a6) : "a0", "a1", "cc", "memory"); return d0; }
static void save(ULONG *f, int n) { BPTR h = Open("RAM:prog", MODE_NEWFILE); Write(h, f, n * 4); Close(h); }
static LONG room(void) { return AvailMem(MEMF_ANY); }
/* the contents: a long that points into a hunk says so */
static void show(BPTR s, int all)
{
    ULONG *h[40]; int n = 0, i, k; for (; s && n < 40; s = h[n - 1][0]) h[n++] = BADDR(s);
    printf("   %d hunks\n", n);
    for (i = 0; i < n; i++) {
        LONG size = h[i][-1]; printf("   %d: size %ld %s rest %d:", i, size, TypeOfMem(h[i]) & MEMF_CHIP ? "chip" : "fast", ((ULONG)h[i] & 7));
        for (k = 1; k < size / 4 - 1 && k < all; k++) { ULONG v = h[i][k]; int j; for (j = 0; j < n; j++) if (v >= (ULONG)(h[j] + 1) && v < (ULONG)(h[j] + 1) + 8) break; if (j < n) printf(" h%d%+ld", j, (LONG)(v - (ULONG)(h[j] + 1))); else printf(" %lx", v); }
        printf("\n");
    }
}
static BPTR LS(void) { SetIoErr(77); return LoadSeg("RAM:prog"); }
static void one(char *what, ULONG *f, int n, int all)
{
    BPTR s; LONG e, m, r; save(f, n); s = LS(); if (s) ULS(s);
    m = room(); s = LS(); e = IoErr(); printf("%s: %s err %ld\n", what, s ? "yes" : "no", e); if (s) { show(s, all); SetIoErr(77); r = ULS(s); printf("   UnLoadSeg %ld err %ld\n", r, IoErr()); } m -= room(); if (m) printf("   %ld bytes lost\n", m); fflush(stdout);
}
static void load(void)
{
    one("one", files[0].f, N(files[0].f), 12);
    SetIoErr(77); printf("no file: %ld", LoadSeg("RAM:nosuch")); printf(" err %ld\n", IoErr()); SetIoErr(77); printf("a drawer: %ld", LoadSeg("RAM:T")); printf(" err %ld\n", IoErr()); SetIoErr(77); printf("UnLoadSeg 0: %ld", ULS(0)); printf(" err %ld\n", IoErr()); SetIoErr(77); printf("NewLoadSeg: %d", NewLoadSeg("RAM:prog", 0) != 0); printf(" err %ld\n", IoErr()); SetIoErr(77); printf("NewLoadSeg: %d", NewLoadSeg("RAM:nosuch", 0) != 0); printf(" err %ld\n", IoErr());
}
/* every length of a good file */
static ULONG *named(char *n) { int i; for (i = 0; strcmp(files[i].n, n); i++) ; return files[i].f; }
static void cut(void) { static char *w[] = { "three", "short relocs", "names, symbols, debug", 0 }; int i, k; for (i = 0; w[i]; i++) { ULONG *f = named(w[i]); int n = N(f); for (k = 0; k < n; k++) if (k != (i == 0 ? 8 : i == 1 ? 7 : 6) && (i < 2 || k != 9)) { char b[60]; sprintf(b, "%s, %d longs", w[i], k); one(b, f, k, 0); } } 
    { ULONG *f = named("three"); BPTR h; for (i = 1; i < 4; i++) { BPTR s; h = Open("RAM:prog", MODE_NEWFILE); Write(h, f, N(f) * 4 - 40 - i); Close(h); s = LS(); printf("%d bytes less: %d err %ld\n", i, s != 0, IoErr()); if (s) ULS(s); } } }

/* ---- InternalLoadSeg() with functions of our own ---- */
static int quiet, failalloc, nalloc;
LONG c_read(BPTR h, APTR b, LONG n) { LONG r = Read(h, b, n); if (!quiet) printf(" R%ld=%ld", n, r); return r; }
APTR c_alloc(ULONG n, ULONG f) { APTR p = ++nalloc == failalloc ? 0 : AllocMem(n, f); if (!quiet) printf(" A%ld:%lx%s", n, f, p ? "" : "=0"); if (p && !(f & MEMF_CLEAR)) memset(p, 0x55, n); return p; }
void c_free(APTR p, ULONG n) { if (!quiet) printf(" F%ld", n); FreeMem(p, n); }
extern void a_read(void), a_alloc(void), a_free(void);
__asm("_a_read: movem.l d2-d7/a2-a6,-(sp)\n move.l d3,-(sp)\n move.l d2,-(sp)\n move.l d1,-(sp)\n jsr _c_read\n lea 12(sp),sp\n movem.l (sp)+,d2-d7/a2-a6\n rts\n"
      "_a_alloc: movem.l d2-d7/a2-a6,-(sp)\n move.l d1,-(sp)\n move.l d0,-(sp)\n jsr _c_alloc\n addq.l #8,sp\n movem.l (sp)+,d2-d7/a2-a6\n rts\n"
      "_a_free: movem.l d2-d7/a2-a6,-(sp)\n move.l d0,-(sp)\n move.l a1,-(sp)\n jsr _c_free\n addq.l #8,sp\n movem.l (sp)+,d2-d7/a2-a6\n rts\n");
static LONG funcs[3], stk;
static BPTR ils(BPTR h, BPTR table) { funcs[0] = (LONG)a_read; funcs[1] = (LONG)a_alloc; funcs[2] = (LONG)a_free; stk = 4321; return InternalLoadSeg(h, table, funcs, &stk); }
static void inner(void)
{
    int i, k; for (i = 0; files[i].n; i++) for (k = 0; strcmp(files[i].n, "more data than room") && strcmp(files[i].n, "only a header") && !strstr(files[i].n, "behind") && strcmp(files[i].n, "code, advisory") && strcmp(files[i].n, "one hunk too many") && strcmp(files[i].n, "reloc at an odd place") && k < (i == 12 ? 7 : 1); k++) { BPTR h, s; LONG e; if (i == 12) printf("allocation %d fails, ", k); save(files[i].f, N(files[i].f)); h = Open("RAM:prog", MODE_OLDFILE); nalloc = 0; failalloc = k; printf("%s:", files[i].n); SetIoErr(77); s = ils(h, 0); e = IoErr(); printf("\n   %s err %ld stack %ld at %ld\n", s ? s < 0 ? "negative" : "yes" : "no", e, stk, Seek(h, 0, 0)); if (s > 0) { printf("  "); SetIoErr(77); e = InternalUnLoadSeg(s, (void (*)())a_free); printf("\n   unloaded %ld err %ld\n", e, IoErr()); } Close(h); fflush(stdout); }
    printf("0: %ld\n", (LONG)InternalUnLoadSeg(0, (void (*)())a_free)); failalloc = 0;
}
/* ---- overlays: the root stays in a file that stays open ---- */
static ULONG root[] = { H, 4, 0, 1, 8, 2, HUNK_CODE, 8, NOP2, 0xabcd, 0x51515151, 0x52525252, 0x53535353, 0x54545454, 0x55555555, 0x56565656, HUNK_END, HUNK_DATA, 2, 1, 2, HUNK_RELOC32, 1, 0, 0, 0, HUNK_END,
    HUNK_OVERLAY, 9, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, HUNK_BREAK, H, 4, 2, 3, 2, 1, HUNK_CODE, 2, 0, 7, HUNK_RELOC32, 1, 1, 0, 1, 3, 4, 0, HUNK_END, HUNK_DATA, 1, 0x99, HUNK_RELOC32, 1, 0, 0, 0, HUNK_END, HUNK_BREAK, END };
static void node(ULONG *h)
{
    int i; struct FileHandle *f = BADDR(h[3]); ULONG *t = (ULONG *)h[4], *q = BADDR(h[5]);
    printf("   first: %lx %lx file %d table %lx? hunks %lx? gv %d then %lx %lx\n", h[1], h[2], TypeOfMem(f) && f->fh_Type != 0, h[4] == 0x52525252 ? h[4] : 0, h[5] == 0x53535353 ? h[5] : 0, h[6] == (ULONG)DOSBase->dl_GV, h[7], h[8]);
    if (TypeOfMem(t)) { printf("   table, before %lx:", t[-1]); for (i = 0; i < 10; i++) printf(" %lx", t[i]); printf("\n"); }
    if (TypeOfMem(q)) { printf("   hunks, before %lx:", q[-1]); for (i = 0; i < 6; i++) { ULONG *x = BADDR(q[i]); printf(" %s", !q[i] ? "0" : x == h ? "first" : x == BADDR(h[0]) ? "second" : TypeOfMem(x) ? "other" : "?"); } printf("\n"); }
}
static LONG ls3(LONG a, LONG b, LONG c) { register LONG d1 __asm("d1") = a; register LONG d2 __asm("d2") = b; register LONG d3 __asm("d3") = c; register struct DosLibrary *a6 __asm("a6") = DOSBase; register LONG d0 __asm("d0"); __asm volatile("jsr a6@(-150:W)" : "=r"(d0), "+r"(d1) : "r"(d2), "r"(d3), "r"(a6) : "a0", "a1", "cc", "memory"); return d0; }
static void over(void)
{
    int k; for (k = 0; k < 4; k++) {
        ULONG *h; BPTR s, t, f; LONG e, m; static LONG tab[1]; if (k == 1) root[9] = 0x1234; if (k == 2) root[9] = 0xabcd; m = 0; if (k == 3) { root[6] = 3; } save(root, N(root)); printf("== %s\n", k == 0 ? "overlay" : k == 1 ? "without the mark" : k == 2 ? "again" : "small");
        if (k == 3) break; (void)tab;
        SetIoErr(77); s = LS(); e = IoErr(); printf("LoadSeg: %s err %ld\n", s ? "yes" : "no", e); if (!s) continue; show(s, 3); h = BADDR(s); node(h); if (k == 1) { ULS(s); continue; }
        f = h[3]; printf("   at %ld\n", Seek(f, 42 * 4, -1));
        SetIoErr(77); t = ls3(0, h[5], f); e = IoErr(); printf("LoadSeg of a part: %s err %ld\n", t ? "yes" : "no", e); if (t) show(t, 3); node(h); printf("   at %ld\n", Seek(f, 0, 0));
        if (t) printf("unload the part %ld\n", (LONG)ULS(t)); if (k == 2) { Seek(f, 42 * 4, -1); quiet = 0; printf("inner:"); SetIoErr(77); t = ils(f, h[5]); printf("\n   %s err %ld\n", t ? t < 0 ? "negative" : "yes" : "no", IoErr()); if (t > 0) { show(t, 3); InternalUnLoadSeg(t, (void (*)())a_free); printf("\n"); } }
        SetIoErr(77); printf("UnLoadSeg %ld", (LONG)ULS(s)); printf(" err %ld, deleted %ld\n", IoErr(), DeleteFile("RAM:prog"));
        if (k == 0) { int z; for (z = 0; z < 2; z++) { save(root, N(root)); if (z) { m = room(); } s = LS(); ULS(s); if (z) printf("lost %ld\n", m - room()); }
            f = Open("RAM:prog", MODE_OLDFILE); printf("inner:"); SetIoErr(77); s = ils(f, 0); printf("\n   %s err %ld at %ld\n", s ? s < 0 ? "negative" : "yes" : "no", IoErr(), Seek(f, 0, 0)); if (s) { if (s < 0) s = -s; show(s, 3); node(BADDR(s)); printf("  "); e = InternalUnLoadSeg(s, (void (*)())a_free); printf("\n   unloaded %ld, deleted %ld\n", e, DeleteFile("RAM:prog")); } }
    }
}
/* good programs, made by chance. Every long is relocated once, or the answer depends on the place in memory */
#define SPOT ({ do z0 = rnd(d); while (used[z0]); used[z0] = 1; body[z0] = rnd(8); z0 * 4; })
static void rload(void)
{
    static ULONG f[4000]; int i, z0; static char used[256]; ULONG *body; for (i = 0; i < count; i++) { int n = 0, k, h = 1 + rnd(6), size[8]; char w[20]; f[n++] = HUNK_HEADER; f[n++] = 0; f[n++] = h; f[n++] = 0; f[n++] = h - 1; for (k = 0; k < h; k++) { size[k] = rnd(3) ? rnd(12) : 61 + rnd(150); f[n++] = size[k] | (rnd(5) ? 0 : 0x40000000); }
        for (k = 0; k < h; k++) { int j, t = rnd(3), d = rnd(4) || t == 2 ? size[k] : size[k] ? 1 + rnd(size[k]) : 0; if (rnd(8) == 0) { f[n++] = HUNK_DEBUG; f[n++] = 1; f[n++] = 5; } f[n++] = t == 0 ? HUNK_CODE : t == 1 ? HUNK_DATA : HUNK_BSS; f[n++] = d; body = f + n; memset(used, 0, 256); if (t < 2) for (j = 0; j < d; j++) f[n++] = rnd(100);
            if (t < 2 && d > 60) { int again = 1 + rnd(2); while (again--) { int s = rnd(3), c; if (s < 2) { f[n++] = HUNK_RELOC32; do { c = 1 + rnd(4); f[n++] = c; f[n++] = rnd(h); while (c--) f[n++] = SPOT; } while (rnd(2)); f[n++] = 0; } else { UWORD *u = (UWORD *)&f[n + 1]; int z = 0; f[n++] = rnd(2) ? HUNK_RELOC32SHORT : HUNK_DREL32; do { c = 1 + rnd(4); u[z++] = c; u[z++] = rnd(h); while (c--) u[z++] = SPOT; } while (rnd(2)); u[z++] = 0; if (z & 1) u[z++] = 0; n += z / 2; } } }
            if (rnd(6) == 0) { f[n++] = HUNK_SYMBOL; f[n++] = 1; f[n++] = 0x61626364; f[n++] = 4; f[n++] = 0; } f[n++] = HUNK_END; }
        sprintf(w, "program %d", i); one(w, f, n, 200); }
}
static void lspeed(void)
{
    static char *n[] = { "RAM:big", "C:Dir", "Test:dosload", 0 }; int i, k, j; static ULONG big[8000]; BPTR h = Open("RAM:big", MODE_NEWFILE);
    { static ULONG hd[] = { H, 1, 0, 0, 40000, HUNK_CODE, 40000 }, tail[] = { HUNK_RELOC32, 8000, 0 }, e[] = { 0, HUNK_END }; Write(h, hd, sizeof(hd)); for (k = 0; k < 5; k++) Write(h, big, 32000); Write(h, tail, sizeof(tail)); for (k = 0; k < 8000; k++) big[k] = k * 16; Write(h, big, 32000); Write(h, e, 8); Close(h); }
    Execute("Copy C:Dir RAM:", 0, 0); n[1] = "RAM:Dir"; for (i = 0; i < 2; i++) { struct DateStamp a, b; LONG c = 0; DateStamp(&a); do DateStamp(&b); while (b.ds_Tick == a.ds_Tick); a = b; do { for (j = 0; j < 2; j++) ULS(LoadSeg(n[i])); c += 2; DateStamp(&b); } while ((b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick < 150); printf("%-10s %ld in 10 s\n", n[i], c * 10 / 3); }
}
int main(int c, char **v)
{
    static struct { char *n; void (*f)(void); } g[] = { { "load", load }, { "cut", cut }, { "inner", inner }, { "over", over }, { "rload", rload }, { "lspeed", lspeed }, { 0 } }; int i, k;
    if (c > 2 && atoi(v[c - 1])) { seed = atoi(v[c - 2]); count = atoi(v[c - 1]); c -= 2; }
    setvbuf(stdout, 0, _IOLBF, 200); printf("dos.library %d.%d\n", DOSBase->dl_lib.lib_Version, DOSBase->dl_lib.lib_Revision); ((struct Process *)FindTask(0))->pr_WindowPtr = (APTR)-1;
    for (k = 1; k < c; k++) for (i = 0; g[i].n; i++) if (!strcmp(v[k], g[i].n)) { printf("== %s\n", g[i].n); g[i].f(); }
    if (c == 2 && v[1][0] == 'f') { i = atoi(v[1] + 1); one(files[i].n, files[i].f, N(files[i].f), 12); }
    printf("ended\n"); return 0;
}
