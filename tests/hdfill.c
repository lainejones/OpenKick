/* SPDX-License-Identifier: MPL-2.0 */
/* hdfill DRIVE: [VERIFY|CLEAN] [MB] - work on a partition of a real hard disk, with contents that can be computed again: 240 small files in 12 drawers, a large file (MB, 16) in 64 KB
   pieces, one of 1 MB in 500 byte pieces; reads all back; deletes every third small file, renames, writes new ones, overwrites the middle of the large file; reads all again. Times in
   1/50 s. Only inside DRIVE:hdfill. VERIFY: reads what an earlier run left, also under another system. CLEAN: removes it. "ended, 0 wrong" at the end. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIECE 65536
static ULONG *buf, *cmp; static char base[40]; static LONG wrong; static struct DateStamp t0;
static LONG ticks(void) { struct DateStamp t; DateStamp(&t); return ((t.ds_Days - t0.ds_Days) * 1440 + t.ds_Minute - t0.ds_Minute) * 3000 + t.ds_Tick - t0.ds_Tick; }
static void phase(char *s) { static LONG at; LONG n = ticks(); if (s) printf("%-34s %6ld\n", s, n - at); fflush(stdout); at = ticks(); }
static void bad(char *s, char *n) { if (wrong++ < 20) printf("WRONG: %s %s, error %ld\n", s, n, IoErr()); }
static void fill(ULONG *b, ULONG seed, ULONG pos, ULONG n) { ULONG i; for (i = 0; i < (n + 3) / 4; i++) { ULONG v = seed * 2654435761UL ^ (pos / 4 + i) * 40503UL; b[i] = v ^ v << 13 ^ v >> 7; } }
static void put(char *n, ULONG seed, ULONG size, ULONG piece)
{
    BPTR f = Open(n, MODE_NEWFILE); ULONG at, k, o; if (!f) { bad("cannot make", n); return; }
    for (at = 0; at < size; at += k) { k = size - at < PIECE ? size - at : PIECE; fill(buf, seed, at, k); for (o = 0; o < k; o += piece) { LONG w = k - o < piece ? k - o : piece; if (Write(f, (UBYTE *)buf + o, w) != w) { bad("cannot write", n); Close(f); return; } } }
    if (!Close(f)) bad("cannot close", n);
}
/* from, to: a part that has another seed */
static void look(char *n, ULONG seed, ULONG size, ULONG from, ULONG to, ULONG seed2)
{
    BPTR f = Open(n, MODE_OLDFILE); ULONG at, k; if (!f) { bad("cannot open", n); return; }
    for (at = 0; at < size; at += k) {
        k = size - at < PIECE ? size - at : PIECE;
        if (Read(f, cmp, k) != k) { bad("cannot read", n); break; }
        fill(buf, at >= from && at < to ? seed2 : seed, at, k); if (memcmp(buf, cmp, k)) { bad("contents", n); break; }
    }
    if (Read(f, cmp, 1) > 0) bad("too long", n);
    Close(f);
}
static char *name(int i, char *s) { static char n[2][80]; static int w; w ^= 1; sprintf(n[w], "%s/d%02d/%s%03d", base, i / 20, s, i); return n[w]; }
static ULONG size(int i) { return 37 + (ULONG)i * 7919 % 30011; }
static void all(int second, ULONG mb)
{
    int i; char n[80];
    for (i = 0; i < 240; i++) {
        if (!second || i % 3) look(name(i, second && i % 3 == 1 ? "moved" : "file"), i, size(i), 0, 0, 0);
        else { BPTR l = Lock(name(i, "file"), ACCESS_READ); if (l) { bad("still there", name(i, "file")); UnLock(l); } look(name(i, "new"), i + 1000, size(i) * 2, 0, 0, 0); }
    }
    sprintf(n, "%s/large", base); look(n, 5000, mb << 20, second ? mb << 19 : 0, second ? (mb << 19) + (1 << 20) : 0, 6000);
    sprintf(n, "%s/pieces", base); look(n, 5001, 1 << 20, 0, 0, 0);
}
int main(int c, char **v)
{
    int i; char n[80]; ULONG mb = 16, at; BPTR f, l; char *how = "";
    if (c < 2) return 20;
    for (i = 2; i < c; i++) if (atoi(v[i])) mb = atoi(v[i]); else how = v[i]; if (mb < 2) mb = 2;
    buf = AllocVec(PIECE + 4, MEMF_PUBLIC); cmp = AllocVec(PIECE + 4, MEMF_PUBLIC); if (!buf || !cmp) return 20;
    sprintf(base, "%.20shdfill", v[1]); DateStamp(&t0); phase(0);
    if (!strcmp(how, "CLEAN")) { sprintf(n, "Delete >NIL: %s ALL QUIET", base); SystemTagList(n, 0); phase("removed"); return 0; }
    if (!strcmp(how, "VERIFY")) { all(1, mb); phase("read and compared"); printf("ended, %ld wrong\n", wrong); return wrong ? 10 : 0; }
    if (!(l = CreateDir(base))) { bad("cannot make", base); return 20; } UnLock(l);
    for (i = 0; i < 12; i++) { sprintf(n, "%s/d%02d", base, i); if ((l = CreateDir(n))) UnLock(l); else bad("cannot make", n); }
    for (i = 0; i < 240; i++) put(name(i, "file"), i, size(i), PIECE); phase("240 small files written");
    sprintf(n, "%s/large", base); put(n, 5000, mb << 20, PIECE); phase("large file written, 64 KB pieces");
    sprintf(n, "%s/pieces", base); put(n, 5001, 1 << 20, 500); phase("1 MB written, 500 byte pieces");
    all(0, mb); phase("all read and compared");
    for (i = 0; i < 240; i++) {
        if (i % 3 == 0) { if (!DeleteFile(name(i, "file"))) bad("cannot delete", name(i, "file")); put(name(i, "new"), i + 1000, size(i) * 2, PIECE); }
        if (i % 3 == 1 && !Rename(name(i, "file"), name(i, "moved"))) bad("cannot rename", name(i, "file"));
    }
    phase("80 deleted and new, 80 renamed");
    sprintf(n, "%s/large", base); if ((f = Open(n, MODE_OLDFILE))) { Seek(f, mb << 19, OFFSET_BEGINNING); for (at = 0; at < 1 << 20; at += PIECE) { fill(buf, 6000, (mb << 19) + at, PIECE); if (Write(f, buf, PIECE) != PIECE) bad("cannot overwrite", n); } Close(f); }
    phase("1 MB overwritten"); all(1, mb); phase("all read and compared");
    printf("ended, %ld wrong\n", wrong); return wrong ? 10 : 0;
}
