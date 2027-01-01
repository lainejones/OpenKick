/* SPDX-License-Identifier: MPL-2.0 */
/* envhome [STEP]: variables through whatever is ENV: now (a drawer, or an env-handler), and PROGDIR: in every way a program can be started. tests/envtest.py */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dostags.h>
#include <dos/var.h>
#include <dos/notify.h>
#include <exec/memory.h>
#include <workbench/startup.h>
#include <stdio.h>
#include <string.h>
#define P(...) do { printf(__VA_ARGS__); fflush(stdout); } while (0)
static struct FileInfoBlock *fib; static char b[300];
static const char *where(BPTR l) { static char n[2][300]; static int k; char *s = n[k ^= 1]; if (!l) return "0"; if (!NameFromLock(l, s, 299)) sprintf(s, "bad %ld", IoErr()); return s; }
static void env(void)
{
    BPTR h, l; LONG n; static const char *names[] = { "ENV:eh1", "ENV:eh2/deep", "ENV:Sys/eh3", "ENV:nosuch", "ENV:Sys", "ENV:", "env:EH1", "ENV:kept", "ENV:dir/kept2", "ENV:dir" }; int i;
#define R(what, x) do { LONG r_; SetIoErr(0); r_ = (LONG)(x); P("%-26s %ld err %ld\n", what, r_, IoErr()); } while (0)
#define B(what, x) R(what, (x) != 0)
    B("SetVar eh1", SetVar("eh1", "one", -1, GVF_GLOBAL_ONLY)); B("SetVar eh2/deep", SetVar("eh2/deep", "deep value", -1, GVF_GLOBAL_ONLY)); B("SetVar Sys/eh3", SetVar("Sys/eh3", "3", -1, GVF_GLOBAL_ONLY));
    B("SetVar shorter", SetVar("eh1", "1", -1, GVF_GLOBAL_ONLY)); B("SetVar saved", SetVar("ehs", "kept", -1, GVF_GLOBAL_ONLY | GVF_SAVE_VAR)); B("SetVar empty", SetVar("ehe", "", 0, GVF_GLOBAL_ONLY));
#define G(name, f) do { memset(b, 'x', 20); b[20] = 0; R("GetVar " name, GetVar(name, b, 200, f)); P("    \"%s\"\n", b); } while (0)
    G("eh1", 0); G("eh1", GVF_GLOBAL_ONLY); G("eh2/deep", 0); G("Sys/eh3", GVF_BINARY_VAR); G("ehs", 0); G("ehe", 0); G("nosuch", 0); G("kept", 0); G("dir/kept2", 0); G("kept", GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM);
    memset(b, 'x', 20); b[20] = 0; R("GetVar 3 bytes", GetVar("eh2/deep", b, 3, 0)); P("    \"%.3s\"\n", b);
    for (i = 0; i < 10; i++) {
        P("%s\n", names[i]); SetIoErr(0); l = Lock(names[i], SHARED_LOCK); P("  lock %d err %ld", l != 0, IoErr());
        if (l) { n = Examine(l, fib); P(" examine %ld type %ld size %ld name '%s' from '%s'", n, fib->fib_DirEntryType, fib->fib_Size, fib->fib_FileName, where(l)); UnLock(l); } P("\n");
        SetIoErr(0); h = Open(names[i], MODE_OLDFILE); P("  open %d err %ld", h != 0, IoErr()); if (h) { memset(b, 0, 60); n = Read(h, b, 50); P(" read %ld '%s'", n, b); n = Seek(h, 0, OFFSET_END); P(" seek %ld", n); n = Seek(h, 0, OFFSET_BEGINNING); P(" %ld", n); SetIoErr(0); n = ExamineFH(h, fib); P(" examinefh %ld err %ld", n, n ? 0 : IoErr()); SetIoErr(0); n = NameFromFH(h, b, 200); P(" name %ld '%s' close %ld", n, n ? b : "", Close(h)); } P("\n");
    }
    if ((h = Open("ENV:new", MODE_NEWFILE))) { R("FPuts", FPuts(h, "line\nsecond\n")); R("Close", Close(h)); } else P("no new file %ld\n", IoErr()); G("new", GVF_BINARY_VAR);
    if ((h = Open("ENV:new", MODE_READWRITE))) { R("FWrite", FWrite(h, "LI", 1, 2)); R("Close", Close(h)); } else P("no readwrite %ld\n", IoErr()); G("new", GVF_BINARY_VAR);
    if ((h = Open("ENV:new", MODE_OLDFILE))) { b[0] = 0; R("FGets", FGets(h, b, 100) != 0); P("    '%s'\n", b); R("FGetC", FGetC(h)); Close(h); }
    { BPTR d = Lock("ENV:", SHARED_LOCK), old = CurrentDir(d); B("Open in it", h = Open("new", MODE_OLDFILE)); if (h) Close(h); B("Lock in it", l = Lock("Sys", SHARED_LOCK)); if (l) { BPTR p; B("OpenFromLock", h = 0); SetIoErr(0); p = ParentDir(l); P("parent '%s'\n", where(p)); UnLock(p); UnLock(l); } CurrentDir(old); UnLock(d); }
    if ((l = Lock("ENV:new", SHARED_LOCK))) { SetIoErr(0); h = OpenFromLock(l); P("OpenFromLock %d err %ld\n", h != 0, IoErr()); if (h) Close(h); else UnLock(l); }
    R("Rename", Rename("ENV:new", "ENV:newer")); R("SetProtection", SetProtection("ENV:newer", 0)); R("SetComment", SetComment("ENV:newer", "x")); R("DeleteFile", DeleteFile("ENV:newer"));
    { struct NotifyRequest *nr = AllocVec(sizeof *nr, MEMF_CLEAR | MEMF_PUBLIC); LONG s = AllocSignal(-1); nr->nr_Name = "ENV:eh1"; nr->nr_Flags = NRF_SEND_SIGNAL; nr->nr_stuff.nr_Signal.nr_Task = FindTask(NULL); nr->nr_stuff.nr_Signal.nr_SignalNum = s; SetSignal(0, 1L << s); R("StartNotify", StartNotify(nr)); SetVar("eh1", "again", -1, GVF_GLOBAL_ONLY); Delay(10); P("  signal %d, full name '%s'\n", (SetSignal(0, 0) >> s) & 1, nr->nr_FullName ? (char *)nr->nr_FullName : "0"); EndNotify(nr); FreeVec(nr); FreeSignal(s); }
    { struct DevProc *d = GetDeviceProc("ENV:x", NULL); P("GetDeviceProc %d lock %d flags %ld node %d\n", d != 0, d && d->dvp_Lock, d ? d->dvp_Flags : 0, d && d->dvp_DevNode); FreeDeviceProc(d); SetIoErr(0); i = DeviceProc("ENV:x") != 0; P("DeviceProc %d lock %d\n", i, IoErr() != 0); P("IsFileSystem %ld\n", IsFileSystem("ENV:") != 0); }
    R("DeleteVar eh1", DeleteVar("eh1", GVF_GLOBAL_ONLY)); R("DeleteVar eh2/deep", DeleteVar("eh2/deep", GVF_GLOBAL_ONLY)); R("DeleteVar Sys/eh3", DeleteVar("Sys/eh3", GVF_GLOBAL_ONLY)); R("DeleteVar ehs", DeleteVar("ehs", GVF_GLOBAL_ONLY | GVF_SAVE_VAR)); R("DeleteVar nosuch", DeleteVar("nosuch", GVF_GLOBAL_ONLY));
}
/* libraries and devices by a name with PROGDIR:, that another process loads. The files are any library and any device, see envtest.py */
static void libs(FILE *f)
{
    static const char *n[] = { "PROGDIR:libs/prog.library", "progdir:prog2.library", "PROGDIR:libs/nosuch.library", "prog3.library", "libs/prog4.library" }; int i; struct Library *l; struct MsgPort *mp = CreateMsgPort(); struct IORequest *io = CreateIORequest(mp, 200);
    for (i = 0; i < 5; i++) { SetIoErr(0); l = OpenLibrary(n[i], 0); fprintf(f, "  library %-30s %d\n", n[i], l != 0); if (l) CloseLibrary(l); }
    i = OpenDevice("PROGDIR:libs/prog.device", 0, io, 0); fprintf(f, "  device %d\n", i); if (!i) CloseDevice(io); DeleteIORequest(io); DeleteMsgPort(mp); fflush(f);
}
static volatile int ready; static FILE *to; static struct Process *dad;
static void home(FILE *f, const char *how)
{
    struct Process *me = (struct Process *)FindTask(NULL); BPTR l; struct MsgPort *p; BPTR h; static char w[300]; static struct FileInfoBlock *fi; me->pr_WindowPtr = (APTR)-1;
    fprintf(f, "%-22s home '%s' ", how, where(me->pr_HomeDir)); fprintf(f, "dir '%s'", where(me->pr_CurrentDir));
    SetIoErr(0); l = Lock("PROGDIR:", SHARED_LOCK); fprintf(f, " lock '%s' %ld", where(l), l ? 0 : IoErr()); UnLock(l); SetIoErr(0); h = Open("PROGDIR:envhome", MODE_OLDFILE); fprintf(f, " open %d %ld", h != 0, h ? 0 : IoErr()); if (h) Close(h);
    SetIoErr(0); p = DeviceProc("PROGDIR:"); fprintf(f, " deviceproc %d %s", p != 0, p ? where(IoErr()) : "-"); fprintf(f, " program '%s'", GetProgramName(w, 290) ? w : "-"); l = Lock("progdir:envhome", SHARED_LOCK); fprintf(f, " low %d\n", l != 0); UnLock(l); fflush(f);
}
static void __saveds kid(void) { struct Process *me = (struct Process *)FindTask(NULL); home(to, me->pr_Task.tc_Node.ln_Name); ready = 1; Signal(&dad->pr_Task, SIGBREAKF_CTRL_F); }
struct segm { ULONG len; BPTR next; UWORD jmp; void (*go)(void); };
int main(int c, char **v)
{
    FILE *f; if (c == 0) { f = fopen("Test:home.txt", "a"); if (f) { home(f, "Workbench"); fclose(f); } return 0; }
    fib = AllocDosObject(DOS_FIB, NULL); dad = (struct Process *)FindTask(NULL); dad->pr_WindowPtr = (APTR)-1;
    if (c > 1 && !strcmp(v[1], "env")) { env(); return 0; }
    f = fopen("Test:home.txt", "a"); if (!f) return 20; to = f; home(f, c > 1 ? v[1] : "shell");
    if (c > 1 && !strcmp(v[1], "libs")) libs(f);
    if (c > 1 && !strcmp(v[1], "all")) {
        struct segm *sg = AllocVec(sizeof *sg, MEMF_PUBLIC); sg->len = 16; sg->next = 0; sg->jmp = 0x4ef9; sg->go = kid; CacheClearU();
        ready = 0; CreateProc("CreateProc", 0, MKBADDR(&sg->next), 16000); while (!ready) Delay(2); Delay(5);
        ready = 0; CreateNewProcTags(NP_Entry, kid, NP_Name, "NP_Entry", NP_StackSize, 16000, TAG_DONE); while (!ready) Delay(2); Delay(5);
        ready = 0; CreateNewProcTags(NP_Seglist, MKBADDR(&sg->next), NP_FreeSeglist, FALSE, NP_Cli, TRUE, NP_Name, "NP_Cli", NP_StackSize, 16000, TAG_DONE); while (!ready) Delay(2); Delay(5);
        fclose(f); f = NULL;
        SystemTags("Test:envhome System", TAG_DONE); SystemTags("Test:envhome Asynch", SYS_Input, Open("NIL:", MODE_NEWFILE), SYS_Output, Open("NIL:", MODE_NEWFILE), SYS_Asynch, TRUE, TAG_DONE); Delay(60);
        Execute("Test:envhome Execute", 0, 0); { BPTR s = LoadSeg("Test:envhome"); if (s) { RunCommand(s, 16000, "RunCommand\n", 11); UnLoadSeg(s); } }
    }
    if (f) fclose(f); FreeDosObject(DOS_FIB, fib); return 0;
}
