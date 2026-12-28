/* SPDX-License-Identifier: MPL-2.0 */
/* dosname GROUP... - variables, assigns, GetDeviceProc() and the requesters of dos.library. Uses the file system of dosfile.c. Run by tests/dostest.py.
 * Groups: var varfs assign gdp report ask start */
#define PART
#include "dosfile.c"
#include <dos/var.h>
#include <dos/filehandler.h>
#include <intuition/intuition.h>
#include <proto/intuition.h>

/* ---- variables ---- */
static void vars(void)
{
    struct LocalVar *v; int i;
    printf("   list:"); for (v = (struct LocalVar *)me->pr_LocalVars.mlh_Head; v->lv_Node.ln_Succ; v = (struct LocalVar *)v->lv_Node.ln_Succ) { if (strcmp(v->lv_Node.ln_Name, "RC") && strcmp(v->lv_Node.ln_Name, "Result2") && strcmp(v->lv_Node.ln_Name, "process")) printf(" %s/%d/%d/%x/%ld=", v->lv_Node.ln_Name, v->lv_Node.ln_Type, v->lv_Node.ln_Pri, v->lv_Flags, v->lv_Len); for (i = 0; i < v->lv_Len && i < 20 && strcmp(v->lv_Node.ln_Name, "RC") && strcmp(v->lv_Node.ln_Name, "Result2") && strcmp(v->lv_Node.ln_Name, "process"); i++) printf(v->lv_Value[i] >= 32 && v->lv_Value[i] < 127 ? "%c" : "\\%02x", v->lv_Value[i]); } printf("\n");
}
static void getv(char *n, LONG size, LONG flags) { char b[80], w[100]; int i; memset(b, '#', 80); begin(); r_ = GetVar(n, b, size, flags); e_ = err(); sprintf(w, "GetVar %s %ld %lx", n, size, flags); out(w, 0); printf("   \""); for (i = 0; i < (flags & GVF_DONT_NULL_TERM && e_ >= 0 && e_ < 24 ? e_ : 24); i++) printf(b[i] >= 32 && b[i] < 127 ? "%c" : "\\%02x", (UBYTE)b[i]); printf("\"\n"); }
static void var(void)
{
    static struct { char *n, *t; LONG size, flags; } s[] = { { "beta", "two", -1, LV_VAR | GVF_LOCAL_ONLY }, { "alpha", "one", -1, GVF_LOCAL_ONLY }, { "Gamma", "x\ny", -1, GVF_LOCAL_ONLY }, { "gamma", "again", -1, GVF_LOCAL_ONLY }, { "alpha", "zz", 1, GVF_LOCAL_ONLY }, { "alias", "echo hi", -1, LV_ALIAS | GVF_LOCAL_ONLY }, { "alpha", "an alias", -1, LV_ALIAS | GVF_LOCAL_ONLY },
        { "bin", "a\0b\nc", 5, GVF_LOCAL_ONLY | GVF_BINARY_VAR }, { "text", "a\0b\nc", 5, GVF_LOCAL_ONLY }, { "empty", "", -1, GVF_LOCAL_ONLY }, { "null", "", 0, GVF_LOCAL_ONLY }, { "a/b", "path", -1, GVF_LOCAL_ONLY }, { "a:b", "colon", -1, GVF_LOCAL_ONLY }, { "", "none", -1, GVF_LOCAL_ONLY }, { "t5", "type 5", -1, 5 | GVF_LOCAL_ONLY }, { "ign", "x", -1, LVF_IGNORE | GVF_LOCAL_ONLY },
        { "noflag", "q", -1, 0 }, { "both", "g", -1, GVF_GLOBAL_ONLY | GVF_LOCAL_ONLY }, { "glob", "world", -1, GVF_GLOBAL_ONLY }, { "alpha", "global alpha", -1, GVF_GLOBAL_ONLY }, { "gbin", "a\0b\nc", 5, GVF_GLOBAL_ONLY | GVF_BINARY_VAR }, { "gal", "x", -1, LV_ALIAS }, { "gal2", "x", -1, LV_ALIAS | GVF_GLOBAL_ONLY }, { "sub/deep", "x", -1, GVF_GLOBAL_ONLY }, { "nl", "l1\nl2", -1, GVF_GLOBAL_ONLY }, { 0 } };
    static char *g[] = { "alpha", "ALPHA", "beta", "gamma", "bin", "text", "empty", "null", "a/b", "a:b", "alias", "noflag", "glob", "gbin", "nl", "sub/deep", "nosuch", "ign", 0 }; static LONG f[] = { 0, GVF_LOCAL_ONLY, GVF_GLOBAL_ONLY, GVF_BINARY_VAR, GVF_BINARY_VAR | GVF_DONT_NULL_TERM, LV_ALIAS, GVF_LOCAL_ONLY | GVF_GLOBAL_ONLY }; int i, k;
    ASK("both", DeleteVar("x", 0)); vars(); for (i = 0; s[i].n; i++) { char w[90]; sprintf(w, "SetVar %s size %ld flags %lx", s[i].n, s[i].size, s[i].flags); ASK(w, SetVar(s[i].n, s[i].t, s[i].size, s[i].flags)); vars(); }
    for (i = 0; g[i]; i++) for (k = 0; k < 7; k++) getv(g[i], 80, f[k]);
    for (i = 0; i < 7; i++) { static LONG z[] = { 0, 1, 2, 3, 4, 5, 6 }; for (k = 0; k < 5; k++) { static LONG q[] = { 0, GVF_GLOBAL_ONLY, GVF_BINARY_VAR, GVF_BINARY_VAR | GVF_DONT_NULL_TERM, GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM }; getv(k == 1 || k == 4 ? "glob" : "beta", z[i], q[k]); } }
    for (i = 0; g[i]; i++) for (k = 0; k < 3; k++) { struct LocalVar *v; char w[60]; sprintf(w, "FindVar %s %d", g[i], k); PTR(w, v = FindVar(g[i], k)); if (v) printf("   %s %d\n", v->lv_Node.ln_Name, v->lv_Node.ln_Type); }
    ASK("no buffer", SetVar("beta", 0, 0, GVF_LOCAL_ONLY)); vars(); ASK("no buffer", SetVar("beta", 0, -1, GVF_LOCAL_ONLY)); vars(); ASK("no buffer global", SetVar("glob", 0, 0, GVF_GLOBAL_ONLY)); getv("glob", 80, 0);
    ASK("DeleteVar ALPHA", DeleteVar("ALPHA", 0)); vars(); getv("alpha", 80, 0); ASK("DeleteVar alpha", DeleteVar("alpha", 0)); ASK("DeleteVar alpha", DeleteVar("alpha", 0)); ASK("DeleteVar alpha alias", DeleteVar("alpha", LV_ALIAS)); ASK("DeleteVar nosuch local", DeleteVar("nosuch", GVF_LOCAL_ONLY)); ASK("DeleteVar text global", DeleteVar("text", GVF_GLOBAL_ONLY)); ASK("DeleteVar text both", DeleteVar("text", GVF_GLOBAL_ONLY | GVF_LOCAL_ONLY)); ASK("DeleteVar bin", DeleteVar("bin", 0)); vars();
}
/* the finer points: how they are kept (3.1's Exit() frees them), flags, the order, lines */
static void raw1(char *n, int t) { struct LocalVar *v = FindVar(n, t); if (!v) { printf("   %s: no\n", n); return; } printf("   %s: type %d flags %x len %ld name at +%ld block %lx, value %s%s\n", v->lv_Node.ln_Name, v->lv_Node.ln_Type, v->lv_Flags, v->lv_Len, (LONG)v->lv_Node.ln_Name - (LONG)v, ((ULONG *)v)[-1], !v->lv_Value ? "0" : v->lv_Value > (UBYTE *)v && v->lv_Value < (UBYTE *)v + 200 ? "near" : "near", v->lv_Value && ((ULONG *)v->lv_Value)[-1] == v->lv_Len + 4 ? " AllocVec" : ""); }
static void varmem(void)
{
    static LONG f[] = { 0x200, 0x600, 0xe00, 0xa00, 0x1200, 0x1600, 0x4200, 0x2000, 0x10200, 0xffffe200 }; int i; char w[60];
    for (i = 0; i < 10; i++) { sprintf(w, "flags %lx", f[i]); ASK(w, SetVar("aa", "12345", -1, f[i])); raw1("aa", 0); }
    for (i = 0; i < 12; i++) { SetVar("bb", "0123456789abcdef", i, GVF_LOCAL_ONLY); raw1("bb", 0); } for (i = 1; i < 12; i++) { memset(w, 'n', i); w[i] = 0; SetVar(w, "x", -1, GVF_LOCAL_ONLY); raw1(w, 0); DeleteVar(w, GVF_LOCAL_ONLY); }
    SetVar("bb", 0, 0, 0x200); SetVar("aa", 0, 0, 0x200); SetVar("same", "alias", -1, LV_ALIAS); SetVar("same", "var", -1, 0); SetVar("Same", "five", -1, 5); SetVar("same", "three", -1, 3); SetVar("sam", "short", -1, 0); SetVar("same2", "long", -1, 0); SetVar("same_", "u", -1, 0); SetVar("same[", "u", -1, 0); SetVar("s\344", "u", -1, 0); SetVar("S\304", "U", -1, 0); vars();
    SetVar("lines", "one\ntwo", -1, 0); getv("lines", 80, 0); getv("lines", 80, GVF_BINARY_VAR); getv("lines", 3, 0); getv("lines", 80, GVF_DONT_NULL_TERM); getv("same", 80, 3); getv("same", 80, 0x80); SetVar("ig", "x", -1, 0x80); getv("ig", 80, 0x80); getv("ig", 80, 0); ASK("ig", DeleteVar("ig", 0x80)); ASK("find 81", FindVar("same", 0x81) != 0); ASK("find 101", FindVar("same", 0x101) != 0);
    ASK("no name", SetVar(0, "x", -1, 0x200)); ASK("size -2", SetVar("m2", "abcdef", -2, 0x200)); raw1("m2", 0); getv("same", -1, 0); ASK("find", FindVar("same", 0) != 0);
    { struct TagItem t[5]; extern void copied(void); static struct MsgPort *mp; t[0].ti_Tag = NP_Entry; t[0].ti_Data = (ULONG)copied; t[1].ti_Tag = NP_StackSize; t[1].ti_Data = 8000; t[2].ti_Tag = TAG_DONE; w[0] = 0; ASK("copied to a child", CreateNewProc(t) != 0); Delay(20); vars(); (void)mp; }
}
void copied(void) { struct Process *p = (struct Process *)FindTask(0); SetVar("same", "child", -1, 0); SetVar("kid", "own", -1, 0); DeleteVar("sam", 0); (void)p; }

/* the texts that have codes below 0 */
static void texts(void)
{
    int i; for (i = 1; i < 500; i++) { register LONG d1 __asm("d1") = -i; register struct DosLibrary *a6 __asm("a6") = DOSBase; register const char *d0 __asm("d0"); const char *s; __asm volatile("jsr a6@(-978:W)" : "=r"(d0), "+r"(d1) : "r"(a6) : "a0", "a1", "cc", "memory"); s = d0; if (!s || !*s) continue; printf("%d ", -i); for (; *s; s++) printf(*s < 32 && *s >= 0 ? "\\%02x" : "%c", *s); printf("\n"); }
}
/* and what the call gives for the others: none, or an empty one */
static void notext(void)
{
    static const LONG more[] = { -499, -500, -999, -1000, -1001, -32768, -32868, -65636, 65436, 1000, 32767, 0x7fffffff, 0x80000000, 0 }; int i, k; char w[64];
    for (i = -170; i < 320; i++) { const char *s; LONG c = i < 306 ? i : more[i - 306]; if (i > 10 && i < 100) continue; SetIoErr(77);
        { register LONG d1 __asm("d1") = c; register struct DosLibrary *a6 __asm("a6") = DOSBase; register const char *d0 __asm("d0"); __asm volatile("jsr a6@(-978:W)" : "=r"(d0), "+r"(d1) : "r"(a6) : "a0", "a1", "cc", "memory"); s = d0; } for (k = 0; s && k < 60 && s[k]; k++) w[k] = s[k] < 32 ? '~' : s[k]; w[k] = 0; printf("%ld: %s '%s' err %ld\n", c, s ? "text" : "none", w, IoErr()); }
}
/* the global ones are files */
static void varfs(void)
{
    static LONG f[] = { GVF_GLOBAL_ONLY, 0, GVF_GLOBAL_ONLY | GVF_SAVE_VAR, GVF_GLOBAL_ONLY | GVF_BINARY_VAR, GVF_SAVE_VAR, 0x300, 0x101, 0x1300, 0x1101 }; int i, k; char w[60]; BPTR old;
    AssignLock("ENV", Lock("TST:env", -2)); AssignLock("ENVARC", Lock("TST:envarc", -2)); me->pr_CurrentDir = me->pr_CurrentDir;
    for (k = 0; k < 3; k++) { size = k == 0 ? 10 : k == 1 ? 60 : 0; printf("== the file has %ld\n", size); if (k) sizeleft = 25; for (i = 0; i < 9; i++) { sprintf(w, "SetVar %lx", f[i]); ASK(w, SetVar("some", "text", -1, f[i])); ASK("SetVar a/b", SetVar("a/b", "t\nu", 3, f[i])); getv("some", 80, f[i]); getv("some", 7, f[i]); getv("some", 80, f[i] | GVF_DONT_NULL_TERM); sprintf(w, "DeleteVar %lx", f[i]); ASK(w, DeleteVar("some", f[i])); ASK("empty", SetVar("some", "", 0, f[i])); ASK("null", SetVar("some", 0, 0, f[i])); } sizeleft = 0; }
    size = 10; for (i = 0; i < 4; i++) for (k = 1; k < 14; k++) { if (i == 1) break; failing(k == 4 ? 221 : 205, k, 1); if (k == 3) failtype = 82; if (k == 4) { failat = 1; failn = 99; failtype = 87; } sprintf(w, "SetVar %lx packet %d fails", f[i], k); ASK(w, SetVar("some", "text", -1, f[i])); fail = k == 4 ? 221 : 205; begin(); sprintf(w, "packet %d fails", k); getv("some", 80, f[i]); fail = k == 4 ? 221 : 205; ASK("DeleteVar", DeleteVar("some", f[i])); failtype = 0; fail = 0; }
    fail = 0; failtype = 0; for (i = 0; i < 3; i += 2) for (k = 1; k < 13; k++) { failing(205, k, 1); sprintf(w, "SetVar a/b/c %lx packet %d fails", f[i], k); ASK(w, SetVar("a/b/c", "text", -1, f[i])); fail = 205; failn = 2; sprintf(w, "SetVar a/b/c %lx packets %d, %d fail", f[i], k, k + 1); ASK(w, SetVar("a/b/c", "text", -1, f[i])); fail = 202; failn = 1; ASK("other error", SetVar("a/b/c", "text", -1, f[i])); }
    fail = 0; ASK("alias", DeleteVar("nosuch", LV_ALIAS)); getv("nosuch", 80, LV_ALIAS); getv("nosuch", 80, 5); ASK("ign", DeleteVar("nosuch", 5)); ASK("dir", SetVar("a/b/", "x", -1, 0x100)); ASK("dir", SetVar("/x", "x", -1, 0x100)); ASK("dir", SetVar(":x", "x", -1, 0x100)); ASK("dev", SetVar("TST:x", "x", -1, 0x100));
    size = 1000; (void)old; SetVar("locally", "l", -1, GVF_LOCAL_ONLY); ASK("known here", SetVar("locally", "m", -1, 0)); vars(); getv("locally", 80, 0); ASK("deleted", DeleteVar("locally", 0)); ASK("again", DeleteVar("locally", 0)); vars();
}

/* ---- assigns ---- */
static struct DosList *entry_(char *n) { struct DosList *d = LockDosList(LDF_ALL | LDF_READ); d = FindDosEntry(d, n, LDF_ALL); UnLockDosList(LDF_ALL | LDF_READ); return d; }
static void showas(char *n)
{
    struct DosList *d = entry_(n); struct AssignList *a; int k = 0; struct DosList *f = BADDR(((struct DosInfo *)BADDR(DOSBase->dl_Root->rn_Info))->di_DevInfo);
    if (!d) { printf("   %s: no\n", n); return; } printf("   %s: type %ld name '%.*s' %s port %s lock ", n, d->dol_Type, *(UBYTE *)BADDR(d->dol_Name), (char *)BADDR(d->dol_Name) + 1, d == f ? "first" : "later", d->dol_Task == port ? "mine" : d->dol_Task ? "other" : "0"); ln = 0; lname(d->dol_Lock); printf("%s ", lg);
    if (d->dol_Type == DLT_LATE || d->dol_Type == DLT_NONBINDING) printf("path '%s' block %ld", d->dol_misc.dol_assign.dol_AssignName ? (char *)d->dol_misc.dol_assign.dol_AssignName : "0", d->dol_misc.dol_assign.dol_AssignName ? ((ULONG *)d->dol_misc.dol_assign.dol_AssignName)[-1] : 0); for (a = d->dol_misc.dol_assign.dol_List; d->dol_Type != DLT_DEVICE && d->dol_Type != DLT_VOLUME && a; a = a->al_Next) { ln = 0; lname(a->al_Lock); printf(" +%s/%ld", lg, ((ULONG *)a)[-1]); k++; } printf("\n");
}
static BPTR lk(char *n) { return Lock(n, -2); }
static void assign(void)
{
    char big[100]; memset(big, 'n', 99); big[99] = 0;
#define S(w, x) { ASK(w, x); showas("AA"); }
    BPTR a, b; S("AssignLock", AssignLock("AA", lk("TST:1"))) S("again, small letters", AssignLock("aa", lk("TST:2"))) S("Add", AssignAdd("AA", lk("TST:3"))) S("Add", AssignAdd("AA", lk("TST:4"))) a = lk("TST:5"); S("Add", AssignAdd("AA", a)) S("Add the same lock", AssignAdd("AA", b = DupLock(a))) S("Rem nosuch", RemAssignList("AA", b = lk("TST:zz"))) S("Rem itself", RemAssignList("AA", a)) S("Rem first", RemAssignList("AA", entry_("AA")->dol_Lock)) S("Lock again", AssignLock("AA", lk("TST:6"))) S("Rem the only one", RemAssignList("AA", entry_("AA")->dol_Lock)) S("gone", AssignLock("AA", 0)) S("gone twice", AssignLock("AA", 0))
    S("Late", AssignLate("AA", "TST:late")) S("Add to late", AssignAdd("AA", b = lk("TST:7"))) S("Rem from late", RemAssignList("AA", b)) S("Path over it", AssignPath("AA", "TST:path")) S("Add to path", AssignAdd("AA", b)) S("Late over it", AssignLate("AA", "NOSUCH:x")) S("Lock over it", AssignLock("AA", lk("TST:8"))) S("Path over it", AssignPath("AA", "")) S("Late, long", AssignLate("AA", big)) S("gone", AssignLock("AA", 0))
    different = 1; ASK("two of them", AssignLock("DD", lk("TST:d1"))); ASK("two", AssignAdd("DD", lk("TST:d2"))); ASK("Rem another", RemAssignList("DD", b = lk("TST:d3"))); showas("DD"); ASK("Rem from RAM", RemAssignList("DD", b = Lock("RAM:", -2))); ASK("Rem last", RemAssignList("DD", entry_("DD")->dol_misc.dol_assign.dol_List->al_Lock)); showas("DD"); different = 0;
    ASK("over a device", AssignLock("TST", b = lk("TST:9"))); showas("TST"); ASK("over a volume", AssignLock("TstVol", b)); showas("TstVol"); ASK("late over a device", AssignLate("TST", "TST:x")); ASK("path over a device", AssignPath("TST", "TST:x")); ASK("Add device", AssignAdd("TST", b)); ASK("Rem device", RemAssignList("TST", b)); ASK("take a device away", AssignLock("TST", 0)); showas("TST"); ASK("Add nosuch", AssignAdd("NOSUCH", b)); ASK("Rem nosuch", RemAssignList("NOSUCH", b)); ASK("Add 0", AssignAdd("TSTM", 0)); showas("TSTM"); ASK("Rem 0", RemAssignList("TSTM", 0)); showas("TSTM"); ASK("Late 0", AssignLate("BB", 0)); showas("BB"); ASK("Path 0", AssignPath("BB", 0)); showas("BB");
    ASK("colon", AssignLock("CC:", lk("TST:c"))); showas("CC:"); showas("CC"); ASK("empty", AssignPath("", "TST:c")); showas(""); ASK("long", AssignPath(big, "TST:c")); showas(big);
    { int i; for (i = 29; i < 34; i++) { char w[40]; memset(w, 'a' + i - 29, i); w[i] = 0; ASK("length", AssignPath(w, "TST:c")); showas(w); ASK("length", AssignLate(w, "TST:c")); ASK("length", AssignLock(w, lk("TST:c"))); showas(w); strcat(w, ":x"); PTR("there", GetDeviceProc(w, 0)); } }
}

/* ---- GetDeviceProc ---- */
static void dp1(char *n, struct DevProc *d) { if (!d) return; ln = 0; lname(d->dvp_Lock); printf("   port %s lock %s flags %lx node %s\n", d->dvp_Port == port ? "mine" : d->dvp_Port ? "other" : "0", lg, d->dvp_Flags, d->dvp_DevNode ? BADDR(d->dvp_DevNode->dol_Name) ? (char *)BADDR(d->dvp_DevNode->dol_Name) + 1 : "?" : "0"); }
static void gdp(void)
{
    static char *n[] = { "TST:a", "TST:", "TST", "a/b", "", ":x", "/x", "tstvol:q", "TSTM:x", "tstm:", "TSTA:x/y", "TSTN:z", "NIL:", "NIL:x", "NOSUCH:x", "*", "CONSOLE:", "CONSOLE:x", "PROGDIR:", "PROGDIR:x/y", "TST:a:b", "a/TST:b", "LATE:x", "LATE:y", "LATER:x", "NONB:x", "NONL:x", "SYS:", "RAM:x", "Ram Disk:", "::", 0 }; int i, k, e; struct DevProc *d; BPTR hd = me->pr_HomeDir; APTR ct = me->pr_ConsoleTask, ft = me->pr_FileSystemTask; BPTR cd = me->pr_CurrentDir;
    AssignLate("LATE", "TST:late"); AssignLate("LATER", "NOSUCH:x"); AssignPath("NONL", "NOSUCH:x"); AssignPath("NONB", "TSTN:deep");
    for (k = 0; k < 4; k++) { printf("== %s\n", k == 0 ? "as it is" : k == 1 ? "no home, no console" : k == 2 ? "all of them mine" : "no current directory"); me->pr_HomeDir = k == 1 ? 0 : k == 2 ? Lock("TST:home", -2) : hd; me->pr_ConsoleTask = k == 1 ? 0 : k == 2 ? port : ct; if (k == 2) me->pr_FileSystemTask = port; if (k == 3) CurrentDir(0);
        for (i = 0; n[i]; i++) { if (k && i > 21) break; PTR(n[i], d = GetDeviceProc(n[i], 0)); dp1(n[i], d); for (e = 0; d && e < 4; e++) { static LONG er[] = { 205, 205, 205, 205 }; begin(); SetIoErr(er[e]); d = GetDeviceProc(n[i], d); r_ = (LONG)d; e_ = err(); out("  next", 1); dp1(n[i], d); } if (d) { PTR("  free", (FreeDeviceProc(d), 0)); } PTR("DeviceProc", DeviceProc(n[i])); } }
    me->pr_HomeDir = hd; me->pr_ConsoleTask = ct; me->pr_FileSystemTask = ft; CurrentDir(cd); showas("LATE"); showas("LATER");
    for (k = 0; k < 3; k++) { d = GetDeviceProc("TSTM:x", 0); begin(); SetIoErr(k == 0 ? 0 : k == 1 ? 77 : 202); d = GetDeviceProc("TSTM:x", d); r_ = (LONG)d; e_ = err(); out("after another error", 1); dp1("", d); if (d) FreeDeviceProc(d); } PTR("free 0", (FreeDeviceProc(0), 0));
    failing(205, 1, 1); PTR("lock fails", d = GetDeviceProc("NONB:x", 0)); fail = 0; if (d) FreeDeviceProc(d); AssignLate("LATE", "TST:late2"); failing(205, 1, 1); PTR("late fails", d = GetDeviceProc("LATE:x", 0)); fail = 0; showas("LATE"); if (d) FreeDeviceProc(d); PTR("late works", d = GetDeviceProc("LATE:x", 0)); showas("LATE"); if (d) FreeDeviceProc(d);
    { struct DosList *v2; int j; for (j = 0; j < 2; j++) { v2 = MakeDosEntry(j ? "TSTVOL" : "TSTA", DLT_VOLUME); v2->dol_Task = j ? 0 : port; v2->dol_misc.dol_volume.dol_VolumeDate.ds_Days = 9; ASK("a volume with the name of another", AddDosEntry(v2)); PTR("which", d = GetDeviceProc(j ? "TstVol:x" : "TSTA:x", 0)); if (!j) dp1("", d); if (d && !j) printf("   the new one %d\n", d->dvp_DevNode == v2); RemDosEntry(v2); } }
    me->pr_FileSystemTask = port; me->pr_HomeDir = 0; me->pr_ConsoleTask = 0; PTR("no home", GetDeviceProc("PROGDIR:x", 0)); PTR("no console", GetDeviceProc("CONSOLE:", 0)); PTR("NIL", GetDeviceProc("NIL:", 0)); me->pr_HomeDir = hd; me->pr_ConsoleTask = ct; me->pr_FileSystemTask = ft;
    dev->dol_Task = 0; vol->dol_Task = 0; PTR("volume not in a drive", d = GetDeviceProc("TstVol:x", 0)); if (d) FreeDeviceProc(d); PTR("Lock there", r_ = Lock("TstVol:x", -2)); dev->dol_Task = port; vol->dol_Task = port;
}

/* ---- requesters ---- */
struct IntuitionBase *IntuitionBase; static char rq[3000]; static int rn, answers, nreq; static LONG first = 1; static APTR oldeasy; static void (*during)(void);
static void put1(void); __asm("_put1: move.l (a3),a0\n\tmove.b d0,(a0)+\n\tmove.l a0,(a3)\n\trts\n");
LONG myeasy(struct Window *w, struct EasyStruct *s, ULONG *id, LONG *args)
{
    char b[600], *p = b; LONG *next; int i; nreq++;
    next = (LONG *)RawDoFmt(s->es_TextFormat, args, put1, &p); p = b; for (i = 0; b[i]; i++) if (b[i] == '\n') b[i] = '|';
    rn += sprintf(rq + rn, " {%s: \"%s\" ", s->es_Title ? (char *)s->es_Title : "0", b); p = b; RawDoFmt(s->es_GadgetFormat, next, put1, &p); rn += sprintf(rq + rn, "[%s] idcmp %lx window %lx flags %lx}", b, id ? *id : 0, (ULONG)w, s->es_Flags);
    add(" ASK"); if (during) during();
    if (answers > 0) { answers--; if (first == -1 && id) *id = IDCMP_DISKINSERTED; return first; } return 0;
}
LONG easy(void); __asm("_easy: movem.l d2-d7/a2-a6,-(sp)\n\tmovem.l a0-a3,-(sp)\n\tjsr _myeasy\n\tlea 16(sp),sp\n\tmovem.l (sp)+,d2-d7/a2-a6\n\trts\n");
static void catch_(int on) { if (!IntuitionBase) IntuitionBase = (APTR)OpenLibrary("intuition.library", 0); if (on) { oldeasy = (APTR)SetFunction((struct Library *)IntuitionBase, -0x24c, (APTR)easy); me->pr_WindowPtr = 0; } else { SetFunction((struct Library *)IntuitionBase, -0x24c, oldeasy); me->pr_WindowPtr = (APTR)-1; } }
#define REQ(w, n, x) { rn = 0; rq[0] = 0; nreq = 0; answers = n; ASK(w, x); printf("   asked %d%s\n", nreq, rq); }
static int odd1 = -1;
static void report(void)
{
    BPTR l = Lock("TST:x", -2), f = Open("TST:f", 1005), ram = Lock("RAM:", -2), nil = Open("NIL:", 1005); int i, t; char w[80]; catch_(1);
    if (odd1 < 0) { ULONG arg[5]; arg[0] = f; arg[1] = 0; arg[2] = l; arg[3] = MKBADDR(vol); curvol = MKBADDR(vol); arg[4] = (ULONG)"Name";
    for (t = 0; t < 5; t++) for (i = 1; i < 400; i++) { rn = 0; nreq = 0; rq[0] = 0; answers = 0; begin(); r_ = ErrorReport(i, t, arg[t], port); e_ = err(); if (!nreq && r_ == -1 && e_ == 77) continue; sprintf(w, "type %d code %d", t, i); out(w, 0); printf("   asked %d%s\n", nreq, rq); }
    for (t = 0; t < 5; t++) { static LONG c[] = { 218, 221, 225, 226, 288, 296, 214, 205, 0 }; for (i = 0; c[i]; i++) { sprintf(w, "retry: type %d code %ld", t, c[i]); REQ(w, 1, ErrorReport(c[i], t, arg[t], port)); first = -1; REQ("disk inserted", 1, ErrorReport(c[i], t, arg[t], port)); first = 1; } } }
    if (odd1 >= 0) { static LONG c[] = { 214, 218, 221, 225, 226, 288, 296 }; int k; i = odd1; curvol = i == 9 ? 0 : MKBADDR(vol); for (k = 0; k < 7; k++) { sprintf(w, "odd %d code %ld", i, c[k]); REQ(w, 0, i == 0 ? ErrorReport(c[k], 0, 0, 0) : i == 1 ? ErrorReport(c[k], 2, 0, 0) : i == 2 ? ErrorReport(c[k], 2, ram, 0) : i == 3 ? ErrorReport(c[k], 0, nil, 0) : i == 4 ? ErrorReport(c[k], 2, 0, port) : i == 5 ? ErrorReport(c[k], 7, 0, port) : i == 6 ? ErrorReport(c[k], 1, 0, port) : i == 7 ? ErrorReport(c[k], 3, 0, port) : i == 8 ? ErrorReport(c[k], 4, 0, port) : i == 9 ? ErrorReport(c[k], 0, f, 0) : i == 10 ? ErrorReport(c[k], 3, (ULONG)vol, 0) : i == 11 ? ErrorReport(c[k], 3, MKBADDR(vol), 0) : i == 12 ? (me->pr_FileSystemTask = port, ErrorReport(c[k], 4, (ULONG)"Name", 0)) : i == 13 ? (me->pr_FileSystemTask = port, ErrorReport(c[k], 3, MKBADDR(vol), 0)) : i == 14 ? (vol->dol_Task = 0, ErrorReport(c[k], 3, MKBADDR(vol), 0)) : i == 15 ? (vol->dol_Task = 0, ErrorReport(c[k], 2, l, 0)) : i == 16 ? (dev->dol_Task = 0, ErrorReport(c[k], 2, 0, port)) : (((struct FileLock *)BADDR(l))->fl_Volume = 0, ErrorReport(c[k], 2, l, 0))); } vol->dol_Task = port; dev->dol_Task = port; goto end; }
    me->pr_WindowPtr = (APTR)-1; REQ("window -1", 1, ErrorReport(226, 2, l, port)); me->pr_WindowPtr = (APTR)0x1234; REQ("a window", 1, ErrorReport(226, 2, l, port)); me->pr_WindowPtr = 0; REQ("code 0", 1, ErrorReport(0, 2, l, port));
end: catch_(0); UnLock(l); UnLock(ram); Close(f); Close(nil);
}
/* the calls that ask */
static void mend(void) { if (answers <= 1) fail = 0; }
static void mount1(void) { if (answers <= 1 && !entry_("NOSUCH")) { struct DosList *d = MakeDosEntry("NOSUCH", DLT_DEVICE); d->dol_Task = port; AddDosEntry(d); } }
static void askg(void)
{
    BPTR x, f; char b[20]; static LONG c[] = { 218, 225, 226, 221, 214, 0 }; int i, k; char w[60]; catch_(1); during = mend; curvol = MKBADDR(vol);
    for (i = 0; c[i]; i++) for (k = 0; k < 3; k++) { fail = 0; f = Open("TST:f", 1004); 
#define T(s, y) failing(c[i], 1, 1000); sprintf(w, s " %ld, %d", c[i], k); REQ(w, k, y); 
        T("Lock", (x = Lock("TST:a", -2)) != 0) if (x) UnLock(x); T("Lock multi", (x = Lock("TSTM:a", -2)) != 0) if (x) UnLock(x); T("Delete", DeleteFile("a")) T("Read", Read(f, b, 5)) T("Rename", Rename("TST:a", "TST:b")) fail = 0; Close(f); }
    fail = 0; during = 0; REQ("no such volume", 0, Lock("NOSUCH:x", -2)); REQ("no such volume", 2, Lock("NOSUCH:x", -2)); REQ("GetDeviceProc", 0, GetDeviceProc("NOSUCH:x", 0)); REQ("DeviceProc", 0, DeviceProc("NOSUCH:x")); REQ("Open", 0, Open("NOSUCH:x", 1005)); REQ("IsFileSystem", 0, IsFileSystem("NOSUCH:x")); AssignLate("LATER", "NOSUCH:x"); REQ("late", 0, Lock("LATER:q", -2)); AssignPath("NONL", "NOSUCH:x"); REQ("path", 0, Lock("NONL:q", -2)); REQ("NIL", 0, Lock("NIL:", -2)); REQ("long name", 0, Lock("abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz:q", -2)); { APTR c = me->pr_ConsoleTask; BPTR h = me->pr_HomeDir; me->pr_ConsoleTask = 0; me->pr_HomeDir = 0; REQ("no home", 0, Lock("PROGDIR:x", -2)); REQ("no console", 0, GetDeviceProc("CONSOLE:", 0)); me->pr_ConsoleTask = c; me->pr_HomeDir = h; } REQ("PutVar", 0, SetVar("x", "y", -1, GVF_GLOBAL_ONLY));
    vol->dol_Task = 0; REQ("volume away", 0, Lock("TstVol:x", -2)); REQ("volume away", 1, Lock("TstVol:x", -2)); vol->dol_Task = port; during = mount1; REQ("comes then", 2, (x = Lock("NOSUCH:x", -2)) != 0); during = 0; AssignLock("ENV", 0); REQ("GetVar without ENV:", 0, GetVar("x", w, 20, 0)); REQ("SetVar without ENV:", 0, SetVar("x", "x", -1, 0x100)); REQ("DeleteVar without ENV:", 0, DeleteVar("x", 0)); catch_(0);
}

/* ---- a handler is started when it is first asked for ---- */
static struct DosList *sd, *sd2; static int smode, inner; static volatile int second, starts; static struct DevProc *volatile sdp; static ULONG seg[4];
static void other(void) { sdp = GetDeviceProc("HD0:y", 0); second = 1; } static char sl[600]; static volatile int sn;
static void started(void)
{
    struct Process *p = (struct Process *)FindTask(0); struct DosPacket *k = WaitPkt(); UBYTE *b = BADDR(k->dp_Arg1); char *stk = (char *)p->pr_Task.tc_SPUpper;
    sn = 1; sprintf(sl, "type %ld name '%.*s' startup %lx node %d arg4 %lx; task '%s' pri %d stack %ld (%ld) cli %d cd %d in %d out %d window %lx console %d fs %d home %d seg %d segs %ld glob %lx", k->dp_Type, b ? *b : 0, b ? (char *)b + 1 : "", k->dp_Arg2, BADDR(k->dp_Arg3) == sd, k->dp_Arg4, p->pr_Task.tc_Node.ln_Name, p->pr_Task.tc_Node.ln_Pri, p->pr_StackSize, stk - (char *)p->pr_Task.tc_SPLower, p->pr_CLI != 0, p->pr_CurrentDir != 0, p->pr_CIS != 0, p->pr_COS != 0, (ULONG)p->pr_WindowPtr, p->pr_ConsoleTask != 0, p->pr_FileSystemTask != 0, p->pr_HomeDir != 0, p->pr_SegList != 0, p->pr_SegList ? ((ULONG *)BADDR(p->pr_SegList))[0] : 0, (ULONG)p->pr_GlobVec);
    starts++; if (inner == 1) Delay(25); if (inner == 2 && BADDR(k->dp_Arg3) == sd) { struct DevProc *d = GetDeviceProc("HDX:y", 0); second = d != 0; if (d) FreeDeviceProc(d); } if (BADDR(k->dp_Arg3) == sd2) { sd2->dol_Task = &p->pr_MsgPort; ReplyPkt(k, -1, 0); Wait(0); }
    if (smode != 1 && smode != 2) sd->dol_Task = &p->pr_MsgPort; ReplyPkt(k, smode == 2 || smode == 3 ? 0 : -1, smode == 2 || smode == 3 ? 212 : 0); if (smode == 2) return;
    for (;;) { k = WaitPkt(); if (k->dp_Type == 9999) { ReplyPkt(k, -1, 0); return; } ReplyPkt(k, 0, 205); }
}
static void start(void)
{
    int i, k; struct DevProc *d; char w[60]; UWORD *u = (UWORD *)(seg + 2); BPTR f; static ULONG hunk[] = { 0x3f3, 0, 1, 0, 0, 2, 0x3e9, 2, 0, 0, 0x3f2 };
    seg[0] = 16; seg[1] = 0; u[0] = 0x4ef9; u[1] = (ULONG)started >> 16; u[2] = (ULONG)started; hunk[8] = seg[2]; hunk[9] = seg[3]; f = Open("RAM:handler", 1006); Write(f, hunk, sizeof(hunk)); Close(f); CacheClearU();
    if (odd1 == 20) inner = 1; if (odd1 == 21) { struct DeviceNode *v; inner = 2; sd2 = MakeDosEntry("HDX", DLT_DEVICE); v = (struct DeviceNode *)sd2; v->dn_StackSize = 6000; v->dn_GlobalVec = -1; v->dn_SegList = MKBADDR(seg + 1); AddDosEntry(sd2); }
    if (inner == 1) { struct TagItem t[3]; t[0].ti_Tag = NP_Entry; t[0].ti_Data = (ULONG)other; t[1].ti_Tag = NP_WindowPtr; t[1].ti_Data = -1; t[2].ti_Tag = TAG_DONE; second = 0; k = 0; sd = MakeDosEntry("HD0", DLT_DEVICE); { struct DeviceNode *v = (struct DeviceNode *)sd; v->dn_StackSize = 6000; v->dn_GlobalVec = -1; v->dn_SegList = MKBADDR(seg + 1); AddDosEntry(sd); } SetTaskPri(FindTask(0), 1); CreateNewProc(t); PTR("first", d = GetDeviceProc("HD0:x", 0)); Delay(60); printf("   started %d, second %d %d, same %d\n", starts, second, sdp != 0, d && sdp && d->dvp_Port == sdp->dvp_Port); return; }
    for (i = 0; i < 14; i++) { if ((odd1 < 0 && i > 6) || (odd1 >= 0 && i != odd1 && !(inner == 2 && i == 0))) continue; char n[8]; struct DeviceNode *v; sprintf(n, "HD%d", i); sd = MakeDosEntry(n, DLT_DEVICE); v = (struct DeviceNode *)sd; v->dn_StackSize = i == 1 ? 4096 : i == 2 ? 3000 : 6000; v->dn_Priority = i == 1 ? 5 : i == 2 ? -3 : 0; v->dn_Startup = 0x1234; v->dn_GlobalVec = i == 3 ? -2 : i == 10 ? 0 : i == 11 ? 1 : -1; smode = i == 4 ? 1 : i == 5 ? 2 : i == 6 ? 3 : 0;
        if (i < 7 || i > 9) v->dn_SegList = MKBADDR(seg + 1); else { static ULONG hn[8]; char *t = i == 7 ? "RAM:handler" : i == 8 ? "RAM:nothandler" : ""; *(UBYTE *)hn = strlen(t); strcpy((char *)hn + 1, t); v->dn_Handler = i == 9 ? 0 : MKBADDR(hn); }
        AddDosEntry(sd); for (k = 0; k < 2; k++) { sn = 0; sl[0] = 0; sprintf(w, "HD%d, %d", i, k); PTR(w, d = GetDeviceProc(n[0] ? strcat(n, k ? "x" + 1 : ":x") : 0, 0)); Delay(2); printf("   started %d: %s\n", sn, sl); if (inner) printf("   the other one: %d\n", second); printf("   dn_Task %d mine %d seglist %d\n", sd->dol_Task != 0, d ? d->dvp_Port == sd->dol_Task : -1, v->dn_SegList != 0); if (d) FreeDeviceProc(d); }
        n[3] = ':'; n[4] = 0; PTR("DeviceProc", DeviceProc(n)); PTR("Lock", Lock(n, -2)); PTR("Open", Open(n, 1005)); RemDosEntry(sd); if (sd->dol_Task) DoPkt(sd->dol_Task, 9999, 0, 0, 0, 0, 0); Delay(2); }
}

/* calls in a second */
#define SPEED(what, x) { struct DateStamp a, b; LONG n = 0; DateStamp(&a); do DateStamp(&b); while (b.ds_Tick == a.ds_Tick); a = b; do { for (i = 0; i < 20; i++) { x; } n += 20; DateStamp(&b); } while ((b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick < 100); printf("%-28s %6ld\n", what, n / 2); }
static void nspeed(void)
{
    int i; char bb[80]; struct DevProc *d; BPTR l, m; char w[20];
    for (i = 0; i < 15; i++) { sprintf(w, "var%d", i); SetVar(w, "a value", -1, GVF_LOCAL_ONLY); }
    SPEED("FindVar", FindVar("var9", 0)) SPEED("FindVar, none", FindVar("nosuch", 0)) SPEED("GetVar", GetVar("var9", bb, 80, 0)) SPEED("SetVar", SetVar("var9", "another", -1, GVF_LOCAL_ONLY))
    SetVar("glob", "world", -1, GVF_GLOBAL_ONLY); SPEED("GetVar global in RAM:", GetVar("glob", bb, 80, 0)) SPEED("SetVar global in RAM:", SetVar("glob", "world", -1, GVF_GLOBAL_ONLY))
    SPEED("GetDeviceProc here", d = GetDeviceProc("a", 0); FreeDeviceProc(d)) SPEED("GetDeviceProc RAM:", d = GetDeviceProc("RAM:a", 0); FreeDeviceProc(d)) SPEED("GetDeviceProc SYS:", d = GetDeviceProc("SYS:a", 0); FreeDeviceProc(d)) SPEED("GetDeviceProc NOSUCH:", GetDeviceProc("NOSUCH:a", 0))
    l = Lock("RAM:", -2); SPEED("AssignLock", m = DupLock(l); AssignLock("AA", m)) SPEED("Lock T:", UnLock(Lock("T:", -2)))
}
static void loop(void) { AssignPath("LOOP", "LOOP:x"); PTR("a path to itself", Lock("LOOP:y", -2)); AssignLate("LATER", "LATER:x"); PTR("late to itself", Lock("LATER:y", -2)); PTR("and still alive", Lock("TST:y", -2)); }

int main(int c, char **v)
{
    static struct { char *n; void (*f)(void); } g[] = { { "var", var }, { "varmem", varmem }, { "texts", texts }, { "notext", notext }, { "varfs", varfs }, { "assign", assign }, { "gdp", gdp }, { "report", report }, { "ask", askg }, { "start", start }, { "nspeed", nspeed }, { "loop", loop }, { 0 } }; int i, k; BPTR cd = setup();
    for (k = 1; k < c; k++) for (i = 0; g[i].n; i++) if (!strcmp(v[k], g[i].n)) { printf("== %s\n", g[i].n); g[i].f(); }
    if (c == 2 && !strncmp(v[1], "rep", 3) && v[1][3] != 'o') { odd1 = atoi(v[1] + 3); report(); } if (c == 2 && !strncmp(v[1], "st", 2) && v[1][2] != 'a') { odd1 = atoi(v[1] + 2); start(); }
    printf("ended\n"); fflush(stdout); CurrentDir(cd); Wait(SIGBREAKF_CTRL_C); return 0;
}
