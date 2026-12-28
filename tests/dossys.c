/* SPDX-License-Identifier: MPL-2.0 */
/* dossys GROUP... - asks dos.library about processes, Shell fields, its objects and lists and prints the answers without addresses, so that 3.1's can be compared
 * with ours (tests/dostest.py runs it). Groups: obj cliname seg dlist dlock pkt time misc */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/dostags.h>
#include <dos/exall.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>

extern struct ExecBase *SysBase;
static struct Process *me;
#define SAY(...) do { printf(__VA_ARGS__); fflush(stdout); } while (0)

/* a structure as longs, without zeros; pointers only as what they point to */
static void dump(const char *what, void *p, int n)
{
    ULONG *l = p, a = (ULONG)p; int i;
    printf("%s:", what); if (!p) { printf(" none\n"); return; }
    for (i = 0; i < n; i++) {
        ULONG v = l[i];
        if (!v) continue;
        printf(" %d=", i * 4);
        if (v >= a && v < a + n * 4) printf("self+%ld", v - a);
        else if (v < 0x40000000 && v * 4 >= a && v * 4 < a + n * 4) printf("bself+%ld", v * 4 - a);
        else if (v == (ULONG)&me->pr_MsgPort) printf("my port");
        else if (v > 0x10000 && TypeOfMem((APTR)v)) printf("ptr");
        else if (v > 0x4000 && v < 0x40000000 && TypeOfMem((APTR)(v * 4))) printf("bptr");
        else printf("%lx", v);
    }
    SAY("\n");
}
static void bstr(const char *what, BSTR b) { UBYTE *s = BADDR(b); int i; printf("%s: ", what); if (!s) { SAY("none\n"); return; } printf("%d \"", s[0]); for (i = 1; i <= s[0]; i++) putchar(s[i] < 32 ? '.' : s[i]); SAY("\" then %02x\n", s[i]); }

static void obj(void)
{
    static int size[] = { 11, 4, 65, 12, 16, 8 }; int t; APTR p; struct CommandLineInterface *c;
    for (t = 0; t < 6; t++) {
        char n[30]; SetIoErr(77); p = AllocDosObject(t, 0); sprintf(n, "type %d err %ld long %d", t, IoErr(), (int)((ULONG)p & 3)); dump(n, p, size[t]);
        if (t == 3 && p) { struct Message *m = (struct Message *)p - 1; SAY("message: link %d name %d size %ld\n", *(APTR *)p == m, m->mn_Node.ln_Name == p, ((ULONG *)m)[-1]); } else if (p) SAY("size %ld\n", ((ULONG *)p)[-1]);
        if (t == DOS_CLI && p) { ULONG *q; int i; BSTR z[4]; c = p; z[0] = c->cli_SetName; z[1] = c->cli_CommandName; z[2] = c->cli_CommandFile; z[3] = c->cli_Prompt; for (i = 0; i < 4; i++) { q = BADDR(z[i]); SAY("buffer %d: size %ld\n", i, q[-1]); } }
        if (t == DOS_CLI && p) { c = p; bstr("dir", c->cli_SetName); bstr("name", c->cli_CommandName); bstr("file", c->cli_CommandFile); bstr("prompt", c->cli_Prompt); }
        if (p) FreeDosObject(t, p);
    }
    for (t = 6; t < 9; t++) { SetIoErr(77); p = AllocDosObject(t, 0); SAY("type %d: %d err %ld\n", t, p != 0, IoErr()); }
    { static LONG m[] = { MODE_OLDFILE, MODE_NEWFILE, MODE_READWRITE, 0, 5 }; for (t = 0; t < 5; t++) { struct TagItem g[2]; g[0].ti_Tag = ADO_FH_Mode; g[0].ti_Data = m[t]; g[1].ti_Tag = TAG_DONE; p = AllocDosObject(DOS_FILEHANDLE, g); printf("mode %ld ", m[t]); dump("fh", p, 11); FreeDosObject(DOS_FILEHANDLE, p); } }
    { struct TagItem g[5]; int k; for (t = 0; t < 4; t++) for (k = 1; k < 200; k = k * 3 + 7) { ULONG s; g[0].ti_Tag = ADO_DirLen + t; g[0].ti_Data = k; g[1].ti_Tag = TAG_DONE; c = AllocDosObject(DOS_CLI, g);
        s = c ? (t == 0 ? c->cli_SetName : t == 1 ? c->cli_CommandName : t == 2 ? c->cli_CommandFile : c->cli_Prompt) : 0; SAY("cli tag %d %d: size %ld\n", t, k, s ? ((ULONG *)BADDR(s))[-1] : 0); if (c) FreeDosObject(DOS_CLI, c); } }
    SetIoErr(77); FreeDosObject(DOS_FIB, 0); FreeDosObject(99, 0); SAY("free nothing: err %ld\n", IoErr());
}

static void cliname(void)
{
    struct CommandLineInterface *c = Cli(); char l[300], b[300]; int k, i, n; static int len[] = { 0, 1, 5, 57, 58, 59, 77, 78, 79, 101, 102, 103, 104, 200, 254, 255, 256, 299 };
    char was[3][300]; GetCurrentDirName(was[0], 300); GetProgramName(was[1], 300); GetPrompt(was[2], 300);
    for (k = 0; k < 3; k++) for (i = 0; i < 18; i++) {
        BSTR s = k == 0 ? c->cli_SetName : k == 1 ? c->cli_CommandName : c->cli_Prompt; LONG r, e; UBYTE *q;
        memset(l, 'n', 300); l[len[i]] = 0; SetIoErr(77); r = k == 0 ? SetCurrentDirName(l) : k == 1 ? SetProgramName(l) : SetPrompt(l); e = IoErr();
        q = BADDR(s); { UBYTE a = q[0], z = q[a + 1]; SAY("set %d len %d: %ld err %ld, length %d then %02x, same buffer %d\n", k, len[i], r, e, a, z == 'n' ? z : z ? 1 : 0, s == (k == 0 ? c->cli_SetName : k == 1 ? c->cli_CommandName : c->cli_Prompt)); }
    }
    for (k = 0; k < 3; k++) { strcpy(l, "abcdef"); k == 0 ? SetCurrentDirName(l) : k == 1 ? SetProgramName(l) : SetPrompt(l);
        for (n = 0; n < 11; n++) { LONG r, e; memset(b, '#', 20); SetIoErr(77); r = k == 0 ? GetCurrentDirName(b + 4, n) : k == 1 ? GetProgramName(b + 4, n) : GetPrompt(b + 4, n); e = IoErr(); printf("get %d size %d: %ld err %ld ", k, n, r, e); for (i = 0; i < 14; i++) putchar(b[i] ? b[i] : '0'); SAY("\n"); } }
    SetCurrentDirName(was[0]); SetProgramName(was[1]); SetPrompt(was[2]);
    { BPTR z = me->pr_CLI; LONG r[6], e[6]; me->pr_CLI = 0; for (i = 0; i < 6; i++) { SetIoErr(77); r[i] = i == 0 ? SetCurrentDirName("a") : i == 1 ? SetProgramName("a") : i == 2 ? SetPrompt("a") : i == 3 ? GetCurrentDirName(b, 100) : i == 4 ? GetProgramName(b, 100) : GetPrompt(b, 100); e[i] = IoErr(); if (i == 3) strcpy(l, b); } me->pr_CLI = z;
      for (i = 0; i < 6; i++) printf("no cli %d: %ld err %ld\n", i, r[i], e[i]); SAY("dir \"%s\"\n", l); }
    { BPTR a = me->pr_COS, s = me->pr_CES; SAY("args \"%.8s\"\n", GetArgStr() ? (char *)GetArgStr() : "none"); (void)a; (void)s; }
    SAY("maxcli %ld array %ld\n", MaxCli(), ((LONG *)BADDR(DOSBase->dl_Root->rn_TaskArray))[0]);
    for (n = -2; n < 25; n++) { struct Process *p = FindCliProc(n); LONG *t = BADDR(DOSBase->dl_Root->rn_TaskArray); SAY("%d:%d%s ", n, p ? (int)p->pr_TaskNum : 0, n > 0 && n <= t[0] && (t[n] ? t[n] == (LONG)&p->pr_MsgPort : !p) ? "" : "?"); }
    SAY("\n");
}

static struct Segment *first(void) { struct DosInfo *d = BADDR(DOSBase->dl_Root->rn_Info); return BADDR((BPTR)d->di_NetHand); }
static char *at(struct Segment *x) { return !x ? "none" : x == first() ? "first" : "later"; }
static void seg(void)
{
    struct Segment *s, *t; int i; LONG r; static BPTR z[4]; BPTR fake;
    z[0] = 4; fake = MKBADDR(((ULONG)z + 3) & ~3);
    Forbid(); for (s = first(), i = 0; s && i < 60; s = BADDR(s->seg_Next)) i++; Permit(); SAY("%d entries, the other field %d\n", i, ((struct DosInfo *)BADDR(DOSBase->dl_Root->rn_Info))->di_McName != 0);
    Forbid(); s = FindSegment("CLI", 0, 1); t = FindSegment("cli", 0, 0); Permit(); SAY("cli: system %d not system %d\n", s != 0, t != 0);
    static struct { char *n; LONG u; } a[] = { { "TstA", 1 }, { "tsta", 0 }, { "TstB", -1 }, { "TstC", -2 }, { "TstD", -999 }, { "TstE", 5 }, { "TstF", 0 }, { "TstG", -3 }, { "", 1 }, { "TstA", 1 }, { "a very long name of a segment with more than thirty characters in it", 1 }, { 0 } };
    for (i = 0; a[i].n; i++) { SetIoErr(77); r = AddSegment(a[i].n, fake, a[i].u); s = first(); SAY("add %s %ld: %ld err %ld; ", a[i].n, a[i].u, r, IoErr()); printf("uc %ld seg %d ", s->seg_UC, s->seg_Seg == fake); bstr("first", MKBADDR(s) + 3); }
    for (i = 0; a[i].n; i++) { LONG e; SetIoErr(77); t = FindSegment(a[i].n, 0, 0); e = IoErr(); SAY("find %s: %s uc %ld err %ld; ", a[i].n, at(FindSegment(a[i].n, 0, 0)), t ? t->seg_UC : 0, e); SetIoErr(77); t = FindSegment(a[i].n, 0, 1); e = IoErr(); SAY("system: %s uc %ld err %ld; ", at(FindSegment(a[i].n, 0, 1)), t ? t->seg_UC : 0, e); t = FindSegment(a[i].n, t, 1); SAY("next %d\n", t != 0); }
    t = FindSegment("TSTA", 0, 0); { struct Segment *u = FindSegment("TstA", t, 0); SAY("second TstA %d, not the same %d\n", u != 0, u != t); }
    for (i = 0; a[i].n; i++) { LONG u; int k; for (k = 0; k < 2; k++) { Forbid(); for (t = first(); t; t = BADDR(t->seg_Next)) { UBYTE *q = t->seg_Name; if (t->seg_Seg == fake && q[0] == strlen(a[i].n) && !memcmp(q + 1, a[i].n, q[0])) break; } Permit(); if (!t) break;
        u = t->seg_UC; t->seg_Seg = 0; SetIoErr(77); r = RemSegment(t); SAY("remove %s uc %ld: %ld err %ld\n", a[i].n, u, r, IoErr()); if (!r) { t->seg_UC = 1; r = RemSegment(t); SAY(" with uc 1: %ld err %ld\n", r, IoErr()); } } }
    Forbid(); for (s = first(), i = 0; s && i < 60; s = BADDR(s->seg_Next)) i++; Permit(); SAY("%d entries\n", i);
}

static struct DosList *head(void) { struct DosInfo *d = BADDR(DOSBase->dl_Root->rn_Info); return BADDR(d->di_DevInfo); }
static int nth(struct DosList *x) { struct DosList *d; int i = 1; if (!x) return 0; for (d = head(); d; d = BADDR(d->dol_Next), i++) if (d == x) return i; return -1; }
static void dlist(void)
{
    static char *nm[] = { "TstDev", "tstdev", "TstAsn", "TstVol", "TstVol", "TstLate", "TstNon", "TstOdd", "TstVol", 0 }; static LONG ty[] = { 0, 1, 1, 2, 2, 3, 4, -1, 0 };
    struct DosList *d[10], *l, *x; int i, k; LONG r, e;
    for (i = 0; nm[i]; i++) { char n[40]; SetIoErr(77); d[i] = MakeDosEntry(nm[i], ty[i]); sprintf(n, "make %s %ld err %ld", nm[i], ty[i], IoErr()); dump(n, d[i], 11); if (d[i]) { bstr("name", d[i]->dol_Name); SAY("sizes %ld %ld\n", ((ULONG *)d[i])[-1], ((ULONG *)BADDR(d[i]->dol_Name))[-1]); } }
    { struct DosList *o = MakeDosEntry("with:colon", 0); dump("colon", o, 11); if (o) { bstr("name", o->dol_Name); FreeDosEntry(o); } o = MakeDosEntry("x", 77); SAY("type 77: %d err %ld\n", o != 0, IoErr()); if (o) FreeDosEntry(o); o = MakeDosEntry("", 0); SAY("no name: %d\n", o != 0); if (o) FreeDosEntry(o); }
    if (d[4]) d[4]->dol_misc.dol_volume.dol_VolumeDate.ds_Days = 5;
    for (i = 0; nm[i]; i++) if (d[i]) { SetIoErr(77); r = AddDosEntry(d[i]); e = IoErr(); SAY("add %s %ld: %ld err %ld place %d\n", nm[i], ty[i], r, e, nth(d[i])); }
    { static ULONG f[] = { LDF_DEVICES, LDF_VOLUMES, LDF_ASSIGNS, LDF_ALL, 0 }; static char *q[] = { "TSTDEV", "tstasn", "tstvol", "TstLate", "TstNon", "TstOdd", "tstvol:", "TstVol:x", "TstVo", "", 0 };
      for (k = 0; k < 5; k++) { int c = 0, own = 0; l = LockDosList(f[k] | LDF_READ); x = l; while ((x = NextDosEntry(x, f[k]))) { c++; for (i = 0; nm[i]; i++) if (x == d[i]) own = own * 10 + i + 1; if (c > 90) break; }
        UnLockDosList(f[k] | LDF_READ); SAY("flags %lx: %s, ours %d\n", f[k], c ? "some" : "none", own);
        for (i = 0; q[i]; i++) { l = LockDosList(f[k] | LDF_READ); SetIoErr(77); x = FindDosEntry(l, q[i], f[k]); e = IoErr(); r = 0; { int j; for (j = 0; nm[j]; j++) if (x == d[j]) r = j + 1; if (x && !r) r = -1; }
          { struct DosList *y = x ? NextDosEntry(x, f[k]) : 0; struct DosList *w = x ? FindDosEntry(x, q[i], f[k]) : 0, *v = y ? FindDosEntry(y, q[i], f[k]) : 0; int j, a = 0; for (j = 0; nm[j]; j++) if (v == d[j]) a = j + 1; UnLockDosList(f[k] | LDF_READ); printf(" %s=%ld e%ld same%d next%d;", q[i], r, e, w == x, a); } } SAY("\n"); } }
    { LONG n; for (n = 0; n < 2; n++) for (i = 0; nm[i]; i++) if (d[i]) { LockDosList(LDF_ALL | LDF_WRITE); SetIoErr(77); r = RemDosEntry(d[i]); e = IoErr(); UnLockDosList(LDF_ALL | LDF_WRITE); SAY("remove %s: %ld err %ld place %d\n", nm[i], r, e, nth(d[i])); } }
    for (i = 0; nm[i]; i++) if (d[i]) FreeDosEntry(d[i]); FreeDosEntry(0); SAY("freed\n");
}

/* which types may have the same name */
static void clash(void)
{
    static LONG ty[] = { 0, 1, 2, 3, 4, -1 }; int i, k, t; struct DosList *a, *b; LONG r, e, q;
    for (i = 0; i < 6; i++) for (k = 0; k < 6; k++) for (t = 0; t < (i == 2 && k == 2 ? 4 : 1); t++) { a = MakeDosEntry("TstClash", ty[i]); b = MakeDosEntry("tstclash", ty[k]); if (t == 1) b->dol_misc.dol_volume.dol_VolumeDate.ds_Days = 1; if (t == 2) b->dol_misc.dol_volume.dol_VolumeDate.ds_Minute = 1; if (t == 3) b->dol_misc.dol_volume.dol_VolumeDate.ds_Tick = 1;
        q = AddDosEntry(a); SetIoErr(77); r = AddDosEntry(b); e = IoErr(); LockDosList(LDF_ALL | LDF_WRITE); if (r) RemDosEntry(b); if (q) RemDosEntry(a); UnLockDosList(LDF_ALL | LDF_WRITE); FreeDosEntry(a); FreeDosEntry(b); SAY("%ld then %ld (%d): %ld %ld err %ld\n", ty[i], ty[k], t, q, r, e); }
}

/* which semaphores each kind of lock takes */
static void sems(const char *s, ULONG f)
{
    struct DosInfo *d = BADDR(DOSBase->dl_Root->rn_Info); struct SignalSemaphore *m = &d->di_DevLock; int i, n[3], q[3], o[3], t = SysBase->TDNestCnt;
    Forbid(); for (i = 0; i < 3; i++) { n[i] = m[i].ss_NestCount; q[i] = m[i].ss_QueueCount; o[i] = m[i].ss_Owner == (struct Task *)me; } Permit();
    SAY("%s %lx: dev %d %d %d, entry %d %d %d, delete %d %d %d, forbid %d\n", s, f, n[0], q[0], o[0], n[1], q[1], o[1], n[2], q[2], o[2], t);
}
static void dlock(void)
{
    static ULONG f[] = { LDF_ALL, LDF_DEVICES, LDF_VOLUMES, LDF_ASSIGNS, LDF_ENTRY, LDF_DELETE, LDF_ENTRY | LDF_DELETE, LDF_ALL | LDF_ENTRY, LDF_ALL | LDF_DELETE, LDF_ALL | LDF_ENTRY | LDF_DELETE, 0 }; int i, w, a; struct DosList *l;
    sems("free", 0);
    for (a = 0; a < 2; a++) for (i = 0; i < 11; i++) for (w = 1; w < 3; w++) { ULONG g = f[i] | w; l = a ? AttemptLockDosList(g) : LockDosList(g); sems(a ? "attempt" : "lock", g); if ((ULONG)l > 1) UnLockDosList(g); SAY(" gave %s\n", l == 0 ? "0" : l == (APTR)1 ? "1" : "a list"); }
    l = LockDosList(LDF_ALL | LDF_READ); LockDosList(LDF_ALL | LDF_READ); sems("twice", 0); UnLockDosList(LDF_ALL | LDF_READ); UnLockDosList(LDF_ALL | LDF_READ); sems("free", 0);
    l = LockDosList(LDF_ALL); SAY("gave %d\n", l != 0); sems("neither", LDF_ALL); if (l) UnLockDosList(LDF_ALL); sems("free", 0);
}

/* somebody else has the list */
static volatile ULONG hflag; static struct Process *hp;
static void holder(void) { ULONG f = hflag; LockDosList(f); hp = (struct Process *)FindTask(0); Wait(SIGBREAKF_CTRL_F); UnLockDosList(f); hp = 0; }
static void held(void)
{
    static ULONG f[] = { LDF_ALL | 1, LDF_ALL | 2, LDF_ENTRY | 1, LDF_DELETE | 2, 0 }, q[] = { LDF_ALL | 1, LDF_ALL | 2, LDF_ASSIGNS | 1, LDF_ENTRY | 1, LDF_ENTRY | 2, LDF_DELETE | 1, 0 }; int i, k; struct TagItem g[3]; struct DosList *l;
    for (i = 0; f[i]; i++) { hflag = f[i]; hp = 0; g[0].ti_Tag = NP_Entry; g[0].ti_Data = (ULONG)holder; g[1].ti_Tag = TAG_DONE; if (!CreateNewProc(g)) return; while (!hp) Delay(1);
        for (k = 0; q[k]; k++) { SetIoErr(77); l = AttemptLockDosList(q[k]); if ((ULONG)l > 1) UnLockDosList(q[k]); printf("held %lx, attempt %lx: %s err %ld; ", f[i], q[k], l == 0 ? "0" : l == (APTR)1 ? "1" : "a list", IoErr()); sems("then", 0); }
        Signal((struct Task *)hp, SIGBREAKF_CTRL_F); while (hp) Delay(1); Delay(2); }
}
/* more Shells */
static void clis(void)
{
    int i, n; BPTR nil = Open("NIL:", MODE_NEWFILE);
    for (i = 0; i < 4; i++) { if (i) { Execute(i == 2 ? "Run >NIL: <NIL: C:Wait 2" : "Run >NIL: <NIL: C:Wait 6", 0, nil); Delay(50); } SAY("%d more: max %ld;", i, MaxCli()); for (n = 1; n < 9; n++) { struct Process *p = FindCliProc(n); SAY(" %d", p ? (int)p->pr_TaskNum : 0); } SAY("\n"); }
    Delay(125); SAY("later: max %ld;", MaxCli()); for (n = 1; n < 9; n++) { struct Process *p = FindCliProc(n); SAY(" %d", p ? (int)p->pr_TaskNum : 0); } SAY("\n"); Delay(250); SAY("at the end: max %ld\n", MaxCli()); Close(nil);
}
/* a handler that answers with what it got */
static struct MsgPort *hport; static volatile LONG seen[12];
static void handler(void)
{
    struct Process *h = (struct Process *)FindTask(0); struct Message *m; struct DosPacket *p; LONG t; hport = &h->pr_MsgPort;
    do { p = WaitPkt(); m = p->dp_Link; seen[0] = p->dp_Type; seen[1] = p->dp_Arg1; seen[2] = p->dp_Arg2; seen[3] = p->dp_Arg3; seen[4] = p->dp_Arg4; seen[5] = p->dp_Arg5; seen[6] = p->dp_Port == &me->pr_MsgPort; seen[7] = m->mn_Node.ln_Name == (char *)p; seen[8] = m->mn_ReplyPort != 0; seen[9] = m->mn_Node.ln_Type;
        t = p->dp_Type; ReplyPkt(p, p->dp_Arg1 + 1, p->dp_Arg2 + 2); } while (t != 9999);
}
static void saw(const char *w) { int i; printf("%s: the handler saw", w); for (i = 0; i < 10; i++) printf(" %ld", seen[i]); SAY("\n"); }
static LONG waits; static struct Message *mywait(void) { struct Message *m; waits++; while (!(m = GetMsg(&me->pr_MsgPort))) WaitPort(&me->pr_MsgPort); return m; }
static volatile LONG tr, tw; static struct Task *tt; static struct MsgPort *tp;
static void plain(void) { struct Task *t = tt; tr = DoPkt(hport, 500, 41, 0, 0, 0, 0); tw = 1; Signal(t, SIGBREAKF_CTRL_E); Wait(0); }
static void pkt(void)
{
    struct TagItem g[5]; struct DosPacket *p; LONG r, e;
    g[0].ti_Tag = NP_Entry; g[0].ti_Data = (ULONG)handler; g[1].ti_Tag = NP_Name; g[1].ti_Data = (ULONG)"tsthandler"; g[2].ti_Tag = TAG_DONE; hport = 0;
    if (!CreateNewProc(g)) { SAY("no process\n"); return; } while (!hport) Delay(1);
    SetIoErr(77); r = DoPkt(hport, 500, 1, 2, 3, 4, 5); e = IoErr(); SAY("DoPkt %ld err %ld\n", r, e); saw("DoPkt");
    SetIoErr(77); r = DoPkt(hport, -7, -1, -2, 0, 0, 0); e = IoErr(); SAY("DoPkt %ld err %ld\n", r, e);
    me->pr_PktWait = mywait; r = DoPkt(hport, 501, 10, 20, 0, 0, 0); me->pr_PktWait = 0; SAY("own wait: %ld err %ld, called %ld\n", r, IoErr(), waits);
    p = AllocDosObject(DOS_STDPKT, 0); SAY("packet: linked %d, message %d\n", p->dp_Link == (struct Message *)p - 1, p->dp_Link->mn_Node.ln_Name == (char *)p); p->dp_Type = 502; p->dp_Arg1 = 7; p->dp_Arg2 = 8; SetIoErr(77); SendPkt(p, hport, &me->pr_MsgPort); e = IoErr(); { struct DosPacket *q = WaitPkt(); SAY("SendPkt: err %ld, came back %d, res %ld %ld, err %ld, port is the handler's %d\n", e, q == p, p->dp_Res1, p->dp_Res2, IoErr(), p->dp_Port == hport); } saw("SendPkt");
    me->pr_PktWait = mywait; waits = 0; SendPkt(p, hport, &me->pr_MsgPort); { struct DosPacket *q = WaitPkt(); SAY("WaitPkt with an own wait: %d called %ld\n", q == p, waits); } me->pr_PktWait = 0;
    SendPkt(p, hport, &me->pr_MsgPort); AbortPkt(hport, p); { struct DosPacket *q = WaitPkt(); SAY("AbortPkt: %d\n", q == p); } FreeDosObject(DOS_STDPKT, p);
    { static ULONG sk[2000]; UBYTE *st = (UBYTE *)sk; static struct Task t; memset(&t, 0, sizeof(t)); t.tc_Node.ln_Type = NT_TASK; t.tc_Node.ln_Name = "tsttask"; t.tc_SPLower = st; t.tc_SPUpper = st + 8000; t.tc_SPReg = st + 8000; t.tc_MemEntry.lh_Head = (struct Node *)&t.tc_MemEntry.lh_Tail; t.tc_MemEntry.lh_TailPred = (struct Node *)&t.tc_MemEntry.lh_Head; tt = FindTask(0); SetSignal(0, SIGBREAKF_CTRL_E); seen[0] = 0; AddTask(&t, plain, 0); { int i; for (i = 0; i < 100 && !tw; i++) Delay(1); } SAY("DoPkt of a task: ended %ld, %ld\n", tw, tr); Forbid(); RemTask(&t); Permit(); }
    DoPkt(hport, 9999, 0, 0, 0, 0, 0); Delay(5); (void)tp;
}

/* packets of our own come back while DoPkt() waits for its own: 3.1 stops the machine with an alert, so this is only for ours (dostest.py has it not in its list) */
static void async(void)
{
    struct TagItem g[3]; struct DosPacket *p[3], *q[3]; int i, s; LONG r;
    g[0].ti_Tag = NP_Entry; g[0].ti_Data = (ULONG)handler; g[1].ti_Tag = TAG_DONE; hport = 0; if (!CreateNewProc(g)) return; while (!hport) Delay(1);
    for (i = 0; i < 3; i++) { p[i] = AllocDosObject(DOS_STDPKT, 0); p[i]->dp_Type = 600 + i; p[i]->dp_Arg1 = i * 10; SendPkt(p[i], hport, &me->pr_MsgPort); }
    r = DoPkt(hport, 700, 70, 0, 0, 0, 0); s = (SetSignal(0, 0) & 0x100) != 0;      /* no printing before all are back: the file system calls are 3.1's */
    for (i = 0; i < 3; i++) q[i] = WaitPkt(); s = s * 10 + (GetMsg(&me->pr_MsgPort) == 0);
    SAY("DoPkt %ld, signal and nothing left %d\n", r, s); for (i = 0; i < 3; i++) SAY("then %ld: %ld\n", q[i]->dp_Type, q[i]->dp_Res1);
    for (i = 0; i < 3; i++) FreeDosObject(DOS_STDPKT, p[i]); DoPkt(hport, 9999, 0, 0, 0, 0, 0); Delay(5);
}

static void timing(void)
{
    struct DateStamp a, b, *p; int i, n; LONG t, back = 0, odd = 0; struct RootNode *r = DOSBase->dl_Root;
    p = DateStamp(&a); SAY("DateStamp gives its argument %d, root node %d\n", p == &a, r->rn_Time.ds_Days == a.ds_Days && r->rn_Time.ds_Minute == a.ds_Minute && r->rn_Time.ds_Tick - a.ds_Tick < 3);
    for (i = 0; i < 2000; i++) { DateStamp(&b); t = (b.ds_Days - a.ds_Days) * 1440 * 3000 + (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick; if (t < 0) back++; if (b.ds_Tick < 0 || b.ds_Tick > 2999 || b.ds_Minute < 0 || b.ds_Minute > 1439) odd++; a = b; } SAY("backwards %ld odd %ld\n", back, odd);
    { static int d[] = { 0, 1, 2, 10, 50, 75, 125 }; for (n = 0; n < 7; n++) { LONG sum = 0; SetIoErr(77); for (i = 0; i < 4; i++) { DateStamp(&a); Delay(d[n]); DateStamp(&b); t = (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick; sum += t; } SAY("Delay %d: about right %d, err %ld\n", d[n], d[n] < 0 ? sum < 40 : sum >= 4 * d[n] - 4 && sum <= 4 * d[n] + 12, IoErr()); } }
}

static void misc(void)
{
    BPTR in = Input(), out = Output(), x; LONG v; struct Process w = *me;
    SAY("handles %d %d\n", in == me->pr_CIS, out == me->pr_COS);
    { LONG a, b, d, e; SetSignal(0xf000, 0xf000); a = CheckSignal(0); b = CheckSignal(0x3000); d = CheckSignal(-1) & 0xf000; e = SetSignal(0, 0xf000) & 0xf000; SAY("signals %lx %lx %lx left %lx\n", a, b, d, e); }
    SetIoErr(1234567); SAY("err %ld was %ld\n", IoErr(), me->pr_Result2); v = SetIoErr(5); SAY("SetIoErr %ld\n", v);
    x = CurrentDir(0); SetIoErr(77); { BPTR y = CurrentDir(x); SAY("CurrentDir %d err %ld\n", y == 0, IoErr()); }
    v = (LONG)SetArgStr(w.pr_Arguments); SAY("SetArgStr %d\n", v == (LONG)w.pr_Arguments); SetIoErr(77); v = SetProgramDir(GetProgramDir()); SAY("SetProgramDir %d err %ld\n", v == (LONG)me->pr_HomeDir, IoErr());
    SAY("IsFileSystem"); { static char *n[] = { "SYS:", "CON:", "RAM:", "NIL:", "PAR:", "Test:", 0 }; int i; for (i = 0; n[i]; i++) SAY(" %s%ld", n[i], IsFileSystem(n[i])); } SAY("\n");
}

int main(int c, char **v)
{
    static struct { char *n; void (*f)(void); } g[] = { { "obj", obj }, { "cliname", cliname }, { "seg", seg }, { "dlist", dlist }, { "dlock", dlock }, { "clash", clash }, { "held", held }, { "clis", clis }, { "pkt", pkt }, { "time", timing }, { "async", async }, { "misc", misc }, { 0 } }; int i, k;
    me = (struct Process *)FindTask(0); printf("dos.library %d.%d\n", DOSBase->dl_lib.lib_Version, DOSBase->dl_lib.lib_Revision);
    for (k = 1; k < c; k++) for (i = 0; g[i].n; i++) if (!strcmp(v[k], g[i].n)) { SAY("== %s\n", g[i].n); g[i].f(); }
    SAY("ended\n"); return 0;
}
