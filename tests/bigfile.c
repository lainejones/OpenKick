/* SPDX-License-Identifier: MPL-2.0 */
/* bigfile FILE MB - writes a file of MB megabytes in which every long word has its own value, reads all of it back and compares; then rewrites places in the
   middle, compares all again, and deletes the file. Three ways: 512 KB at a time from fast memory, 100,004 bytes at a time from an odd address, 64 KB from chip
   memory. An existing FILE is left alone. (gcc: -Wno-format) */
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/memory.h>
#include <stdio.h>
#include <stdlib.h>

#define STEP 0x9E3779B1UL
static ULONG seed;
static LONG ticks(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static void fill(ULONG *p, ULONG at, LONG n) { ULONG v = (at >> 2) * STEP + seed; for (n >>= 2; n > 0; n--, v += STEP) *p++ = v; }
static LONG differ(ULONG *p, ULONG at, LONG n) { ULONG v = (at >> 2) * STEP + seed; LONG i; for (i = 0, n >>= 2; i < n; i++, v += STEP) if (p[i] != v) return i * 4; return -1; }

static int check(const char *name, UBYTE *b, LONG chunk, ULONG size, ULONG lo, ULONG hi, ULONG other)
{
    ULONG at, own = seed; LONG n, d, t = ticks(); BPTR f = Open((STRPTR)name, MODE_OLDFILE);
    if (!f) { printf("  cannot open it again: %ld\n", IoErr()); return 1; }
    for (at = 0; at < size; at += n) {
        n = size - at < chunk ? size - at : chunk;
        if (at < lo && at + n > lo) n = lo - at;
        if (at < hi && at + n > hi) n = hi - at;
        for (d = 0; d < n; d += 4) *(ULONG *)(b + d) = 0xDEADBEEF;      /* what the last read left must not pass */
        if ((d = Read(f, b, n)) != n) { printf("  read at %lu: %ld of %ld, error %ld\n", at, d, n, IoErr()); Close(f); return 1; }
        seed = at >= lo && at < hi ? other : own;
        d = differ((ULONG *)b, at, n); seed = own;
        if (d >= 0) { printf("  WRONG at %lu: %08lx\n", at + d, *(ULONG *)(b + d)); Close(f); return 1; }
    }
    d = Read(f, b, 4); Close(f);
    if (d) { printf("  the file is too long\n"); return 1; }
    t = ticks() - t; printf("  read and compared, %ld KB/s\n", t > 0 ? (LONG)(size / 1024 * 50 / t) : 0);
    return 0;
}

static int one(const char *name, ULONG size, LONG chunk, ULONG mem, int off, const char *what)
{
    UBYTE *m = AllocMem(chunk + 8, mem), *b = m + off; ULONG at, lo, hi, own; LONG n, d, t; BPTR f; int bad = 1;
    printf("%s\n", what);
    if (!m) { printf("  no memory\n"); return 1; }
    if ((f = Lock((STRPTR)name, ACCESS_READ))) { UnLock(f); printf("  %s is there already, left alone\n", name); FreeMem(m, chunk + 8); return 1; }
    if (!(f = Open((STRPTR)name, MODE_NEWFILE))) { printf("  cannot make it: %ld\n", IoErr()); FreeMem(m, chunk + 8); return 1; }
    seed = own = ticks() * 77777 + chunk; t = ticks();
    for (at = 0; at < size; at += n) {
        n = size - at < chunk ? size - at : chunk; fill((ULONG *)b, at, n);
        if ((d = Write(f, b, n)) != n) { printf("  write at %lu: %ld of %ld, error %ld\n", at, d, n, IoErr()); Close(f); goto out; }
    }
    if (!Close(f)) { printf("  close: error %ld\n", IoErr()); goto out; }
    t = ticks() - t; printf("  written, %ld KB/s\n", t > 0 ? (LONG)(size / 1024 * 50 / t) : 0);
    if (check(name, b, chunk, size, 0, 0, 0)) goto out;
    lo = (size / 3 & ~3) + 4; hi = lo + chunk * 2; if (hi > size) hi = size;      /* across blocks, not at their start */
    if (!(f = Open((STRPTR)name, MODE_OLDFILE))) goto out;
    Seek(f, lo, OFFSET_BEGINNING); seed = own ^ 0x55555555;
    for (at = lo; at < hi; at += n) {
        n = hi - at < chunk ? hi - at : chunk; fill((ULONG *)b, at, n);
        if (Write(f, b, n) != n) { printf("  rewrite: error %ld\n", IoErr()); Close(f); goto out; }
    }
    Close(f); seed = own;
    printf("  rewritten %lu to %lu\n", lo, hi);
    bad = check(name, b, chunk, size, lo, hi, own ^ 0x55555555);
out:
    if (!DeleteFile((STRPTR)name)) { printf("  delete: error %ld\n", IoErr()); bad = 1; }
    FreeMem(m, chunk + 8);
    printf(bad ? "  WRONG\n" : "  ok\n"); fflush(stdout);
    return bad;
}

int main(int c, char **v)
{
    ULONG size; int bad;
    if (c != 3 || !(size = atol(v[2]) << 20)) { printf("bigfile FILE MB\n"); return 20; }
    bad = one(v[1], size, 512 * 1024, MEMF_ANY, 0, "512 KB at a time");
    bad += one(v[1], size / 4, 100004, MEMF_ANY, 1, "100,004 bytes at a time, odd address (a quarter of the size)");
    bad += one(v[1], size / 4, 64 * 1024, MEMF_CHIP, 0, "64 KB at a time, chip memory (a quarter of the size)");
    printf("%s: %d of 3 wrong\n", v[1], bad);
    return bad ? 10 : 0;
}
