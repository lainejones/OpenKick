/* SPDX-License-Identifier: MPL-2.0 */
/* iffreal LIBRARY - iffparse.library with real files (RAM:) and the real clipboard.device; prints what comes back. tests/iffreal.py compares two libraries. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <devices/clipboard.h>
#include <libraries/iffparse.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define IFFPARSE_BASE_NAME IFFParseBase
struct Library *IFFParseBase = NULL;
#include <proto/iffparse.h>
#include <stdio.h>
#include <string.h>
#define FTXT MAKE_ID('F','T','X','T')
#define CHRS MAKE_ID('C','H','R','S')
#define NOTE MAKE_ID('N','O','T','E')
static UBYTE buf[300]; static FILE *notes;
static ULONG ticks(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }

static void put(struct IFFHandle *iff, const char *s, int n)
{
    LONG a, b, c, e, f; int i;
    a = OpenIFF(iff, IFFF_WRITE); b = PushChunk(iff, FTXT, ID_FORM, IFFSIZE_UNKNOWN);
    for (i = 0; i < n; i++) {
        c = PushChunk(iff, 0, i & 1 ? NOTE : CHRS, i % 3 ? IFFSIZE_UNKNOWN : (LONG)strlen(s) + i % 5); e = WriteChunkBytes(iff, (APTR)s, strlen(s)); e += WriteChunkBytes(iff, "12345", i % 5); f = PopChunk(iff);
        if (i < 3) printf(" %ld/%ld/%ld", c, e, f);
    }
    printf(" open %ld push %ld last %ld", a, b, PopChunk(iff)); CloseIFF(iff); printf("\n");
}
static void show(struct IFFHandle *iff)
{
    LONG e, n = 0, sum = 0, g; struct ContextNode *c; struct CollectionItem *ci;
    printf(" open %ld", OpenIFF(iff, IFFF_READ)); StopChunk(iff, FTXT, CHRS); CollectionChunk(iff, FTXT, NOTE); StopOnExit(iff, FTXT, ID_FORM);
    for (;;) {
        e = ParseIFF(iff, IFFPARSE_SCAN);
        if (e == IFFERR_EOC) { int k = 0; for (ci = FindCollection(iff, FTXT, NOTE); ci; ci = ci->ci_Next, k++) if (k < 2) printf(" [%ld %.8s]", ci->ci_Size, ci->ci_Data); printf(" %d notes", k); continue; }
        if (e) break;
        c = CurrentChunk(iff); n++;
        if (n < 4) printf(" (%ld at %ld)", c->cn_Size, c->cn_Scan);
        while ((g = ReadChunkBytes(iff, buf, 50)) > 0) { LONG i; for (i = 0; i < g; i++) sum = sum * 31 + buf[i]; }
    }
    printf(" end %ld, %ld texts, sum %08lx\n", e, n, sum); CloseIFF(iff);
}

int main(int argc, char **argv)
{
    struct IFFHandle *iff; ULONG before, t; BYTE sig; LONG u;
    if (!(IFFParseBase = OpenLibrary(argv[1], 36))) { printf("cannot open %s\nended\n", argv[1]); return 20; }
    if ((sig = AllocSignal(-1)) != -1) FreeSignal(sig);
    iff = AllocIFF(); FreeIFF(iff); { struct ClipboardHandle *c = OpenClipboard(3); CloseClipboard(c); }
    Forbid(); before = AvailMem(MEMF_ANY); Permit();
    if (!(notes = fopen(argc > 2 ? argv[2] : "NIL:", "a"))) notes = stdout;
    /* files */
    iff = AllocIFF(); InitIFFasDOS(iff);
    iff->iff_Stream = Open("RAM:t.iff", MODE_NEWFILE); printf("file:"); put(iff, "Hello from a file", 400);
    printf("position %ld\n", Seek(iff->iff_Stream, 0, OFFSET_CURRENT)); Close(iff->iff_Stream);
    iff->iff_Stream = Open("RAM:t.iff", MODE_OLDFILE); printf("read:"); show(iff);
    Seek(iff->iff_Stream, 4, OFFSET_BEGINNING); printf("from the wrong place:"); show(iff); Close(iff->iff_Stream);
    FreeIFF(iff);
    { BPTR f = Open("RAM:t.iff", MODE_OLDFILE); LONG g, s = 0, n = 0; while ((g = Read(f, buf, 300)) > 0) { LONG i; n += g; for (i = 0; i < g; i++) s = s * 31 + buf[i]; } Close(f); printf("the file: %ld bytes, sum %08lx\n", n, s); }
    /* the clipboard */
    for (u = 0; u < 3; u += 2) {
        struct ClipboardHandle *c = OpenClipboard(u); struct IOClipReq *r;
        if (!c) { printf("no clipboard %ld\n", u); continue; }
        iff = AllocIFF(); InitIFFasClip(iff); iff->iff_Stream = (ULONG)c; r = &c->cbh_Req;
        printf("clip %ld:", u); put(iff, "Clipped text", 5 + u);
        printf(" after: command %d error %d\n", r->io_Command, r->io_Error);
        printf("read:"); show(iff); printf("again:"); show(iff);
        printf("write again:"); put(iff, "Short", 1); printf("read:"); show(iff);
        printf("open and close only:"); printf(" %ld", OpenIFF(iff, IFFF_READ)); CloseIFF(iff); printf("\n"); printf("read:"); show(iff);
        r->io_Command = CBD_CURRENTWRITEID; DoIO((APTR)r); printf("write id %ld", r->io_ClipID); r->io_Command = CBD_CURRENTREADID; DoIO((APTR)r); printf(" read id %ld\n", r->io_ClipID);
        r->io_Command = CMD_READ; r->io_ClipID = 0; r->io_Offset = 0; r->io_Data = buf; r->io_Length = 60; DoIO((APTR)r); printf("raw %ld:", r->io_Actual); { int i; for (i = 0; i < (int)r->io_Actual; i++) printf(" %02x", buf[i]); } printf("\n");
        r->io_Offset = 100000; r->io_Length = 1; DoIO((APTR)r);
        FreeIFF(iff); CloseClipboard(c);
    }
    { struct ClipboardHandle *c = OpenClipboard(300); printf("unit 300: %d\n", c != 0); CloseClipboard(c); }
    { BYTE s2 = AllocSignal(-1); printf("signal %s\n", s2 == sig ? "given back" : "LOST"); FreeSignal(s2); }
    /* how long it takes */
    { BPTR f = Open("RAM:t.iff", MODE_OLDFILE); int i; iff = AllocIFF(); InitIFFasDOS(iff); iff->iff_Stream = f; StopChunk(iff, FTXT, FTXT); t = ticks();
      for (i = 0; i < 20; i++) { Seek(f, 0, OFFSET_BEGINNING); OpenIFF(iff, IFFF_READ); ParseIFF(iff, IFFPARSE_SCAN); CloseIFF(iff); }
      fprintf(notes, "20 times 400 chunks: %ld ticks\n", ticks() - t); Close(f); FreeIFF(iff); }
    DeleteFile("RAM:t.iff");
    Forbid(); before -= AvailMem(MEMF_ANY); Permit(); fprintf(notes, "memory %ld (the clipboard keeps its clips)\n", (LONG)before);
    if (notes != stdout) fclose(notes);
    CloseLibrary(IFFParseBase); { struct Library *l; Forbid(); l = (struct Library *)FindName(&SysBase->LibList, "iffparse.library"); if (l) { RemLibrary(l); } l = (struct Library *)FindName(&SysBase->LibList, "iffparse.library"); Permit(); printf("library removed: %s\nended\n", l ? "no" : "yes"); }
    return 0;
}
