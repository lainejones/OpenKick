/* SPDX-License-Identifier: MPL-2.0 */
/* dosfile GROUP... [SEED COUNT] - what dos.library sends to a file system. It mounts one of its own, TST:, that writes down every packet and answers as told.
 * Run by tests/dostest.py. Groups: names lock file more link error multi nameof exall buf vbuf fmt rbuf */
#include <exec/exec.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/exall.h>
#include <dos/datetime.h>
#include <dos/stdio.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct Process *me; static ULONG seed = 1; static int count = 300;
static ULONG rnd(ULONG n) { seed = seed * 1103515245 + 12345; return (seed >> 12 & 0xfffff) % n; }

/* ---- the file system ---- */
static struct MsgPort *port; static char lg[6000]; static volatile int ln, quit; static struct DosList *dev, *vol;
static volatile LONG fail, failat, failn, npk, wfail, sizeleft;   /* packets from number failat, failn of them, fail with this error */
static ULONG written;            /* sum of all that was written, and where: the same however it is cut up */
static LONG pos, size = 1000, wide = 8; static char *goal = "TST:real"; static LONG failtype; static int nlock, different;
static char *failname; static LONG failnth, nth, linktype;       /* a Locate of this name fails, or the so manieth packet of failtype; the type of the entries with odd numbers */
static LONG interactive, curvol = DOSTRUE;       /* the answer to ACTION_CURRENT_VOLUME */
static struct { WORD t; char *n, *a; } kind[] = { { 8, "Locate", "lbn" }, { 15, "FreeLock", "l" }, { 16, "Delete", "lb" }, { 17, "Rename", "lblb" }, { 18, "Buffers", "n" }, { 19, "CopyDir", "l" }, { 20, "WaitChar", "n" }, { 21, "Protect", "xlbn" },
    { 22, "MakeDir", "lb" }, { 23, "Examine", "lp" }, { 24, "ExNext", "lp" }, { 25, "DiskInfo", "p" }, { 26, "Info", "lp" }, { 28, "Comment", "xlbb" }, { 29, "Parent", "l" }, { 31, "Inhibit", "n" }, { 34, "Date", "xlbd" }, { 40, "SameLock", "ll" },
    { 82, "Read", "npn" }, { 87, "Write", "nwn" }, { 994, "ScreenMode", "n" }, { 1004, "Update", "flb" }, { 1005, "Input", "flb" }, { 1006, "Output", "flb" }, { 1007, "End", "n" }, { 1008, "Seek", "nnn" }, { 1020, "Format", "bn" }, { 1021, "MakeLink", "lbqn" },
    { 1022, "SetSize", "nnn" }, { 1024, "ReadLink", "lspn" }, { 1026, "FromLock", "fl" }, { 1027, "IsFS", "" }, { 1028, "ChangeMode", "nqn" }, { 1030, "CopyDirFH", "n" }, { 1031, "ParentFH", "n" }, { 1033, "ExAll", "lpnnp" }, { 1034, "ExamineFH", "np" }, { 1035, "ExAllEnd", "lpnnp" },
    { 1036, "Owner", "xlbn" }, { 9, "Relabel", "b" }, { 2008, "LockRec", "nnnnn" }, { 2009, "UnLockRec", "nnn" }, { 4097, "AddNotify", "p" }, { 4098, "RemNotify", "p" }, { 0 } };
static void add(const char *f, ...) { va_list v; __builtin_va_start(v, f); if (ln < 5700) ln += vsprintf(lg + ln, f, v); __builtin_va_end(v); }
static struct { struct FileLock l; int up; ULONG pad[2]; } *pool;
static BPTR newlock(LONG acc, int up) { struct FileLock *l; int i = nlock++ % 300; l = (struct FileLock *)((UBYTE *)pool + i * 32); l->fl_Link = 0; l->fl_Key = nlock; l->fl_Access = acc; l->fl_Task = port; l->fl_Volume = MKBADDR(vol); ((LONG *)l)[5] = up; return MKBADDR(l); }
static char letter(LONG p) { return p % 37 == 36 ? '\n' : p % 91 == 90 ? ' ' : 'a' + p % 23; }
static void fib(struct FileInfoBlock *f, LONG key, int up) { char n[20]; f->fib_DiskKey = key; f->fib_DirEntryType = f->fib_EntryType = 2; sprintf(n, up ? "obj%d" : "TstVol", up); f->fib_FileName[0] = strlen(n); strcpy(f->fib_FileName + 1, n); f->fib_Protection = 0; f->fib_Size = 5; f->fib_NumBlocks = 1; f->fib_Date.ds_Days = 5000; f->fib_Date.ds_Minute = f->fib_Date.ds_Tick = 0; f->fib_Comment[0] = 0; f->fib_Comment[1] = 0; }
static void lname(BPTR b) { struct FileLock *l = BADDR(b); if (!l) add("0"); else if (l->fl_Task != port) add("foreign"); else add("L%ld", l->fl_Key); }
static void answer(struct DosPacket *p)
{
    LONG *a = &p->dp_Arg1, r = DOSTRUE, e = 0; int i, k; char *f; UBYTE *b;
    for (k = 0; kind[k].n && kind[k].t != p->dp_Type; k++) ;
    if (!kind[k].n) { add(" %ld()", p->dp_Type); npk++; if (p->dp_Type == 7) ReplyPkt(p, curvol, 3); else ReplyPkt(p, DOSTRUE, 0); return; }
    add(" %s(", kind[k].n);
    for (f = kind[k].n ? kind[k].a : "nnnn", i = 0; *f; f++, i++) { if (i) add(","); switch (*f) {
        case 'l': lname(a[i]); break; case 'b': b = BADDR(a[i]); if (!b) add("nil"); else add("'%.*s%s'", b[0] > 60 ? 60 : b[0], b + 1, b[0] > 60 ? "..." : ""), b[0] > 60 ? add("%d", b[0]) : (void)0; break; case 'n': add("%ld", a[i]); break;
        case 'x': break; case 'f': add("%s%s", a[i] ? "fh" : "0", a[i] && ((struct FileHandle *)BADDR(a[i]))->fh_Type == port ? "+" : ""); break; case 'p': add("%s", a[i] ? "buf" : "0"); break; case 's': add("\"%s\"", (char *)a[i]); break; case 'q': add("ptr"); break; case 'd': add("%ld:%ld:%ld", ((LONG *)a[i])[0], ((LONG *)a[i])[1], ((LONG *)a[i])[2]); break;
        case 'w': { int j; add("\""); for (j = 0; j < wide && j < a[2]; j++) { char c = ((char *)a[i])[j]; if (c >= 32 && c < 127) add("%c", c); else add("\\%02x", (UBYTE)c); } add("\""); } break; } }
    add(")"); npk++;
    if (fail && failname ? p->dp_Type == 8 && !strcmp((char *)BADDR(a[1]) + 1, failname) && ((UBYTE *)BADDR(a[1]))[0] == strlen(failname) : fail && failnth ? p->dp_Type == failtype && ++nth == failnth : fail && npk >= failat && npk < failat + failn && p->dp_Type != 15 && p->dp_Type != 1024 && (!failtype || p->dp_Type == failtype)) { r = p->dp_Type == 82 || p->dp_Type == 87 || p->dp_Type == 1008 ? -1 : 0; e = fail; }
    else switch (p->dp_Type) {
        case 8: r = newlock(a[2], 3); break; case 22: r = newlock(-1, 3); break; case 19: r = a[0] ? newlock(-2, ((LONG *)BADDR(a[0]))[5]) : 0; break; case 1030: r = newlock(-2, 3); break; case 1031: r = newlock(-2, 2); break;
        case 29: { int up = a[0] ? ((LONG *)BADDR(a[0]))[5] : 0; r = up ? newlock(-2, up - 1) : 0; } break;
        case 23: { struct FileLock *l = BADDR(a[0]); fib(BADDR(a[1]), l ? l->fl_Key : 0, l ? ((LONG *)l)[5] : 0); } break; case 24: { struct FileInfoBlock *x = BADDR(a[1]); if (x->fib_DiskKey >= 1000 + 4) { r = 0; e = ERROR_NO_MORE_ENTRIES; } else { LONG n = x->fib_DiskKey < 1000 ? 1000 : x->fib_DiskKey + 1; fib(x, n, n - 990); if (n & 1) x->fib_DirEntryType = x->fib_EntryType = linktype ? linktype : -3; } } break; case 1034: fib(BADDR(a[1]), 7, 7); break;
        case 1004: case 1005: case 1006: case 1026: { struct FileHandle *h = BADDR(a[0]); h->fh_Arg1 = 42; if (interactive) h->fh_Port = (APTR)DOSTRUE; pos = 0; } break;
        case 82: { LONG n = a[2]; UBYTE *t = (UBYTE *)a[1]; if (n > size - pos) n = size - pos; if (n < 0) n = 0; if (sizeleft && n > sizeleft) n = sizeleft; r = n; while (n-- > 0) *t++ = letter(pos++); } break;
        case 87: { UBYTE *t = (UBYTE *)a[1]; LONG n = r = a[2]; while (n-- > 0) { written += (*t++ + 1) * (ULONG)(pos % 9973 + 1); pos++; } } break; case 1008: r = pos; pos = a[2] < 0 ? a[1] : a[2] > 0 ? size + a[1] : pos + a[1]; break;
        case 1022: r = a[1]; break; case 1024: r = strlen(strcpy((char *)a[2], goal)); if (failn > 1) failn = 0; else fail = 0; break; case 1033: case 1035: r = 0; e = ERROR_ACTION_NOT_KNOWN; break; case 1021: break; case 40: r = different ? 0 : DOSTRUE; break;
        case 25: case 26: memset(BADDR(a[p->dp_Type == 26]), 0, sizeof(struct InfoData)); break;
    }
    ReplyPkt(p, r, e);
}
static void handler(void) { struct Process *h = (struct Process *)FindTask(0); port = &h->pr_MsgPort; while (!quit) answer(WaitPkt()); quit = 2; }

/* ---- asking ---- */
static LONG r_, e_; static char keep[6000];
static LONG err(void) { LONG e = IoErr(), i; if (e < 10000) return e; for (i = 0; i < 300; i++) if (BADDR(e) == (APTR)((UBYTE *)pool + i * 32)) return 10000 + ((struct FileLock *)BADDR(e))->fl_Key; return 9999; }     /* DeviceProc() leaves a lock there */
static void begin(void) { ln = 0; lg[0] = 0; npk = 0; SetIoErr(77); }
static void out(const char *what, int ptr) { strcpy(keep, lg); printf("%s: ", what); if (ptr && r_) printf("yes"); else printf("%ld", r_); printf(" err %ld |%s\n", e_, keep); fflush(stdout); }
#define ASK(what, x) (begin(), r_ = (LONG)(x), e_ = err(), out(what, 0), r_)
#define PTR(what, x) (begin(), r_ = (LONG)(x), e_ = err(), out(what, 1), r_)
static int peek;
static void fh(BPTR f) { struct FileHandle *h = BADDR(f); if (!h) return; if (peek) { int i; printf("   raw"); for (i = 0; i < 13; i++) printf(" %lx", ((ULONG *)h)[i]); printf("\n"); }
    printf("   link %d port %ld mine %d buf %d pos %ld end %ld arg %ld %ld\n", h->fh_Link != 0, (LONG)h->fh_Port, h->fh_Type == port, h->fh_Buf != 0, h->fh_Pos, h->fh_End, h->fh_Arg1, h->fh_Arg2); }
static void failing(LONG e, int at, int n) { fail = e; failat = at; failn = n; }

static char long1[400];
static char *nm[] = { "TST:a/b", "TST:", "a/b", "", ":x", "/x", "TSTVOL:q", "TSTM:x", "TSTA:x/y", "TSTA:", "TSTN:z", "NOSUCH:x", "NIL:", "nil:x", "*", "CONSOLE:", "TST:a:b", "TST", 0 };
static void names(void)
{
    int i; LONG x; static LONG md[] = { MODE_OLDFILE, MODE_NEWFILE, MODE_READWRITE, 0, 1003 };
    for (i = 0; nm[i]; i++) { char w[80]; int k;
        sprintf(w, "Lock %.20s", nm[i]); if ((x = PTR(w, Lock(nm[i], ACCESS_READ)))) { PTR(" UnLock", (UnLock(x), 0)); }
        if (!strcmp(nm[i], "*") || !strcmp(nm[i], "CONSOLE:")) continue;
        for (k = 0; k < (i ? 1 : 5); k++) { sprintf(w, "Open %.20s %ld", nm[i], md[k]); x = PTR(w, Open(nm[i], md[k])); fh(x); if (x) ASK(" Close", Close(x)); }
        sprintf(w, "DeviceProc %.20s", nm[i]); PTR(w, DeviceProc(nm[i])); printf("   mine %d err %ld\n", (struct MsgPort *)r_ == port, e_);
    }
    PTR("Lock mode 0", x = Lock("TST:a", 0)); UnLock(x); PTR("Lock exclusive", x = Lock("TST:a", -1)); UnLock(x);
}
static void each(const char *t, char *n)
{
    char w[60]; struct DateStamp d; d.ds_Days = 1; d.ds_Minute = 2; d.ds_Tick = 3; BPTR x;
#define W(s) (sprintf(w, "%s%s %.20s", t, s, n), w)
    PTR(W("Lock"), x = Lock(n, -2)); if (x) UnLock(x); PTR(W("Open"), x = Open(n, MODE_OLDFILE)); if (x) Close(x); PTR(W("CreateDir"), x = CreateDir(n)); if (x) UnLock(x);
    ASK(W("DeleteFile"), DeleteFile(n)); ASK(W("SetComment"), SetComment(n, "hello")); ASK(W("SetProtection"), SetProtection(n, 5)); ASK(W("SetFileDate"), SetFileDate(n, &d)); ASK(W("SetOwner"), SetOwner(n, 0x10002)); ASK(W("Rename"), Rename(n, "TST:new"));
    ASK(W("Rename to"), Rename("TST:old", n)); ASK(W("MakeLink soft"), MakeLink(n, (LONG)"TST:goal", 1)); x = Lock("TST:goal", -2); ASK(W("MakeLink hard"), MakeLink(n, x, 0)); UnLock(x);
    ASK(W("Inhibit"), Inhibit(n, -1)); ASK(W("AddBuffers"), AddBuffers(n, 7)); ASK(W("Relabel"), Relabel(n, "lab")); ASK(W("Format"), Format(n, "lab", ID_FFS_DISK)); ASK(W("IsFileSystem"), IsFileSystem(n));
}
static void more(void) { each("", "TST:a/b"); each("", "a"); each("", "TST:"); each("", "NOSUCH:x"); each("", "NIL:"); Rename("a", "RAM:b"); printf("over two %ld\n", IoErr()); ASK("comment none", SetComment("TST:a", "")); { char c[100]; memset(c, 'c', 99); c[99] = 0; ASK("comment long", SetComment("TST:a", c)); } }
static void error(void) { static LONG e[] = { 205, 209, 202, 210, 218, 225, 226, 0 }; int i; char t[20]; APTR w = me->pr_WindowPtr; me->pr_WindowPtr = (APTR)-1; for (i = 0; e[i]; i++) { sprintf(t, "%ld ", e[i]); failing(e[i], 1, 1000); each(t, "TST:a/b"); } fail = 0; me->pr_WindowPtr = w; }
static void linkg(void) { int i; for (i = 0; i < 3; i++) {
    BPTR x; struct DateStamp d; memset(&d, 0, sizeof(d)); 
#define L(s, y) failing(233, 1, 1); PTR(i == 0 ? s : i == 1 ? s " rel" : s " multi", y)
    char *n = i == 0 ? "TST:a/l/c" : i == 1 ? "l" : "TSTM:l"; L("Lock", x = Lock(n, -2)); if (x) UnLock(x); L("Open", x = Open(n, 1005)); if (x) Close(x); L("Open new", x = Open(n, 1006)); if (x) Close(x); L("CreateDir", x = CreateDir(n)); if (x) UnLock(x); L("Delete", DeleteFile(n)); L("Comment", SetComment(n, "x")); L("Protect", SetProtection(n, 1)); L("Date", SetFileDate(n, &d)); L("Rename", Rename(n, "TST:n")); L("Rename to", Rename("TST:o", n)); L("MakeLink", MakeLink(n, (LONG)"g", 1)); L("Owner", SetOwner(n, 1)); }
    fail = 0; { char b[80]; memset(b, 0, 80); ASK("ReadLink", ReadLink(port, 0, "a/l/c", b, 80)); printf("   \"%s\"\n", b); } }
static void multi(void) { int i; for (i = 1; i < 4; i++) { static LONG er[] = { 205, 202, 0 }; int k; for (k = 0; er[k]; k++) { BPTR x; char w[60]; struct DateStamp d; memset(&d, 0, sizeof(d));
#define M(s, y) failing(er[k], 1, i); sprintf(w, "%d times %ld " s, i, er[k]); PTR(w, y)
    M("Lock", x = Lock("TSTM:x", -2)); if (x) UnLock(x); M("Open", x = Open("TSTM:x", 1005)); if (x) Close(x); M("Open new", x = Open("TSTM:x", 1006)); if (x) Close(x); M("Open rw", x = Open("TSTM:x", 1004)); if (x) Close(x); M("CreateDir", x = CreateDir("TSTM:x")); if (x) UnLock(x); M("Delete", DeleteFile("TSTM:x")); M("Comment", SetComment("TSTM:x", "c")); M("Protect", SetProtection("TSTM:x", 1)); M("Date", SetFileDate("TSTM:x", &d)); M("Rename", Rename("TSTM:x", "TSTM:y")); M("MakeLink", MakeLink("TSTM:x", (LONG)"g", 1)); M("Owner", SetOwner("TSTM:x", 1)); } } fail = 0; }

static void lockg(void)
{
    int i; static LONG er[] = { 0, 205, 209, 226 }; for (i = 0; i < 4; i++) { BPTR a = Lock("TST:a", -2), b = Lock("TST:b", -2), x, f = Open("TST:f", 1005), ram = Lock("RAM:", -2); struct FileInfoBlock *z = AllocDosObject(DOS_FIB, 0); struct InfoData *id = (APTR)z; int k;
        failing(er[i], 1, er[i] ? 1000 : 0); printf("== with error %ld\n", er[i]);
        PTR("DupLock", x = DupLock(a)); fail = 0; if (x) UnLock(x); fail = er[i]; PTR("DupLock 0", x = DupLock(0)); if (x) UnLock(x); PTR("UnLock 0", (UnLock(0), 0)); ASK("Examine", Examine(a, z)); ASK("ExNext", ExNext(a, z)); ASK("Info", Info(a, id)); PTR("ParentDir", x = ParentDir(a)); if (x) UnLock(x); PTR("ParentDir 0", x = ParentDir(0)); if (x) UnLock(x); ASK("Examine 0", Examine(0, z)); ASK("Info 0", Info(0, id));
        ASK("SameLock", SameLock(a, b)); ASK("SameLock itself", SameLock(a, a)); ASK("SameLock foreign", SameLock(a, ram)); ASK("SameLock 0", SameLock(a, 0)); ASK("SameLock 0 0", SameLock(0, 0)); ASK("SameDevice", SameDevice(a, b)); ASK("SameDevice foreign", SameDevice(a, ram)); ASK("SameDevice 0", SameDevice(a, 0));
        ASK("ChangeMode lock", ChangeMode(CHANGE_LOCK, a, -1)); ASK("ChangeMode fh", ChangeMode(CHANGE_FH, f, 1006)); PTR("DupLockFromFH", x = DupLockFromFH(f)); if (x) UnLock(x); PTR("ParentOfFH", x = ParentOfFH(f)); if (x) UnLock(x); ASK("ExamineFH", ExamineFH(f, z)); ASK("SetFileSize", SetFileSize(f, 10, 0)); ASK("SetFileSize end", SetFileSize(f, -5, 1)); ASK("SetMode", SetMode(f, 1)); ASK("IsInteractive", IsInteractive(f)); ASK("WaitForChar", WaitForChar(f, 5000)); x = Lock("TST:g", -2); PTR("OpenFromLock", x ? OpenFromLock(x) : 0); if (r_) { fh(r_); fail = 0; Close(r_); fail = er[i]; } PTR("OpenFromLock 0", OpenFromLock(0));
        for (k = 0; k < 3; k++) { char w[90], bf[60]; static int s[] = { 60, 9, 0 }; memset(bf, '#', 60); bf[59] = 0; begin(); r_ = NameFromLock(k ? a : a, bf, s[k]); e_ = IoErr(); sprintf(w, "NameFromLock %d \"%.20s\"", s[k], bf); out(w, 0); memset(bf, '#', 60); bf[59] = 0; begin(); r_ = NameFromFH(f, bf, s[k]); e_ = IoErr(); sprintf(w, "NameFromFH %d \"%.20s\"", s[k], bf); out(w, 0); }
        { char bf[60]; begin(); r_ = NameFromLock(0, bf, 60); e_ = IoErr(); out(bf, 0); begin(); r_ = NameFromLock(ram, bf, 60); e_ = IoErr(); out(bf, 0); BPTR t = Lock("RAM:T", -2); if (t) { NameFromLock(t, bf, 60); puts(bf); UnLock(t); } }
        fail = 0; UnLock(a); UnLock(b); UnLock(ram); Close(f); FreeDosObject(DOS_FIB, z); }
}
static void file(void)
{
    int i; static LONG er[] = { 0, 212, 221 }; for (i = 0; i < 3; i++) { BPTR f = Open("TST:f", 1004); char b[600]; APTR w = me->pr_WindowPtr; printf("== with error %ld\n", er[i]); me->pr_WindowPtr = (APTR)-1; failing(er[i], 1, er[i] ? 1000 : 0);
        ASK("Read", Read(f, b, 100)); ASK("Read 0", Read(f, b, 0)); ASK("Read much", Read(f, b, 600)); ASK("Write", Write(f, "hello", 5)); ASK("Write 0", Write(f, "", 0)); ASK("Seek", Seek(f, 10, -1)); ASK("Seek cur", Seek(f, 10, 0)); ASK("Seek end", Seek(f, -10, 1)); ASK("Read at end", Read(f, b, 100)); ASK("Read at end", Read(f, b, 100)); fh(f); ASK("Close", Close(f)); if (!r_ && er[i]) { fail = 0; } fail = 0; me->pr_WindowPtr = w; }
    { BPTR f = Open("NIL:", 1005); char b[10]; fh(f); ASK("NIL Read", Read(f, b, 10)); ASK("NIL Write", Write(f, b, 10)); ASK("NIL Seek", Seek(f, 0, 0)); ASK("NIL inter", IsInteractive(f)); ASK("NIL Wait", WaitForChar(f, 100)); ASK("NIL FGetC", FGetC(f)); ASK("NIL FPutC", FPutC(f, 65)); ASK("NIL Flush", Flush(f)); ASK("NIL SetMode", SetMode(f, 1)); ASK("NIL DupLock", DupLockFromFH(f)); /* ExamineFH() and SetFileSize() send a packet to nobody */ ASK("NIL Close", Close(f)); ASK("Close 0", Close(0)); }
    interactive = 1; { BPTR f = Open("TST:c", 1005); fh(f); ASK("inter", IsInteractive(f)); ASK("inter FPuts", FPuts(f, "a\nb")); ASK("inter FPutC", FPutC(f, '\n')); ASK("inter FGetC", FGetC(f)); ASK("Close", Close(f)); } interactive = 0;
}
static void exall(void)
{
    BPTR l = Lock("TST:d", -2); int t, n; struct ExAllControl *c; static ULONG ab[300]; char *b = (char *)ab; UBYTE pt[40]; static struct { int size, type; char *pat; } q[] = { { 1000, 1, 0 }, { 1000, 2, 0 }, { 1000, 7, 0 }, { 1000, 8, 0 }, { 1000, 0, 0 }, { 60, 3, 0 }, { 60, 7, 0 }, { 10, 1, 0 }, { 1000, 2, "#?1#?" }, { 0 } };
    for (t = 0; q[t].size; t++) { c = AllocDosObject(DOS_EXALLCONTROL, 0); if (q[t].pat) { ParsePatternNoCase(q[t].pat, pt, 40); c->eac_MatchString = pt; } printf("== size %d type %d %s\n", q[t].size, q[t].type, q[t].pat ? q[t].pat : "");
        for (n = 0; n < 8; n++) { struct ExAllData *d = (APTR)b; LONG e; int i; ASK("ExAll", ExAll(l, d, q[t].size, q[t].type, c)); e = e_; printf("   entries %ld:", c->eac_Entries); for (i = 0; d && i < (int)c->eac_Entries; i++, d = d->ed_Next) { printf(" %s@%ld", d->ed_Name, (LONG)d - (LONG)b); if (q[t].type > 1) printf(" %ld", d->ed_Type); if (q[t].type > 2) printf(" %ld", d->ed_Size); if (q[t].type > 3) printf(" %lx", d->ed_Prot); if (q[t].type > 4) printf(" %ld", d->ed_Days); if (q[t].type > 6) printf(" '%s'", d->ed_Comment ? (char *)d->ed_Comment : "none"); } printf("\n"); if (!r_ || q[t].size == 10) break; if (n == 2 && t == 6) { PTR("ExAllEnd", (ExAllEnd(l, (APTR)b, q[t].size, q[t].type, c), 0)); break; } (void)e; }
        FreeDosObject(DOS_EXALLCONTROL, c); }
    UnLock(l);
}
/* ---- buffered ---- */
static void show(const char *b, int n) { int i; printf(" \""); for (i = 0; i < n && i < 50; i++) if (b[i] >= 32 && b[i] < 127) putchar(b[i]); else printf("\\%02x", (UBYTE)b[i]); printf("\"\n"); }
static void buf(void)
{
    static char big[2100]; BPTR f; char b[600]; int i; 
    f = Open("TST:f", 1005); ASK("FGetC", FGetC(f)); fh(f); ASK("FGetC", FGetC(f)); fh(f); ASK("UnGetC", UnGetC(f, 'X')); fh(f); ASK("FGetC", FGetC(f)); ASK("UnGetC -1", UnGetC(f, -1)); fh(f); ASK("UnGetC again", UnGetC(f, -1)); fh(f); ASK("UnGetC third", UnGetC(f, 'q')); fh(f); ASK("FGetC", FGetC(f)); ASK("FGetC", FGetC(f)); fh(f);
    memset(b, '#', 600); PTR("FGets 20", FGets(f, b, 20)); show(b, 22); fh(f); memset(b, '#', 600); PTR("FGets 100", FGets(f, b, 100)); show(b, 40); fh(f); memset(b, '#', 600); PTR("FGets 1", FGets(f, b, 1)); show(b, 3); /* 0: 3.1 reads a whole line */ memset(b, '#', 600); PTR("FGets 2", FGets(f, b, 2)); show(b, 4); ASK("FRead 10x5", FRead(f, b, 10, 5)); show(b, 50); fh(f); ASK("FRead 0", FRead(f, b, 0, 5)); ASK("FRead x0", FRead(f, b, 5, 0)); ASK("FRead 300", FRead(f, b, 300, 1)); show(b, 40); fh(f);
    ASK("Read behind it", Read(f, b, 5)); show(b, 5); fh(f); ASK("Seek", Seek(f, 0, 0)); fh(f); ASK("Flush", Flush(f)); fh(f); ASK("FGetC", FGetC(f)); fh(f); ASK("Seek 3", Seek(f, 3, -1)); fh(f); ASK("FGetC", FGetC(f)); ASK("FRead rest", FRead(f, big, 100, 20)); fh(f); ASK("FGetC end", FGetC(f)); fh(f); ASK("FGetC end", FGetC(f)); ASK("UnGetC end", UnGetC(f, -1)); fh(f); ASK("FGetC", FGetC(f)); PTR("FGets end", FGets(f, b, 30)); ASK("Close", Close(f));
    f = Open("TST:f", 1005); ASK("UnGetC first", UnGetC(f, 'A')); fh(f); ASK("FGetC", FGetC(f)); fh(f); ASK("UnGetC -1 first", UnGetC(f, -1)); ASK("Close", Close(f));
    f = Open("TST:f", 1006); ASK("FPutC", FPutC(f, 'a')); fh(f); ASK("FPutC nl", FPutC(f, '\n')); fh(f); ASK("FPuts", FPuts(f, "hello\nworld")); fh(f); ASK("FWrite", FWrite(f, "0123456789", 2, 5)); fh(f); memset(b, 'z', 600); ASK("FWrite big", FWrite(f, b, 300, 1)); fh(f); ASK("FWrite bigger", FWrite(f, b, 100, 6)); fh(f); ASK("Write", Write(f, "raw", 3)); fh(f); ASK("FPutC", FPutC(f, 300)); ASK("Seek", Seek(f, 0, 0)); fh(f); ASK("FPutC", FPutC(f, 'q')); ASK("Flush", Flush(f)); fh(f); ASK("Flush", Flush(f)); ASK("FPutC", FPutC(f, 'q')); ASK("FGetC after", FGetC(f)); fh(f); ASK("FPutC after", FPutC(f, 'r')); fh(f); ASK("FPutC", FPutC(f, 's')); ASK("Close", Close(f));
    f = Open("TST:f", 1006); for (i = 0; i < 230; i++) { begin(); r_ = FPutC(f, 'a' + i % 26); e_ = IoErr(); if (npk) { printf("%d ", i); out("FPutC wrote", 0); fh(f); } } failing(221, 1, 1000); me->pr_WindowPtr = (APTR)-1; ASK("Flush full", Flush(f)); fh(f); ASK("FPutC full", FPutC(f, 'x')); ASK("FPuts full", FPuts(f, "yy")); ASK("Close full", Close(f)); fail = 0; 
    f = Open("TST:f", 1005); failing(212, 1, 1000); me->pr_WindowPtr = (APTR)-1; ASK("FGetC error", FGetC(f)); fh(f); PTR("FGets error", FGets(f, b, 10)); ASK("FRead error", FRead(f, b, 5, 5)); fail = 0;  Close(f);
}
static void vbuf(void)
{
    static LONG tp[] = { BUF_LINE, BUF_FULL, BUF_NONE, 7 }; int t, z; static ULONG own[200];
    for (t = 0; t < 4; t++) for (z = 0; z < 4; z++) { static LONG sz[] = { -1, 0, 100, 1000 }; char w[60]; BPTR f = Open("TST:v", 1006); sprintf(w, "SetVBuf type %ld size %ld", tp[t], sz[z]); ASK(w, SetVBuf(f, 0, tp[t], sz[z])); fh(f); ASK("FPuts", FPuts(f, "one\ntwo\nthree")); fh(f); ASK("FPutC", FPutC(f, '\n')); ASK("FWrite", FWrite(f, "a\nb", 1, 3)); fh(f); ASK("Flush", Flush(f)); fflush(stdout); /* Close() after SetVBuf() may crash 3.1 */ }
    { BPTR f = Open("TST:v", 1005); ASK("own buffer", SetVBuf(f, (STRPTR)own, BUF_FULL, 300)); fh(f); ASK("FGetC", FGetC(f)); printf("   in it %d\n", own[0] != 0); fh(f); }
}
typedef LONG (*vfwf)(void); static LONG vfw(BPTR f, char *s, LONG *a) { register LONG d1 __asm("d1") = f; register char *d2 __asm("d2") = s; register LONG *d3 __asm("d3") = a; register void *a6 __asm("a6") = DOSBase; register LONG d0 __asm("d0"); __asm volatile("jsr a6@(-348:W)" : "=r"(d0), "+r"(d1) : "r"(d2), "r"(d3), "r"(a6) : "a0", "a1", "cc", "memory"); return d0; }
static void fmt(void)
{
    BPTR f = Open("TST:p", 1006); LONG a[8]; int i; wide = 300; static char *q[] = { "plain", "%ld|%5ld|%05ld|%-5ld|", "%lx %s %lc %%", "%s\n%s\n", "", 0 }, *w[] = { "%S|%T5|%N|%X4|%O6|%I5|%C|%U4|%%|", "%$%N", "%s%$ %n", "%Q", "%S%Ta|", "plain", 0 };
    for (i = 0; q[i]; i++) { a[0] = i == 2 ? 255 : i == 3 ? (LONG)"line" : 42; a[1] = i == 2 || i == 3 ? (LONG)"str" : -7; a[2] = 65; a[3] = 9; ASK("VFPrintf", VFPrintf(f, q[i], a)); fh(f); ASK(" Flush", Flush(f)); }
    a[0] = (LONG)"str"; a[1] = (LONG)"tab"; a[2] = -123; a[3] = 0xabcd; a[4] = 64; a[5] = 77; a[6] = 66; a[7] = 5;
    for (i = 0; w[i]; i++) { static LONG y[] = { 1, 5 }; ASK("VFWritef", vfw(f, w[i], i == 1 ? y : a)); ASK(" Flush", Flush(f)); }
    for (i = 0; i < 2; i++) { ULONG big[40]; int k; for (k = 0; k < 40; k++) big[k] = k; ASK("long one", VFPrintf(f, "%ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld and a text that goes on and on, so that the buffer of the handle must be written out in between, whatever the size of it may be, on and on and on it goes, until there are more than two hundred characters\n", big)); fh(f); }
    { BPTR o = SelectOutput(f); LONG r[8], e[8]; SetIoErr(77); begin(); r[0] = PutStr("put"); e[0] = IoErr(); r[1] = WriteChars("chars", 3); e[1] = IoErr(); r[2] = VPrintf("%ld", a + 7); e[2] = IoErr(); SetIoErr(77); r[3] = PrintFault(205, "head"); e[3] = IoErr(); r[4] = PrintFault(0, "none"); e[4] = IoErr(); r[5] = PrintFault(999, 0); e[5] = IoErr(); Flush(f); SelectOutput(o); strcpy(keep, lg); for (i = 0; i < 6; i++) printf("out %d: %ld %ld\n", i, r[i], e[i]); puts(keep); }
    Close(f);
}
/* any calls in any order */
static void rbuf(void)
{
    BPTR f = Open("TST:r", 1004); char b[400], w[80]; int n; sizeleft = 0;
    for (n = 0; n < count; n++) { int k = rnd(13), a = 1 + rnd(rnd(3) ? 12 : 330), c = 1 + rnd(4); memset(b, k < 5 ? '#' : 'A' + n % 26, 400);
        if (a * c > 390) c = 1;
        switch (k) { case 0: case 1: ASK("FGetC", FGetC(f)); break; case 2: sprintf(w, "FGets %d", a); PTR(w, FGets(f, b, a)); if (r_) show(b, a); break; case 3: sprintf(w, "FRead %d %d", a, c); ASK(w, FRead(f, b, a, c)); show(b, 20); break; case 4: if (!((struct FileHandle *)BADDR(f))->fh_Buf) { FGetC(f); }         /* without a buffer 3.1 writes the next character to address 0 */
                if (((struct FileHandle *)BADDR(f))->fh_Pos <= 0) c = 1;        /* nowhere to put a character, 3.1 does it all the same */
                sprintf(w, "UnGetC %d", c - 2 ? -1 : 'U'); ASK(w, UnGetC(f, c - 2 ? -1 : 'U')); break;
            case 5: case 6: ASK("FPutC", FPutC(f, a == 3 ? '\n' : 'A' + a % 26)); break; case 7: b[a] = 0; if (a > 5) b[a / 2] = '\n'; sprintf(w, "FPuts %d", a); ASK(w, FPuts(f, b)); break; case 8: sprintf(w, "FWrite %d %d", a, c); ASK(w, FWrite(f, b, a, c)); break; case 9: ASK("Flush", Flush(f)); break;
            case 10: sprintf(w, "Seek %d", a); ASK(w, Seek(f, a, rnd(2) ? -1 : 0)); break; case 11: sprintf(w, "Read %d", a); ASK(w, Read(f, b, a)); show(b, 10); break; case 12: sprintf(w, "Write %d", a); ASK(w, Write(f, b, a)); break; }
        fh(f); if (n % 60 == 59) { ASK("Close", Close(f)); f = Open("TST:r", 1004); sizeleft = rnd(2) ? 0 : 1 + rnd(50); } }
    ASK("Close", Close(f)); sizeleft = 0;
}

/* any calls in any order, but only what a program sees, not the packets: for our own way of sending them (dospatch FAST) */
static void mix(void)
{
    BPTR f = Open("TST:m", 1004); static char b[5000]; int n, last = -1; ULONG h; LONG r = 0; size = 20000; interactive = 0;
    for (n = 0; n < count; n++) { int k = rnd(12), a = 1 + (rnd(3) ? rnd(20) : rnd(1200)), c = 1 + rnd(4), i; memset(b, k < 5 ? '#' : 'A' + n % 26, a * c + 9);
        switch (k) { case 0: r = last = FGetC(f); break; case 1: r = FGets(f, b, a) != 0; break; case 2: case 3: r = FRead(f, b, a, c); break; case 4: r = last < 0 ? 0 : UnGetC(f, rnd(2) ? -1 : 'U'); break;
            case 5: r = FPutC(f, a & 1 ? '\n' : 'q'); break; case 6: b[a] = 0; for (i = rnd(90); i < a; i += 1 + rnd(200)) b[i] = '\n'; r = FPuts(f, b); break; case 7: for (i = rnd(90); i < a; i += 1 + rnd(200)) b[i] = '\n'; r = FWrite(f, b, a, c); break; case 8: r = Flush(f); break;
            case 9: r = Seek(f, rnd(15000), -1); break; case 10: r = Seek(f, rnd(300), 0); break; case 11: { LONG v[3]; b[a] = 0; v[0] = n; v[1] = (LONG)b; v[2] = a; r = VFPrintf(f, "%ld %s\n%5ld", v); } break; }
        if (k) last = -1;
        for (h = 0, i = 0; k < 5 && i < a * c; i++) h = h * 31 + b[i];
        printf("%d %d %d: %ld %lx\n", k, a, c, r, h);
        if (n % 40 == 39) { LONG at; Flush(f); at = pos; r = Close(f); printf("Close %ld, written %lx, at %ld\n", r, written, at); fflush(stdout); interactive = rnd(3) == 0; f = Open("TST:m", 1004); if (rnd(3) == 0) SetVBuf(f, 0, rnd(3), rnd(2) ? -1 : 300); sizeleft = rnd(2) ? 0 : 1 + rnd(500); } }
    interactive = 0; printf("Close %ld", Close(f)); printf(", written %lx\n", written); size = 1000; sizeleft = 0;
}

/* how much in a second, with a file of 40000 bytes in RAM: */
static LONG now(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static void fspeed(void)
{
    static char *n[] = { "FGetC, KB", "FGets, KB", "FRead 16, KB", "FRead 4096, KB", "FPutC, KB", "FPuts, KB", "FWrite 16, KB", "FWrite 4096, KB", "VFPrintf, lines", "Open and Close", "Lock and UnLock", "Examine", "ExNext", "NameFromLock", "Read 16, calls", "Seek", "DateStamp, IoErr" }; static char b[4100]; int k, i; struct FileInfoBlock *z = AllocDosObject(DOS_FIB, 0);
    BPTR f = Open("RAM:speed", 1006), l; for (i = 0; i < 1000; i++) Write(f, "a line of text, forty characters long...\n" + 1, 40); Close(f); memset(b, 'x', 4096); for (i = 39; i < 4096; i += 40) b[i] = '\n'; f = Open("RAM:speed", 1005); l = Lock("RAM:speed", -2);
    for (k = 0; k < 17; k++) { LONG t, e, c = 0; BPTR w = k >= 4 && k < 9 ? Open("RAM:out", 1006) : 0, x; LONG v[3]; if (k == 12) Examine(x = Lock("SYS:C", -2), z); Seek(f, 0, -1); for (t = now(); now() == t; ) ; t = now();
        do { switch (k) { case 0: for (i = 0; i < 1024; i++) if (FGetC(f) < 0) Seek(f, 0, -1); c++; break; case 1: for (i = 0; i < 1024; i += 40) if (!FGets(f, b + 100, 80)) Seek(f, 0, -1); c++; break; case 2: for (i = 0; i < 1024; i += 16) if (!FRead(f, b, 1, 16)) Seek(f, 0, -1); c++; break; case 3: if (FRead(f, b, 1, 4096) < 4096) Seek(f, 0, -1); c += 4; break;
            case 4: for (i = 0; i < 1024; i++) FPutC(w, i & 31 ? 'a' : '\n'); c++; break; case 5: b[40] = 0; for (i = 0; i < 1024; i += 40) FPuts(w, b); c++; break; case 6: for (i = 0; i < 1024; i += 16) FWrite(w, b, 1, 16); c++; break; case 7: FWrite(w, b, 1, 4096); c += 4; break; case 8: v[0] = c; v[1] = (LONG)"text"; v[2] = -5; for (i = 0; i < 10; i++) VFPrintf(w, "%5ld %s %ld\n", v); c += 10; break;
            case 9: Close(Open("RAM:speed", 1005)); c++; break; case 10: UnLock(Lock("RAM:speed", -2)); c++; break; case 11: Examine(l, z); c++; break; case 12: if (!ExNext(x, z)) Examine(x, z); c++; break; case 13: NameFromLock(l, b + 200, 200); c++; break; case 14: if (Read(f, b, 16) < 16) Seek(f, 0, -1); c++; break; case 15: Seek(f, 5, -1); c++; break; case 16: for (i = 0; i < 100; i++) { struct DateStamp d; DateStamp(&d); IoErr(); } c += 100; break; }
        } while ((e = now()) < t + 40);
        printf("%-18s %6ld\n", n[k], c * 50 / (e - t)); if (w) Close(w); if (k == 12) UnLock(x); }
}

/* the handles a Shell has: "raw" starts more Shells, each with "rawin" */
static void rawone(char *t, BPTR f) { ULONG *h = BADDR(f); int i; printf("  %-10s", t); if (!h) { printf("0\n"); return; } for (i = 0; i < 13; i++) printf(" %lx", h[i]); if (h[3]) { UBYTE *b = BADDR(h[3]); printf(" size %ld \"", ((ULONG *)b)[-1]); for (i = 0; i < 60 && i < (LONG)h[5]; i++) printf(b[i] >= 32 && b[i] < 127 ? "%c" : "\\%02x", b[i]); printf("\""); } printf("\n"); }
static void rawin(void) { struct CommandLineInterface *c = BADDR(me->pr_CLI); rawone("Input", me->pr_CIS); rawone("Output", me->pr_COS); if (c) { rawone("Standard", c->cli_StandardInput); rawone("Current", c->cli_CurrentInput); printf("  background %ld interactive %ld\n", c->cli_Background, c->cli_Interactive); } fflush(stdout); }
static void raw(void)
{
    BPTR n = Open("NIL:", 1005); rawone("NIL", n); rawin(); Execute("Test:dosfile >Test:r1 rawin", 0, n); Execute("Run >NIL: <NIL: Test:dosfile >Test:r2 rawin", 0, n); Execute("Run >NIL: Test:dosfile >Test:r3 rawin", 0, 0);
    SystemTagList("Test:dosfile >Test:r4 rawin\nEcho >Test:r5 more", 0); Delay(150); fflush(stdout); Execute("Join Test:r1 Test:r2 Test:r3 Test:r4 AS Test:rr", 0, n); Execute("Type >Test:r6 Test:rr", 0, n);
}

/* corners */
static void odd(void)
{
    BPTR f, x; char b[600]; int i, k; static char *con[] = { "*", "CONSOLE:", "console:x", "*x", "* ", "NIL:x", 0 }; APTR ct = me->pr_ConsoleTask; static LONG u[] = { 0, 1, 255, 256, 353, -2 };
    me->pr_ConsoleTask = port; for (i = 0; con[i]; i++) { x = PTR(con[i], Open(con[i], 1005)); fh(x); if (x) ASK("Close", Close(x)); PTR("DeviceProc", DeviceProc(con[i])); PTR("Lock", x = Lock(con[i], -2)); if (x) UnLock(x); } me->pr_ConsoleTask = 0; PTR("* without", x = Open("*", 1005)); if (x) Close(x); PTR("CONSOLE: without", x = Open("CONSOLE:", 1005)); if (x) Close(x); me->pr_ConsoleTask = ct;
    { APTR ft = me->pr_FileSystemTask; BPTR cd = CurrentDir(0); me->pr_FileSystemTask = port; PTR("no dir", x = Lock("q", -2)); if (x) UnLock(x); PTR("no dir open", x = Open(":q", 1005)); if (x) Close(x); me->pr_FileSystemTask = ft; CurrentDir(cd); }
    { APTR ft = me->pr_FileSystemTask; struct FileInfoBlock *z = AllocDosObject(DOS_FIB, 0); struct InfoData *id = (APTR)z; me->pr_FileSystemTask = port; PTR("DupLock 0", x = DupLock(0)); if (x) UnLock(x); ASK("Examine 0", Examine(0, z)); ASK("ExNext 0", ExNext(0, z)); ASK("Info 0", Info(0, id)); PTR("ParentDir 0", x = ParentDir(0)); if (x) UnLock(x); for (i = 0; i < 6; i++) { strcpy(b, "##########"); begin(); r_ = NameFromLock(0, b, i); e_ = err(); out(b, 0); } me->pr_FileSystemTask = ft; FreeDosObject(DOS_FIB, z); }
    { BPTR o = SelectOutput(f = Open("TST:f", 1006)); LONG e, r; static LONG q[] = { 0, 205, 999, 303, 1, -151, -5, -1000 }; memset(b, 'h', 200); b[200] = 0; for (i = 0; i < 8; i++) for (k = 0; k < 3; k++) { SetIoErr(77); begin(); r = PrintFault(q[i], k ? k == 1 ? b + 100 : "" : 0); e = IoErr(); FPutC(f, '|'); wide = 200; Flush(f); wide = 8; SelectOutput(o); r_ = r; e_ = e; out("PrintFault", 0); SelectOutput(f); } SelectOutput(o); Close(f); }
    printf("== UnGetC\n"); f = Open("TST:f", 1005); for (i = 0; i < 6; i++) { FGetC(f); FGetC(f); ASK("UnGetC", UnGetC(f, u[i])); ASK("FGetC", FGetC(f)); } Close(f);
    printf("== links\n"); { static char *g[] = { "rel/real", ":root", "NOSUCH:x", "TSTM:zz", "" }; for (i = 0; i < 5; i++) { goal = g[i]; for (k = 0; k < 2; k++) { failing(233, 1, 1); PTR(goal, x = Lock(k ? "l" : "TSTM:l", -2)); if (x) UnLock(x); failing(233, 1, 1); PTR(goal, x = Open(k ? "l" : "TSTM:l", 1005)); if (x) Close(x); } } goal = "TST:real"; fail = 0; }
    printf("== writing goes wrong\n"); f = Open("TST:f", 1006); memset(b, 'w', 600); for (i = 0; i < 195; i++) FPutC(f, 'a'); fail = 221; failat = 0; failn = 10000; failtype = 87;
    ASK("FPutC fits", FPutC(f, 'b')); fh(f); ASK("FPutC full", FPutC(f, 'c')); fh(f); ASK("FPutC full", FPutC(f, 'd')); fh(f); ASK("FPuts full", FPuts(f, "some")); fh(f); ASK("FWrite", FWrite(f, b, 50, 3)); fh(f); ASK("FWrite", FWrite(f, b, 100, 6)); fh(f); ASK("VFPrintf", VFPrintf(f, "%ld and so on", (LONG *)b)); fh(f); ASK("Seek", Seek(f, 3, -1)); fh(f); ASK("FGetC", FGetC(f)); fh(f); fail = 0; ASK("FPutC", FPutC(f, 'e')); fh(f); fail = 221; ASK("Close", Close(f)); fail = 0;
    f = Open("TST:f", 1006); fail = 221; ASK("FWrite", FWrite(f, b, 50, 11)); fh(f); fail = 0; ASK("Close", Close(f)); f = Open("TST:f", 1006); fail = 221; ASK("FPuts", FPuts(f, long1)); fh(f); fail = 0; ASK("Close", Close(f));
    f = Open("TST:f", 1006); SetVBuf(f, 0, BUF_NONE, -1); fail = 221; ASK("none FPutC", FPutC(f, 'e')); fh(f); ASK("none FPuts", FPuts(f, "abc")); fh(f); fail = 0;
    printf("== reading goes wrong\n"); failtype = 82; f = Open("TST:f", 1005); FGetC(f); fail = 212; ASK("FRead", FRead(f, b, 50, 11)); fh(f); fail = 0; ASK("FGetC", FGetC(f)); fh(f); { static char big[200]; ASK("FRead", FRead(f, big, 1, 170)); } fail = 212; memset(b, '#', 40); PTR("FGets", FGets(f, b, 60)); show(b, 50); fh(f); fail = 0; ASK("Close", Close(f));
    printf("== going back goes wrong\n"); failtype = 1008; for (i = 0; i < 6; i++) { interactive = 1; f = Open("TST:c", 1005); interactive = 0; FGetC(f); fail = 209; switch (i) { case 0: ASK("FPutC", FPutC(f, 'x')); break; case 1: ASK("Flush", Flush(f)); break; case 2: ASK("Seek", Seek(f, 0, 0)); break; case 3: ASK("FPuts", FPuts(f, "yy\n")); break; case 4: ASK("FWrite", FWrite(f, "zz\nz", 1, 4)); break; case 5: ASK("VFPrintf", VFPrintf(f, "pp\np", 0)); break; } fh(f); ASK("FGetC", FGetC(f)); fh(f); fail = 0; ASK("Close", Close(f)); } failtype = 0;
    printf("== a console with all of the buffer\n"); interactive = 1; f = Open("TST:c", 1005); interactive = 0; SetVBuf(f, 0, BUF_FULL, -1); ASK("FPuts", FPuts(f, "a\nb\n")); ASK("Close", Close(f)); 
    printf("== locks\n"); x = Lock("TST:k", -2); fail = 209; PTR("OpenFromLock", OpenFromLock(x)); fail = 0; UnLock(x); sizeleft = 7; f = Open("TST:f", 1005); ASK("FRead in bits", FRead(f, b, 5, 6)); show(b, 30); fh(f); memset(b, '#', 60); ASK("FGets in bits", FGets(f, b, 30) != 0); show(b, 32); fh(f); sizeleft = 0; ASK("Close", Close(f));
    { char nm2[270]; for (i = 252; i < 260; i++) { memset(nm2, 'n', 260); memcpy(nm2, "TST:", 4); nm2[i] = 0; PTR(i < 255 ? "long" : "too long", x = Lock(nm2, -2)); if (x) UnLock(x); PTR(i < 255 ? "long" : "too long", x = Open(nm2, 1005)); if (x) Close(x); } }
}
static void peeks(void) { peek = 1; buf(); vbuf(); peek = 0; }

/* TST:, some assigns, and the current directory in it */
static BPTR setup(void)
{
    struct TagItem t[4];
    me = (struct Process *)FindTask(0); printf("dos.library %d.%d\n", DOSBase->dl_lib.lib_Version, DOSBase->dl_lib.lib_Revision); pool = AllocMem(300 * 32, MEMF_CLEAR); me->pr_WindowPtr = (APTR)-1;      /* no requesters */
    strcpy(long1, "TST:"); memset(long1 + 4, 'l', 300);
    t[0].ti_Tag = NP_Entry; t[0].ti_Data = (ULONG)handler; t[1].ti_Tag = NP_StackSize; t[1].ti_Data = 8000; t[2].ti_Tag = NP_Name; t[2].ti_Data = (ULONG)"TST"; t[3].ti_Tag = TAG_DONE; CreateNewProc(t); while (!port) Delay(1);
    dev = MakeDosEntry("TST", DLT_DEVICE); dev->dol_Task = port; AddDosEntry(dev); vol = MakeDosEntry("TstVol", DLT_VOLUME); vol->dol_Task = port; AddDosEntry(vol);
    AssignLock("TSTM", Lock("TST:m1", -2)); AssignAdd("TSTM", Lock("TST:m2", -2)); AssignLock("TSTA", Lock("TST:as", -2)); AssignPath("TSTN", "TST:non");
    return CurrentDir(Lock("TST:cd", -2));
}

#ifndef PART
int main(int c, char **v)
{
    static struct { char *n; void (*f)(void); } g[] = { { "names", names }, { "lock", lockg }, { "file", file }, { "more", more }, { "error", error }, { "link", linkg }, { "multi", multi }, { "exall", exall }, { "buf", buf }, { "vbuf", vbuf }, { "fmt", fmt }, { "rbuf", rbuf }, { "peek", peeks }, { "odd", odd }, { "mix", mix }, { "raw", raw }, { "rawin", rawin }, { "fspeed", fspeed }, { 0 } };
    int i, k; BPTR cd;
    if (c > 2 && atoi(v[c - 1])) { seed = atoi(v[c - 2]); count = atoi(v[c - 1]); c -= 2; }
    if (c == 2 && !strcmp(v[1], "rawin")) { me = (struct Process *)FindTask(0); printf("dos.library\n"); rawin(); return 0; }
    cd = setup();
    for (k = 1; k < c; k++) for (i = 0; g[i].n; i++) if (!strcmp(v[k], g[i].n)) { printf("== %s\n", g[i].n); g[i].f(); }
    printf("ended\n"); fflush(stdout); CurrentDir(cd); Wait(SIGBREAKF_CTRL_C); return 0;      /* stays, with its file system */
}
#endif
