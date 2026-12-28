/* SPDX-License-Identifier: MPL-2.0 */
/* iconcmp MODULE [show] [SEED] - the same calls to the running Kickstart's icon.library (A) and to the one in MODULE (B, not added to the
   system). Every call leaves lines of text; the lines must be equal. "show" prints A's lines, "orig" as MODULE compares A with itself.
   Icons to read: Icons:, made by icontest.py. Writes to T: and to ENV:sys, ENVARC:sys (only on a test machine) */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void call(APTR base, LONG lvo, ULONG *r);
static struct Library *lib[2];
static int real;        /* somebody's machine: do not touch its default icons */
static int skipto;      /* leave out the text functions */
static int side, show, fails, tests, shown, known;
#define TEXT 60000
static char *text[2]; static int len[2];
static const char *what = "";

static void say(const char *f, ...)
{
    va_list v; if (len[side] > TEXT - 600) return;
    va_start(v, f); len[side] += vsprintf(text[side] + len[side], f, v); va_end(v);
}
static ULONG seed = 1;
static ULONG rnd(ULONG n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed % n; }

static ULONG go(int lvo, APTR a0, APTR a1, ULONG a2, ULONG d0)
{
    ULONG r[16]; int i;
    r[0] = d0; for (i = 1; i < 8; i++) r[i] = 0xDADA0000 + i;
    r[8] = (ULONG)a0; r[9] = (ULONG)a1; r[10] = a2; for (i = 11; i < 14; i++) r[i] = 0xAAAA0000 + i;
    if (show == 2) { printf("[%c -%d %lx %lx %lx %lx]\n", 'A' + side, lvo, (ULONG)a0, (ULONG)a1, a2, d0); fflush(stdout); }
    SetIoErr(-77);
    call(lib[side], -lvo, r);
    for (i = 2; i < 8; i++) if (r[i] != 0xDADA0000 + i) say("BROKE d%d in -%d\n", i, lvo);
    for (i = 11; i < 14; i++) if (r[i] != 0xAAAA0000 + i) say("BROKE a%d in -%d\n", i - 8, lvo);
    if (r[10] != a2 || r[14] != (ULONG)lib[side] || r[15]) say("BROKE a2/a6/sp in -%d\n", lvo);
    return r[0];
}
#define FreeFreeList_(f) go(54, f, 0, 0, 0)
#define GetIcon_(n, d, f) go(42, (APTR)(n), d, (ULONG)(f), 0)
#define PutIcon_(n, d) go(48, (APTR)(n), d, 0, 0)
#define AddFreeList_(f, m, s) go(72, f, m, s, 0)
#define GetDiskObject_(n) ((struct DiskObject *)go(78, (APTR)(n), 0, 0, 0))
#define PutDiskObject_(n, d) go(84, (APTR)(n), d, 0, 0)
#define FreeDiskObject_(d) go(90, d, 0, 0, 0)
#define FindToolType_(a, n) ((char *)go(96, a, (APTR)(n), 0, 0))
#define MatchToolValue_(s, v) go(102, (APTR)(s), (APTR)(v), 0, 0)
#define BumpRevision_(n, o) go(108, n, (APTR)(o), 0, 0)
#define FreeAlloc_(f, l, t) ((APTR)go(114, f, (APTR)(l), t, 0))
#define GetDefDiskObject_(t) ((struct DiskObject *)go(120, 0, 0, 0, t))
#define PutDefDiskObject_(d) go(126, d, 0, 0, 0)
#define GetDiskObjectNew_(n) ((struct DiskObject *)go(132, (APTR)(n), 0, 0, 0))
#define DeleteDiskObject_(n) go(138, (APTR)(n), 0, 0, 0)

static ULONG sum(const UBYTE *p, ULONG n) { ULONG s = n; while (n--) s = s * 33 + *p++; return s; }

static void str(const char *n, const char *s) { if (!s) say("  %s none\n", n); else say("  %s \"%.200s\"\n", n, s); }
static void image(const char *n, struct Image *i)
{
    if (!i) { say("  %s none\n", n); return; }
    say("  %s %d,%d %dx%dx%d pick %x onoff %x next %s mem %s", n, i->LeftEdge, i->TopEdge, i->Width, i->Height, i->Depth, i->PlanePick, i->PlaneOnOff,
        i->NextImage ? "yes" : "no", TypeOfMem(i) & MEMF_CHIP ? "chip" : "fast");
    if (!i->ImageData) say(" data none\n");
    else if (i->Width > 0 && i->Width < 2000 && i->Height > 0 && i->Height < 2000 && i->Depth > 0 && i->Depth < 9)
        say(" data %lx %s\n", sum((UBYTE *)i->ImageData, ((i->Width + 15) >> 4) * 2UL * i->Height * i->Depth), TypeOfMem(i->ImageData) & MEMF_CHIP ? "chip" : "fast");
    else say("\n");
}
static int nopix;       /* not the images: the default icons are drawn anew */
static void dump(struct DiskObject *d)
{
    struct Gadget *g = &d->do_Gadget; int i; struct FreeList *f = (struct FreeList *)(d + 1);
    say(" magic %x version %d type %d x %lx y %lx stack %ld\n", d->do_Magic, d->do_Version, d->do_Type, d->do_CurrentX, d->do_CurrentY, d->do_StackSize);
    if (!nopix) say("  gadget next %lx %d,%d %dx%d flags %x act %x type %x text %lx mutual %lx special %lx id %d user %lx\n", (ULONG)g->NextGadget, g->LeftEdge, g->TopEdge, g->Width, g->Height,
        g->Flags, g->Activation, g->GadgetType, (ULONG)g->GadgetText, g->MutualExclude, (ULONG)g->SpecialInfo, g->GadgetID, (ULONG)g->UserData);
    else say("  gadget%s next %lx %d,%d flags %x act %x type %x id %d user %lx sel %d\n", g->Width > 0 && g->Height > 0 && g->GadgetRender ? "" : " BAD", (ULONG)g->NextGadget, g->LeftEdge, g->TopEdge, g->Flags, g->Activation, g->GadgetType, g->GadgetID, (ULONG)g->UserData, !!g->SelectRender);
    if (!nopix) { image("render", g->GadgetRender); image("select", g->SelectRender); }
    str("deftool", d->do_DefaultTool); str("toolwindow", d->do_ToolWindow);
    if (!d->do_ToolTypes) say("  tooltypes none\n"); else for (i = 0; i < 60 && d->do_ToolTypes[i]; i++) say("  tt \"%.200s\"\n", d->do_ToolTypes[i]);
    if (!d->do_DrawerData) say("  drawer none\n");
    else {
        struct DrawerData *w = d->do_DrawerData; struct NewWindow *n = &w->dd_NewWindow;
        say("  drawer %d,%d %dx%d pens %d %d idcmp %lx flags %lx ptrs %lx %lx %lx %lx %lx min %d,%d max %d,%d type %d x %ld y %ld ddflags %lx view %x\n", n->LeftEdge, n->TopEdge, n->Width, n->Height, n->DetailPen, n->BlockPen,
            n->IDCMPFlags, n->Flags, (ULONG)n->FirstGadget, (ULONG)n->CheckMark, (ULONG)n->Title, (ULONG)n->Screen, (ULONG)n->BitMap, n->MinWidth, n->MinHeight, n->MaxWidth, n->MaxHeight, n->Type, w->dd_CurrentX, w->dd_CurrentY, w->dd_Flags, w->dd_ViewModes);
        { ULONG *l = (ULONG *)((UBYTE *)w + 434); int j, k = 0; for (j = 31; j < 236; j++) if (((UWORD *)w)[j]) k++; say("  behind: %d words, list %s\n", k, l[0] == (ULONG)&l[1] && l[2] == (ULONG)l ? "empty" : "not there"); }
    }
    say("  list %s\n", f->fl_MemList.lh_Head ? "there" : "none");
}
static void file(const char *n)
{
    BPTR f = Open((STRPTR)n, MODE_OLDFILE), l; static UBYTE b[30000] __attribute__((aligned(4))); LONG k; static struct FileInfoBlock fib __attribute__((aligned(4)));
    if (!f) { say("  no file %s (%ld)\n", n, IoErr()); return; }
    k = Read(f, b, sizeof(b)); Close(f);
    /* a GlowIcon's colours: 3.1 loses them, ours writes them back (tests/iconcol.c) */
    { LONG j; for (j = 78; j + 12 <= k; j++) if (b[j] == 'F' && !memcmp(b + j, "FORM", 4) && !memcmp(b + j + 8, "ICON", 4)) { k = j; break; } }
    if (k >= 78) {      /* pointers of the program that wrote it: only whether there is one */
        static const UBYTE p[] = { 4, 22, 26, 30, 50, 54, 66, 70 }; ULONG o = 78 + (*(ULONG *)(b + 66) ? 56 : 0); int i, v;
        for (i = 0; i < 8; i++) if (*(ULONG *)(b + p[i])) *(ULONG *)(b + p[i]) = 1;
        for (i = 22; i <= 26; i += 4) if (*(ULONG *)(b + i) && o + 20 <= k) { ULONG n = ((*(UWORD *)(b + o + 4) + 15) >> 4) * 2UL * *(UWORD *)(b + o + 6) * *(UWORD *)(b + o + 8);
            v = *(ULONG *)(b + o + 10) != 0; *(ULONG *)(b + o + 10) = v; if (*(ULONG *)(b + o + 16)) *(ULONG *)(b + o + 16) = 1; o += 20 + (v ? n : 0); }
    }
    say("  file %ld bytes, sum %lx", k, sum(b, k));
    if (k >= 78) { int i; for (i = 0; i < 78; i++) say("%s%02x", i % 4 ? "" : " ", b[i]); }
    if ((l = Lock((STRPTR)n, SHARED_LOCK))) { if (Examine(l, &fib)) say(" prot %lx comment \"%s\"", fib.fib_Protection, fib.fib_Comment); UnLock(l); }
    say("\n");
}

static void check(void)
{
    char *a = text[0], *b = text[1]; tests++;
    if (show) { printf("== %s\n%s", what, a); }
    if (strcmp(a, b) && (!strcmp(what, "put changed 6") || !strcmp(what, "put changed 7"))) known++;      /* 3.1 writes an icon with a tool window that nobody can read */
    else if (strcmp(a, b)) {
        fails++;
        if (shown++ < 60) {
            char *x, *y; while (*a && *a == *b) a++, b++;
            while (a > text[0] && a[-1] != '\n') a--, b--;
            x = strchr(a, '\n'); y = strchr(b, '\n'); if (x) *x = 0; if (y) *y = 0;
            printf("DIFFERS %s\n   A:%.300s\n   B:%.300s\n", what, a, b);
        }
    }
    if (!(tests & 15)) fflush(stdout);
}
/* run a piece of test on both sides */
static void now(void) { fflush(stdout); }
#define BOTH(name, ...) { ULONG s_ = seed; what = name; for (side = 0; side < 2; side++) { seed = s_; len[side] = 0; text[side][0] = 0; { __VA_ARGS__ } } check(); }

static struct Library *load(const char *file)
{
    BPTR seg = LoadSeg((STRPTR)file), s;
    for (s = seg; s; s = *(BPTR *)BADDR(s)) {
        UWORD *p = (UWORD *)BADDR(s) + 2, *end = (UWORD *)((UBYTE *)BADDR(s) + ((ULONG *)BADDR(s))[-1] - 8);
        for (; p < end; p++) if (*p == 0x4AFC && *(ULONG *)(p + 1) == (ULONG)p) {
            ULONG *t = (ULONG *)((struct Resident *)p)->rt_Init; return MakeLibrary((APTR)t[1], (APTR)t[2], (APTR)t[3], t[0], seg); }
    }
    return NULL;
}

static const char *tt[] = { "FILETYPE=text|ilbm", "*Hidden", "(DONOTWAIT)", "DONOTWAIT", "TOOLPRI=-1", "tOOLPRI=5", "X", "=empty", "NAME WITH SPACE=1", "PUBSCREEN", "PUBSCREENNAME=a=b", "K=", "", "\304rger=1", "\344=2", NULL };
static const char *names[] = { "FILETYPE", "filetype", "FILE", "FILETYPE=", "FILETYPE=text", "Hidden", "*Hidden", "DONOTWAIT", "TOOLPRI", "X", "x", "", "=", "=empty", "NAME WITH SPACE", "NAME", "PUBSCREEN", "PUBSCREENNAME", "K", "\344RGER", "\304", "nope", "K=" };
static const char *vals[] = { "text", "ilbm", "TEXT", "tex", "textt", "", "|", "text|ilbm", "text||ilbm", "|text", "text|", " text", "text ", "a|b|c", "a", "b", "c", "ab", "A|B", "\344|\304", "\304", "ilbm|pict" };
static const char *bump[] = { "foo", "", "Copy_of_foo", "copy_of_foo", "copy_2_of_foo", "Copy_2_of_foo", "copy of foo", "Copy of foo", "copy 2 of foo", "copy_9_of_foo", "copy_10_of_foo", "copy_99_of_foo", "copy_999_of_x", "copy_0_of_foo", "copy_01_of_foo", "copy_-1_of_x",
    "copy_of_", "copy_of", "copy_", "copy", "copy_a_of_foo", "copy_1_foo", "copy_1_of_copy_of_foo", "a file with a long name 123456", "123456789012345678901234567890", "12345678901234567890123", "copy_of_1234567890123456789012", "copy_9_of_12345678901234567890", "copy_99_of_1234567890123456789",
    "COPY_OF_foo", "Copy_Of_foo", "copy_1_OF_foo", "copy__of_foo", "copy_2 of foo", "copy_ 2_of_foo", "copy_2_of", "copy_2147483647_of_x", "copy_99999999999_of_x", "copyx", "copy.info", "\344\366", "copy_2_of_\344",
    "copy to foo", "copy  2 of foo", "copy of", "copy of ", "copy 2 of", "copy_of_of_", "copyof", "copy_+3_of_x", "copy_3x_of_x", "copy_1_of_", NULL };

int main(int argc, char **argv)
{
    int i, j; LONG free0; static char out[300], nm[300]; BPTR lock; static struct FileInfoBlock fib __attribute__((aligned(4)));
    setvbuf(stdout, NULL, _IOFBF, 8192);
    if (argc < 2 || !(lib[0] = OpenLibrary("icon.library", 37)) || !(lib[1] = strcmp(argv[1], "orig") ? load(argv[1]) : lib[0])) { printf("cannot load\n"); return 20; }
    show = argc > 2 ? argv[2][0] == 's' ? 1 : argv[2][0] == 't' ? 2 : 0 : 0; skipto = argc > 4 ? atol(argv[4]) : 0; real = argc > 5; if (argc > 3) seed = atol(argv[3]);
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;
    text[0] = malloc(TEXT); text[1] = malloc(TEXT);
    printf("A: %s   B: %s", (char *)lib[0]->lib_IdString, (char *)lib[1]->lib_IdString); if (lib[1] != lib[0]) printf("sizes %d %d\n", lib[0]->lib_PosSize, lib[1]->lib_PosSize); else puts("");

    if (!skipto) {
    for (i = 0; i < (int)(sizeof(names) / sizeof(*names)); i++) { sprintf(nm, "FindToolType \"%s\"", names[i]);
        BOTH(nm, char *r = FindToolType_(tt, names[i]); if (!r) say("none\n"); else { for (j = 0; tt[j]; j++) if (r >= tt[j] && r <= tt[j] + strlen(tt[j])) break; say("tt %d at %d \"%s\"\n", j, tt[j] ? (int)(r - tt[j]) : -1, r); }) }
    BOTH("FindToolType no list", say("%lx\n", (ULONG)FindToolType_(0, "x"));)
    for (i = 0; i < (int)(sizeof(vals) / sizeof(*vals)); i++) { sprintf(nm, "MatchToolValue \"%s\"", vals[i]);
        BOTH(nm, for (j = 0; j < (int)(sizeof(vals) / sizeof(*vals)); j++) say("%ld ", MatchToolValue_(vals[i], vals[j])); say("\n");) }
    for (i = 0; bump[i]; i++) { sprintf(nm, "BumpRevision \"%s\"", bump[i]);
        BOTH(nm, ULONG r; memset(out, 0x5a, sizeof(out)); r = BumpRevision_(out, bump[i]); for (j = 299; j >= 0 && out[j] == 0x5a; j--) ; say("\"%s\" r %s touched %d\n", out, r == (ULONG)out ? "new" : r ? "other" : "0", j + 1);) }
    for (i = 0; i < 300; i++) { static const char *w[] = { "copy", "Copy", "_", " ", "of", "2", "13", "x", "foo", "_of_", " of ", "9", "copy_", "bar.info", "-" }; char in[200]; in[0] = 0;
        j = 1 + rnd(8); while (j--) strcat(in, w[rnd(15)]); in[60] = 0; sprintf(nm, "BumpRevision \"%s\"", in);
        BOTH(nm, ULONG r; memset(out, 0x5a, sizeof(out)); r = BumpRevision_(out, in); say("\"%s\" %d\n", out, r == (ULONG)out);) }

    }
    now(); BOTH("FreeList", struct FreeList f; APTR p; int k; memset(&f, 0, sizeof(f)); k = AvailMem(0);
        for (j = 0; j < 23; j++) { p = AllocMem(40 + j * 8, MEMF_CHIP); say("add %ld\n", !!AddFreeList_(&f, p, 40 + j * 8)); }
        for (j = 0; j < 5; j++) { p = FreeAlloc_(&f, 100 + j, j & 1 ? MEMF_CHIP | MEMF_CLEAR : MEMF_CLEAR); say("alloc %s %s\n", p ? "ok" : "no", TypeOfMem(p) & MEMF_CHIP ? "chip" : "fast"); }
        FreeFreeList_(&f); k -= AvailMem(0); say("left %s\n", k > 2000 ? "much" : "nothing"); /* a second time: 3.1 takes the machine down */)

    now(); if (skipto < 2 && (lock = Lock("Icons:", SHARED_LOCK)) && Examine(lock, &fib)) {
        while (ExNext(lock, &fib)) {
            int l = strlen(fib.fib_FileName); if (l < 5 || fib.fib_DirEntryType > 0) continue;
            sprintf(out, "Icons:%s", fib.fib_FileName); if (!strcmp(out + strlen(out) - 5, ".info")) out[strlen(out) - 5] = 0; sprintf(nm, "icon %s", out + 6);
            BOTH(nm, struct DiskObject *d = GetDiskObject_(out); LONG e = IoErr();
                if (!d) say("none, err %ld\n", e); else { say("ok, err %ld", e); dump(d); say(" put %ld", !!PutDiskObject_("T:out", d)); say(" err %ld\n", IoErr()); file("T:out.info"); DeleteFile("T:out.info"); FreeDiskObject_(d); }
                { static struct { struct DiskObject d; struct FreeList f; } own; LONG r; memset(&own, 0, sizeof(own)); own.f.fl_MemList.lh_Head = (struct Node *)&own.f.fl_MemList.lh_Tail; own.f.fl_MemList.lh_TailPred = (struct Node *)&own.f.fl_MemList.lh_Head; r = GetIcon_(out, &own.d, &own.f); e = IoErr(); say("GetIcon %ld err %ld", r, e); if (r) { dump(&own.d); r = PutIcon_("T:out", &own.d); say(" PutIcon %ld\n", r); file("T:out.info"); DeleteFile("T:out.info"); } FreeFreeList_(&own.f); })
        }
        UnLock(lock);
    }
    nopix = 1;
    for (i = -1; i < 11; i++) { sprintf(nm, "GetDefDiskObject %d", i); BOTH(nm, struct DiskObject *d = GetDefDiskObject_(i); LONG e = IoErr(); if (!d) say("none, err %ld\n", e); else { say("ok, err %ld", e); dump(d); FreeDiskObject_(d); }) }
    { static const char *w[] = { "SYS:System", "SYS:Prefs", "SYS:Utilities", "SYS:C/List", "SYS:S/Startup-Sequence", "SYS:C", "SYS:nothing", "nowhere:x", "SYS:", "RAM:", "SYS:Disk", "", "SYS:System/", NULL };
      for (i = 0; w[i]; i++) { sprintf(nm, "GetDiskObjectNew %s", w[i]); BOTH(nm, struct DiskObject *d = GetDiskObjectNew_(w[i]); LONG e = IoErr(); if (!d) say("none, err %ld\n", e); else { say("ok, err %ld", e); dump(d); FreeDiskObject_(d); })
        sprintf(nm, "GetDiskObject %s", w[i]); BOTH(nm, struct DiskObject *d = GetDiskObject_(w[i]); LONG e = IoErr(); if (!d) say("none, err %ld\n", e); else { say("ok, err %ld", e); dump(d); FreeDiskObject_(d); }) } }
    { static const char *c[] = { "", "\0\0\3\363\0\0\0\0", "echo hi\n", "\0\0\3\363", ";x\n" }; static const char ln[] = { 0, 40, 8, 4, 3 };
      for (i = 0; i < 5; i++) for (j = 0; j < 6; j++) { static const LONG pr[] = { 0, 2, 0x40, 0x42, 0x0a, 0xf }; int k; sprintf(nm, "new for a file: content %d prot %lx", i, pr[j]);
        BOTH(nm, struct DiskObject *d; BPTR f = Open("T:f", MODE_NEWFILE); memset(out, 0, 60); memcpy(out, c[i], ln[i] > 8 ? 8 : ln[i]); Write(f, out, ln[i]); Close(f); SetProtection("T:f", pr[j]); d = GetDiskObjectNew_("T:f"); k = IoErr(); say("type %d err %d\n", d ? d->do_Type : -1, k); if (d) FreeDiskObject_(d); SetProtection("T:f", 0); DeleteFile("T:f");) } }
    nopix = 0;
    for (i = 0; i < 2; i++) { sprintf(nm, "no name, new %d", i); BOTH(nm, struct DiskObject *d = i ? GetDiskObjectNew_(0) : GetDiskObject_(0); LONG e = IoErr(); if (!d) say("none, err %ld\n", e); else { say("ok, err %ld", e); dump(d); FreeDiskObject_(d); }) }
    for (i = 0; i < 3; i++) { sprintf(nm, "new, damaged icon %d", i); BOTH(nm, struct DiskObject *d; LONG e; BPTR f = Open("T:dm.info", MODE_NEWFILE); Write(f, "abc", 3); Close(f); f = 0; if (i == 1) { f = Open("T:dm", MODE_NEWFILE); Close(f); } if (i == 2) UnLock(CreateDir("T:dm"));
        d = GetDiskObjectNew_("T:dm"); e = IoErr(); say("type %d err %ld\n", d ? d->do_Type : -1, e); if (d) FreeDiskObject_(d); DeleteFile("T:dm"); DeleteFile("T:dm.info");) }
    BOTH("delete", BPTR f = Open("T:del.info", MODE_NEWFILE); Close(f); f = Open("T:del", MODE_NEWFILE); Close(f); say("%ld", DeleteDiskObject_("T:del")); say(" %ld\n", IoErr()); file("T:del.info"); file("T:del");
        say("%ld", DeleteDiskObject_("T:del")); say(" %ld\n", IoErr()); f = Open("T:del.info", MODE_NEWFILE); Close(f); SetProtection("T:del.info", 1); say("%ld", DeleteDiskObject_("T:del")); say(" %ld\n", IoErr()); SetProtection("T:del.info", 0); DeleteFile("T:del.info");)
    { struct DiskObject *d0; side = 0; d0 = GetDiskObject_("SYS:Prefs");
      if (d0) {
        BOTH("put over", BPTR f = Open("T:o.info", MODE_NEWFILE); Write(f, "x", 1); Close(f); SetComment("T:o.info", "remark"); SetProtection("T:o.info", 0x42); say("%ld", PutDiskObject_("T:o", d0)); say(" %ld\n", IoErr()); file("T:o.info");
            SetProtection("T:o.info", 0x0f); say("%ld", PutDiskObject_("T:o", d0)); say(" %ld\n", IoErr()); file("T:o.info"); SetProtection("T:o.info", 0); f = Open("T:o.info", MODE_OLDFILE); say("%ld", PutDiskObject_("T:o", d0)); say(" %ld\n", IoErr()); Close(f); DeleteFile("T:o.info");
            say("%ld", PutDiskObject_("T:no/o", d0)); say(" %ld\n", IoErr()); say("%ld", PutDiskObject_("nowhere:o", d0)); say(" %ld\n", IoErr()); say("%ld", PutDiskObject_("T:n", 0)); say(" %ld\n", IoErr()); file("T:n.info"); DeleteFile("T:n.info");)
        for (i = 0; i < 10; i++) { sprintf(nm, "put changed %d", i);
            BOTH(nm, struct DiskObject d = *d0; struct DrawerData w; memset(&w, 0, sizeof(w)); w.dd_NewWindow.Width = 77; w.dd_Flags = 3; w.dd_ViewModes = 2; if (i == 0) d.do_Magic = 0; if (i == 1) d.do_Version = 7; if (i == 2) d.do_Gadget.UserData = 0; if (i == 3) { d.do_DrawerData = &w; d.do_Gadget.UserData = (APTR)2; } if (i == 4) { d.do_DrawerData = 0; d.do_Gadget.GadgetRender = 0; }
                if (i == 5) d.do_ToolTypes = (STRPTR *)tt; if (i == 7) d.do_ToolWindow = "CON:"; if (i == 8) d.do_Gadget.UserData = (APTR)0x101; if (i == 9) d.do_DefaultTool = "SYS:a"; if (i == 6) { d.do_DrawerData = &w; d.do_DefaultTool = "a"; d.do_ToolWindow = "CON:"; d.do_Gadget.UserData = (APTR)0x101; }
                say("%ld", !!PutDiskObject_("T:pc", &d)); say(" %ld\n", IoErr()); file("T:pc.info"); { struct DiskObject *e = GetDiskObject_("T:pc"); if (e) { say("back"); dump(e); FreeDiskObject_(e); } else say("not readable\n"); } DeleteFile("T:pc.info");) }
        if (!real) BOTH("put def", UBYTE t = d0->do_Type; UnLock(CreateDir("ENV:sys")); UnLock(CreateDir("ENVARC:sys")); for (j = 0; j < 10; j++) { static const char *n[] = { "disk", "drawer", "tool", "project", "trashcan", "device", "kick", "appicon" }; int q;
            d0->do_Type = j; say("type %d: %ld", j, PutDefDiskObject_(d0)); say(" %ld\n", IoErr());
            for (q = 0; q < 8; q++) { BPTR l; sprintf(out, "ENV:sys/def_%s.info", n[q]); if ((l = Lock(out, SHARED_LOCK))) { UnLock(l); say(" %s", out); file(out); DeleteFile(out); } sprintf(out, "ENVARC:sys/def_%s.info", n[q]); if ((l = Lock(out, SHARED_LOCK))) { UnLock(l); say(" %s", out); file(out); DeleteFile(out); } } }
            d0->do_Type = t;)
        if (!real) BOTH("get def from disk", UBYTE t = d0->do_Type; struct DiskObject *d; d0->do_Type = 4; PutDiskObject_("ENV:sys/def_project", d0); d0->do_Type = 3; PutDiskObject_("ENVARC:sys/def_tool", d0); d0->do_Type = 2; PutDiskObject_("ENV:sys/def_drawer", d0); d0->do_Type = t;
            for (j = 2; j < 5; j++) { nopix = j == 3; d = GetDefDiskObject_(j); say("%d", j); if (d) { dump(d); FreeDiskObject_(d); } else say("none\n"); } nopix = 1; d = GetDiskObjectNew_("SYS:C/List"); if (d) { dump(d); FreeDiskObject_(d); } d = GetDiskObjectNew_("SYS:S/Startup-Sequence"); if (d) { dump(d); FreeDiskObject_(d); }
            d = GetDiskObjectNew_("SYS:C"); if (d) { dump(d); FreeDiskObject_(d); } nopix = 0; DeleteFile("ENV:sys/def_project.info"); DeleteFile("ENVARC:sys/def_tool.info"); DeleteFile("ENV:sys/def_drawer.info");)
        side = 0; FreeDiskObject_(d0);
      } }
    /* FreeDiskObject(NULL): 3.1 takes the machine down */
    for (j = 0; j < 2; j++) { struct DiskObject *d; struct DateStamp t0, t1; side = j; free0 = AvailMem(0); DateStamp(&t0); for (i = 0; i < 100; i++) { d = GetDiskObject_("SYS:Prefs"); if (d) FreeDiskObject_(d); } DateStamp(&t1);
        printf("%c: memory gone after 100 times %ld, %ld ticks of 1/50 s", 'A' + j, free0 - (LONG)AvailMem(0), (t1.ds_Minute - t0.ds_Minute) * 3000 + t1.ds_Tick - t0.ds_Tick);
        DateStamp(&t0); for (i = 0; i < 100; i++) { d = GetDefDiskObject_(3); if (d) FreeDiskObject_(d); } DateStamp(&t1); printf(", 100 default icons %ld\n", (t1.ds_Minute - t0.ds_Minute) * 3000 + t1.ds_Tick - t0.ds_Tick); }
    /* what takes 3.1's down: nothing, and the same thing twice. Only for ours */
    if (strstr((char *)lib[1]->lib_IdString, "OpenKick")) { struct DiskObject *d; struct FreeList f; memset(&f, 0, sizeof(f)); side = 1; FreeDiskObject_(0); FreeFreeList_(&f); FreeAlloc_(&f, 100, 0); FreeFreeList_(&f); FreeFreeList_(&f);
        d = GetDiskObject_("SYS:Prefs"); FreeDiskObject_(d); FreeDiskObject_(d); free0 = AvailMem(0); puts("B: freed nothing and freed twice, still here"); }
    printf("=== %d tests, %d differences, %d known\n", tests, fails, known);
    return fails ? 5 : 0;
}
