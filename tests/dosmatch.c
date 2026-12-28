/* SPDX-License-Identifier: MPL-2.0 */
/* dosmatch GROUP... [SEED COUNT] - record locks, notification and MatchFirst() of dos.library. Uses the file system of dosfile.c. Run by tests/dostest.py.
 * Groups: rec notify match flags bufs chain mpkt mfail mbreak links rmatch mspeed */
#define PART
#include "dosfile.c"
#include <dos/record.h>
#include <dos/notify.h>
#include <dos/dosasl.h>

/* ---- record locks ---- */
static void rec(void)
{
    BPTR f = Open("TST:one", MODE_OLDFILE), g = Open("TST:two", MODE_OLDFILE), n = Open("NIL:", MODE_OLDFILE); int i, k; char w[60]; struct RecordLock r[5];
    for (i = -1; i < 6; i++) { sprintf(w, "LockRecord mode %d", i); ASK(w, LockRecord(f, 10, 20, i, 50)); }
    ASK("LockRecord -1 0", LockRecord(f, -1, 0, 0, 0)); ASK("UnLockRecord", UnLockRecord(f, 10, 20)); ASK("LockRecord NIL:", LockRecord(n, 1, 2, 0, 3)); ASK("UnLockRecord NIL:", UnLockRecord(n, 1, 2));
    FGetC(f); ASK("after a character", LockRecord(f, 1, 2, 0, 3)); ASK("and back", UnLockRecord(f, 1, 2)); FPutC(g, 'x'); ASK("after a written one", LockRecord(g, 1, 2, 0, 3)); ASK("and back", UnLockRecord(g, 1, 2));
    for (i = 0; i < 4; i++) { r[i].rec_FH = i & 1 ? g : f; r[i].rec_Offset = 100 * i; r[i].rec_Length = i + 1; r[i].rec_Mode = i; } r[4].rec_FH = 0;
    ASK("LockRecords", LockRecords(r, 7)); ASK("UnLockRecords", UnLockRecords(r)); ASK("LockRecords, none", LockRecords(r + 4, 7)); ASK("UnLockRecords, none", UnLockRecords(r + 4));
    for (k = 1; k < 6; k++) { static LONG e[] = { 240, 241, 209 }; for (i = 0; i < 3; i++) { failing(e[i], k, 1); sprintf(w, "LockRecords, packet %d fails %ld", k, e[i]); ASK(w, LockRecords(r, 7)); fail = 0; failing(e[i], k, 1); sprintf(w, "UnLockRecords, packet %d fails %ld", k, e[i]); ASK(w, UnLockRecords(r)); fail = 0; } }
    failing(241, 3, 2); ASK("two fail", LockRecords(r, 7)); failing(241, 1, 1); ASK("LockRecord fails", LockRecord(f, 1, 2, 0, 3)); failing(209, 1, 1); ASK("LockRecord fails", LockRecord(f, 1, 2, 0, 3)); failing(242, 1, 1); ASK("UnLockRecord fails", UnLockRecord(f, 1, 2)); fail = 0;
    r[1].rec_FH = n; ASK("with NIL:", LockRecords(r, 7)); ASK("back", UnLockRecords(r)); Close(f); Close(g); Close(n);
}

/* ---- notification ---- */
static void shownr(struct NotifyRequest *n, char *name)
{
    printf("   name %s full ", (char *)n->nr_Name == name ? "same" : "changed"); if (!n->nr_FullName) printf("0"); else printf("%s '%s'", n->nr_FullName == n->nr_Name ? "same" : "own", n->nr_FullName);
    printf(" flags %lx port %d handler %s count %ld res %ld %ld %ld %ld user %lx\n", n->nr_Flags, n->nr_stuff.nr_Msg.nr_Port == &me->pr_MsgPort, !n->nr_Handler ? "0" : n->nr_Handler == port ? "mine" : "other", n->nr_MsgCount, n->nr_Reserved[0], n->nr_Reserved[1], n->nr_Reserved[2], n->nr_Reserved[3], n->nr_UserData);
}
static void nmsg(void)
{
    struct NotifyRequest n, o; struct MsgPort *mp = CreateMsgPort(); struct Message *m; int i, k; setbuf(stdout, 0); for (k = 0; k < 3; k++) { memset(&n, 0, sizeof(n)); n.nr_Name = "RAM:T/watched"; n.nr_Flags = NRF_SEND_MESSAGE | (k == 1 ? NRF_NOTIFY_INITIAL : k == 2 ? NRF_WAIT_REPLY : 0); n.nr_stuff.nr_Msg.nr_Port = mp; o = n; o.nr_Name = "RAM:T/other"; printf("start %ld %ld\n", StartNotify(&n), StartNotify(&o));
        for (i = 0; i < 3; i++) { BPTR f = Open("RAM:T/watched", MODE_NEWFILE); Write(f, "x", 1); Close(f); f = Open("RAM:T/other", MODE_NEWFILE); Write(f, "x", 1); Close(f); } Delay(5); for (i = 0, m = (struct Message *)mp->mp_MsgList.lh_Head; m->mn_Node.ln_Succ; m = (struct Message *)m->mn_Node.ln_Succ) i++; printf("%d messages, count %ld %ld\n", i, n.nr_MsgCount, o.nr_MsgCount);
        EndNotify(&n); for (i = 0, m = (struct Message *)mp->mp_MsgList.lh_Head; m->mn_Node.ln_Succ; m = (struct Message *)m->mn_Node.ln_Succ) { i++; if (((struct NotifyMessage *)m)->nm_NReq != &o) printf("one of the first\n"); } Delay(5); printf("%d messages, count %ld %ld\n", i, n.nr_MsgCount, o.nr_MsgCount); EndNotify(&o); printf("%d left, count %ld\n", mp->mp_MsgList.lh_Head->ln_Succ != 0, o.nr_MsgCount); DeleteFile("RAM:T/watched"); DeleteFile("RAM:T/other"); } DeleteMsgPort(mp);
}
static void notify(void)
{
    static char *x[] = { "TST:a/b", "TST:", "a/b", "", ":x", "/x", "//x/y", "x/", "TST:x/", "TST:x//y", "TSTVOL:q", "TSTM:x", "TSTA:x/y", "TSTA:", "TSTN:z", "NOSUCH:x", "NIL:", "NIL:x", "RAM:nothere", "RAM:T/x", "RAM:", "T:x", "CON:x", long1, 0 }; int i, k; char w[60]; struct NotifyRequest n; LONG r;
    for (i = 0; x[i]; i++) for (k = 0; k < (i ? 1 : 3); k++) {
        memset(&n, 0, sizeof(n)); n.nr_Name = x[i]; n.nr_FullName = (STRPTR)0; n.nr_UserData = 0x1234; n.nr_Flags = k == 1 ? NRF_SEND_SIGNAL | NRF_NOTIFY_INITIAL : k == 2 ? 0xffff0001 : NRF_SEND_MESSAGE; n.nr_MsgCount = 5; n.nr_stuff.nr_Msg.nr_Port = &me->pr_MsgPort; n.nr_Handler = (APTR)0;
        sprintf(w, "StartNotify %.20s", x[i]); r = ASK(w, StartNotify(&n)); shownr(&n, x[i]); if (r) { sprintf(w, "EndNotify %.20s", x[i]); ASK(w, (EndNotify(&n), 0)); shownr(&n, x[i]); }
        failing(205, 1, 1); sprintf(w, "packet 1 fails %.20s", x[i]); r = ASK(w, StartNotify(&n)); fail = 0; shownr(&n, x[i]); if (r) EndNotify(&n); }
    for (k = 2; k < 5; k++) { memset(&n, 0, sizeof(n)); n.nr_Name = "TSTA:x"; n.nr_Flags = NRF_SEND_MESSAGE; failing(209, k, 1); sprintf(w, "packet %d fails", k); r = ASK(w, StartNotify(&n)); fail = 0; shownr(&n, "x"); if (r) EndNotify(&n); }
    { ULONG m0, m1; int j; m0 = AvailMem(0); for (j = 0; j < 20; j++) { memset(&n, 0, sizeof(n)); n.nr_Name = "TST:x"; n.nr_Flags = NRF_SEND_MESSAGE; if (StartNotify(&n)) EndNotify(&n); } m1 = AvailMem(0); printf("lost %ld\n", (LONG)(m0 - m1)); }
    memset(&n, 0, sizeof(n)); n.nr_Name = "RAM:T/watched"; n.nr_Flags = NRF_SEND_SIGNAL; n.nr_stuff.nr_Signal.nr_Task = (struct Task *)me; n.nr_stuff.nr_Signal.nr_SignalNum = 20; SetSignal(0, 1L << 20); r = StartNotify(&n); { BPTR f = Open("RAM:T/watched", MODE_NEWFILE); Write(f, "x", 1); Close(f); } Delay(10); printf("signal %d\n", (SetSignal(0, 1L << 20) >> 20 & 1)); if (r) EndNotify(&n); DeleteFile("RAM:T/watched"); Delay(5); printf("signal %d\n", (SetSignal(0, 1L << 20) >> 20 & 1));
}

/* ---- MatchFirst ---- */
static struct { struct AnchorPath a; char more[300]; } an; static int mode, limit = 60, chainy;
static void mk(char *n) { BPTR f = Open(n, MODE_NEWFILE); Write(f, n, strlen(n)); Close(f); }
static void dir(char *n) { UnLock(CreateDir(n)); }
static void tree(void)
{
    static BOOL done; BPTR l; if (done) return; done = 1; dir("RAM:m"); mk("RAM:m/aa"); mk("RAM:m/ab"); mk("RAM:m/b.info"); dir("RAM:m/dir1"); mk("RAM:m/dir1/x"); mk("RAM:m/dir1/y.c"); dir("RAM:m/dir1/sub"); mk("RAM:m/dir1/sub/deep.c"); mk("RAM:m/dir1/sub/z"); dir("RAM:m/dir2"); dir("RAM:m/dir3"); mk("RAM:m/dir3/x2"); mk("RAM:m/dir3/y.c"); mk("RAM:m/Caps"); mk("RAM:m/we ird"); mk("RAM:m/qu?st"); mk("RAM:m/*star"); mk("RAM:m/dir3/(p)"); (void)l;
}
static void lockname(BPTR l) { char b[200]; if (!l) printf("0"); else if (((struct FileLock *)BADDR(l))->fl_Task == port) { ln = 0; lname(l); printf("%s", ((LONG *)BADDR(l))[5] >= 0 ? "TST lock" : "?"); } else if (NameFromLock(l, b, 200)) printf("%s", b); else printf("err %ld", IoErr()); }
static void chain(void)
{
    struct AChain *c; int n = 0; for (c = an.a.ap_Base; c && n < 12; c = c->an_Child, n++) { UBYTE *s = c->an_String; printf("     %d flags %x lock ", n, (UBYTE)c->an_Flags); lockname(c->an_Lock); printf(" '"); for (; *s; s++) printf(*s < 128 ? "%c" : "<%02x>", *s); printf("' info '%s' %ld%s%s\n", c->an_Info.fib_FileName, c->an_Info.fib_DirEntryType, c == an.a.ap_Last ? " current" : "", c->an_Child && c->an_Child->an_Parent != c ? " bad parent" : ""); }
}
static void result(LONG r, LONG e)
{
    printf("  %ld/%ld", r, e); if (!r) printf(" '%s' %ld", an.a.ap_Info.fib_FileName, an.a.ap_Info.fib_DirEntryType); printf(" flags %x found %lx", (UBYTE)an.a.ap_Flags, an.a.ap_FoundBreak); if (an.a.ap_Strlen) { an.more[299] = 0; printf(" buf '%s'", an.a.ap_Buf); }
    printf(" in "); if (r) { printf("last %d\n", an.a.ap_Last != 0); return; } if (an.a.ap_Last) lockname(an.a.ap_Last->an_Lock); else printf("no chain"); printf("\n"); if (chainy) chain();
}
static void walk(char *p, int flags, int room)
{
    LONG r, e; int n = 0, i; BPTR cd = me->pr_CurrentDir; memset(&an, 0, sizeof(an)); memset(an.a.ap_Buf, '#', 298); if (room) an.a.ap_Buf[0] = 0; an.a.ap_Flags = flags; an.a.ap_Strlen = room;
    printf("'%s' flags %x room %d mode %d\n", p, flags, room, mode); SetIoErr(77); r = MatchFirst(p, &an.a); e = IoErr();
    for (;;) { result(r, e); if (me->pr_CurrentDir != cd) printf("  current directory changed\n"); if (r && (r != ERROR_BUFFER_OVERFLOW || n > 5) || ++n > limit) break;
        if (mode && an.a.ap_Info.fib_DirEntryType > 0 && !(an.a.ap_Flags & APF_DIDDIR) && (mode < 2 || n < mode)) an.a.ap_Flags |= APF_DODIR; if (mode < 9) an.a.ap_Flags &= ~APF_DIDDIR; SetIoErr(77); r = MatchNext(&an.a); e = IoErr(); }
    if (mode == 7) { r = MatchNext(&an.a); printf("  once more"); result(r, IoErr()); }
    SetIoErr(77); MatchEnd(&an.a); printf("  end err %ld base %d last %d flags %x\n", IoErr(), an.a.ap_Base != 0, an.a.ap_Last != 0, (UBYTE)an.a.ap_Flags); for (i = 0; i < 0; i++) ; fflush(stdout);
}
static char *pat[] = { "#?", "aa", "AA", "nothere", "a#?", "RAM:m/#?", "RAM:m/#?/#?", "RAM:m/#?/y.c", "RAM:m/dir1", "RAM:m/dir1/", "RAM:m/dir1/sub/#?", "RAM:m/d#?/s#?/d#?", "RAM:m/(aa|ab)", "RAM:m/~(#?.info)", "RAM:m/we ird", "RAM:m/we#?", "RAM:m/qu'?st", "RAM:m/qu?st", "RAM:m/'*star", "RAM:m/*", "RAM:m/dir3/(p)", "RAM:m/dir3/'(p')", "", "RAM:", "RAM:m", "RAM:m/", "dir1/#?", "dir1/sub", "dir1/sub/z", "/m/a#?", "//m", ":m/a#?", ":", "/", "m#?", "dir1//a#?", "RAM:m/dir1//a#?", "NOSUCH:#?", "NOSUCH:x", "nosuch/#?", "#?/nosuch", "aa/#?", "aa/x", ".", "RAM:m/((", "RAM:m/a(", "[ab]#?", "dir1/x", "dir1/#?.c", "#?/#?.c", "#?/#?/#?", "%", "RAM:m/%aa", "NIL:", "NIL:#?", "R#?:m", "#?:", "RAM:#?/aa", "dir?/x", "dir1/x/", "aa/", "#?/", 0 };
static void match(void) { int i; BPTR l, o; tree(); o = CurrentDir(l = Lock("RAM:m", -2)); mode = 0; for (i = 0; pat[i]; i++) walk(pat[i], 0, 200); UnLock(CurrentDir(o)); }
static void flags(void)
{
    int i, k, m; BPTR l, o; static char *q[] = { "#?", "dir1", "aa", "", "RAM:m", "RAM:", "RAM:m/#?/#?", ".", "RAM:m/dir1/.", "nothere", "dir1/", 0 }; static UBYTE f[] = { 0, APF_DOWILD, APF_DODOT, APF_DODIR, APF_ITSWILD, APF_DODOT | APF_DOWILD, 0x40, 0x80, 0x10 }; tree(); o = CurrentDir(l = Lock("RAM:m", -2));
    for (i = 0; q[i]; i++) { for (m = 1; m < 4; m++) { mode = m; walk(q[i], 0, 200); } mode = 9; limit = 20; walk(q[i], 0, 200); mode = 7; walk(q[i], 0, 200); limit = 60; mode = 0; for (k = 1; k < 9; k++) if (k != 3) walk(q[i], f[k], 200); } mode = 0; UnLock(CurrentDir(o));
}
/* told to enter before there is anything: 3.1 shows a directory without a name or a kind too. Not compared, to be looked at */
static void enter(void) { BPTR l, o; int i; static char *q[] = { "#?", "dir1", "", "RAM:m", "RAM:m/#?/#?", 0 }; tree(); o = CurrentDir(l = Lock("RAM:m", -2)); for (i = 0; q[i]; i++) walk(q[i], APF_DODIR, 200); UnLock(CurrentDir(o)); }
static void bufs(void)
{
    int i, k, j; static int z[] = { 0, 1, 2, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 20 }; static char *q[] = { "RAM:m/a#?", "RAM:m/dir1", "aa", "#?", "RAM:m/#?/#?", 0 }; BPTR l, o; tree(); o = CurrentDir(l = Lock("RAM:m", -2)); limit = 12;
    for (i = 0; q[i]; i++) for (k = 0; k < 14; k++) for (mode = 0; mode < (i == 1 || i == 3 ? 2 : 1); mode++) { walk(q[i], 0, z[k]); printf("   behind"); for (j = z[k] - 1; j < z[k] + 3; j++) if (j >= 0) printf(" %02x", (UBYTE)an.a.ap_Buf[j]); printf("\n"); } limit = 60; mode = 0; UnLock(CurrentDir(o));
}
static void chaing(void)
{
    int i; static char *q[] = { "RAM:m/a#?", "RAM:m/dir1/sub/#?", "#?/#?.c", "aa", "RAM:m/#?/sub/#?", "dir1", "RAM:m/dir1", "RAM:", "", "/m/#?", "nosuch/#?", "RAM:m/a(b|a)", 0 }; BPTR l, o; tree(); o = CurrentDir(l = Lock("RAM:m", -2)); chainy = 1; limit = 8; for (i = 0; q[i]; i++) for (mode = 0; mode < 2; mode++) walk(q[i], 0, 200); chainy = 0; limit = 60; mode = 0; UnLock(CurrentDir(o));
}

/* packets: which locks are taken, and are they all given back? */
static void one1(char *what, char *p, int steps, int into)
{
    char w[80]; int n = 0; LONG r; memset(&an, 0, sizeof(an)); an.a.ap_Strlen = 200; sprintf(w, "MatchFirst %s%.30s", what, p); r = ASK(w, MatchFirst(p, &an.a));
    while (!r && n++ < steps) { printf("   '%s' '%s' flags %x\n", an.a.ap_Info.fib_FileName, an.a.ap_Buf, (UBYTE)an.a.ap_Flags); if (into && !(an.a.ap_Flags & APF_DIDDIR)) an.a.ap_Flags |= APF_DODIR; an.a.ap_Flags &= ~APF_DIDDIR; r = ASK(" MatchNext", MatchNext(&an.a)); }
    ASK(" MatchEnd", (MatchEnd(&an.a), 0));
}
static char *tq[] = { "TST:#?", "TST:a/b", "TST:a/#?", "TST:#?/#?", "TST:", "", "#?", "x", "x/#?", ":#?", "/#?", "TSTM:x", "TSTM:#?", "TSTA:x/#?", "TSTA:", "TSTVOL:#?", "NOSUCH:#?", "TST:a/#?/b", "TST:a/#?/b/#?", 0 };
static void mpkt(void) { int i; for (i = 0; tq[i]; i++) { one1("", tq[i], 7, 0); one1("into ", tq[i], 5, 1); } }
static int left(void) { char *q; int n = 0; strcpy(keep, lg); for (q = keep; *q; q++) { if (!strncmp(q, " Locate(", 8) || !strncmp(q, " CopyDir(", 9)) n++; if (!strncmp(q, " FreeLock(", 10)) n--; } return n; }
static void steps(char *what, char *p, int into, int show0)
{
    LONG r, e; int n = 0, fl = 0; begin(); nlock = 100; nth = 0; memset(&an, 0, sizeof(an)); an.a.ap_Strlen = 200; r = MatchFirst(p, &an.a); e = IoErr(); printf("%s '%s'%s:", what, p, into ? " into" : "");
    for (;;) { if (r) { printf(" %ld/%ld", r, e); if (++fl > 2) break; } else fl = 0, printf(" %s%s", an.a.ap_Buf, an.a.ap_Flags & APF_DIDDIR ? "(end)" : ""); if (++n > 9) break; if (into && !r && !(an.a.ap_Flags & APF_DIDDIR) && n < 3) an.a.ap_Flags |= APF_DODIR; an.a.ap_Flags &= ~APF_DIDDIR; r = MatchNext(&an.a); e = IoErr(); }
    MatchEnd(&an.a); r = left(); if (show0) printf(" locks left %ld", r); printf("\n"); fflush(stdout);
}
static void mfail(void)
{
    static LONG e[] = { 205, 202, 209, 212, 218, 223, 225, 103 }; static char *nm_[] = { "obj10", "obj12", "b", "TST:a", "TST:a/", "TST:", "x" }, *q[] = { "TST:#?", "TST:a/b", "TST:a/#?", "TST:#?/#?", "TST:#?/#?/#?", "x", "x/b", "TST:#?/b", "TST:#?/b/#?" }; int i, j, k, m; char w[60];
    for (i = 0; i < 9; i++) for (m = 0; m < 2; m++) { steps("fine", q[i], m, 1);
        for (j = 0; j < 8; j++) { for (k = 0; k < 7; k++) { if (j > 2 && k > 1) break; fail = e[j]; failname = nm_[k]; sprintf(w, "%ld at %s", e[j], nm_[k]); steps(w, q[i], m, 0); fail = 0; failname = 0; } for (k = 1; k < 8; k++) { if (j > 2 && k > 2) break; fail = e[j]; failtype = 24; failnth = k; sprintf(w, "%ld at ExNext %d", e[j], k); steps(w, q[i], m, 0); fail = 0; failtype = 0; failnth = 0; } } }
    for (j = 0; j < 4; j++) { static LONG y[] = { 3, 4, 1, -4 }; for (k = 0; k < 2; k++) { linktype = y[j]; memset(&an, 0, sizeof(an)); an.a.ap_Strlen = 200; an.a.ap_Flags = k ? APF_FollowHLinks : 0; ASK("type", MatchFirst("TST:#?", &an.a)); for (i = 0; i < 5; i++) { printf("   %ld: '%s' %x\n", y[j], an.a.ap_Buf, (UBYTE)an.a.ap_Flags); if (!(an.a.ap_Flags & APF_DIDDIR) && i == 1 && y[j] > 0) an.a.ap_Flags |= APF_DODIR; an.a.ap_Flags &= ~APF_DIDDIR; begin(); r_ = MatchNext(&an.a); } MatchEnd(&an.a); steps("scan", "TST:#?/#?", 0, 1); linktype = 0; } }
}
static void mbreak(void)
{
    int i, k; LONG r; static LONG bits[] = { 0, 0x1000, 0x2000, 0xf000, 0x7000 }; BPTR l, o; tree(); o = CurrentDir(l = Lock("RAM:m", -2));
    for (i = 0; i < 5; i++) for (k = 0; k < 4; k++) { memset(&an, 0, sizeof(an)); an.a.ap_Strlen = 100; an.a.ap_BreakBits = bits[i]; SetSignal(0, 0xf000); if (k == 0) SetSignal(0x3000, 0x3000); r = MatchFirst("d#?", &an.a); printf("bits %lx when %d\n", bits[i], k); result(r, IoErr()); printf("  signals %lx\n", SetSignal(0, 0) & 0xf000); if (r) { r = MatchNext(&an.a); result(r, IoErr()); }
        SetSignal(0x3000, 0x3000); if (k == 2) an.a.ap_Flags |= APF_DODIR; r = MatchNext(&an.a); result(r, IoErr()); printf("  signals %lx\n", SetSignal(0, 0) & 0xf000); if (k == 3) { SetSignal(0, 0xf000); r = MatchNext(&an.a); result(r, IoErr()); } MatchEnd(&an.a); }
    SetSignal(0, 0xf000); UnLock(CurrentDir(o));
}
static void links(void)
{
    BPTR l, o; int i; static char *q[] = { "#?", "hl#?", "hld", "hld/#?", "sld", "sld/#?", "slbad", "sl#?", "s#?/#?", "hlf", "slf", 0 }; static UBYTE f[] = { 0, 0x80 }; tree(); dir("RAM:k"); mk("RAM:k/file"); dir("RAM:k/real"); mk("RAM:k/real/in"); o = CurrentDir(l = Lock("RAM:k", -2)); l = Lock("RAM:k/real", -2); printf("%ld ", MakeLink("RAM:k/hld", l, 0)); UnLock(l); l = Lock("RAM:k/file", -2); printf("%ld ", MakeLink("RAM:k/hlf", l, 0)); UnLock(l); printf("%ld %ld %ld\n", MakeLink("RAM:k/sld", (LONG)"RAM:k/real", 1), MakeLink("RAM:k/slf", (LONG)"RAM:k/file", 1), MakeLink("RAM:k/slbad", (LONG)"RAM:k/none", 1));
    for (i = 0; q[i]; i++) { mode = 0; walk(q[i], 0, 200); mode = 1; walk(q[i], 0, 200); walk(q[i], f[1], 200); } mode = 0; UnLock(CurrentDir(o));
}
/* random patterns, random walks; what is left locked shows when the drawer is deleted */
static void rmatch(void)
{
    static char *bit[] = { "#?", "a", "b", "dir1", "dir", "?", "x", "y.c", "sub", "/", "/", "/", "RAM:m/", "RAM:", ":", "(a|d)", "~(a#?)", "[a-d]", "'", "%", ".c", "#a", "m", "m/", "aa", "dir3" }; BPTR l, o; int i, k, n, bad = 0; char p[100]; LONG m0; tree(); o = CurrentDir(l = Lock("RAM:m", -2)); limit = 25;
    m0 = AvailMem(0); for (i = 0; i < count; i++) { p[0] = 0; n = rnd(5) + 1; if (!rnd(4)) strcat(p, "RAM:m/"); for (k = 0; k < n; k++) strcat(p, bit[rnd(26)]); if (strstr(p, "/:") || strstr(p, "/%")) { i--; continue; } mode = rnd(3); walk(p, rnd(5) ? 0 : rnd(256) & 0xb1, rnd(6) ? 200 : rnd(20)); } printf("lost more than 3000: %d\n", m0 - (LONG)AvailMem(0) > 3000); (void)bad; UnLock(CurrentDir(o)); }
static void mspeed(void)
{
    int i, t; struct DateStamp a, b; static char *q[] = { "RAM:s/#?", "RAM:s/~(#?.info)", "RAM:s/f10", "RAM:s/#?7" }; dir("RAM:s"); for (i = 0; i < 100; i++) { char n[20]; sprintf(n, "RAM:s/f%d%s", i, i & 1 ? ".info" : ""); mk(n); }
    for (t = 0; t < 4; t++) { LONG n = 0; DateStamp(&a); do { LONG r; memset(&an, 0, sizeof(an)); an.a.ap_Strlen = 200; r = MatchFirst(q[t], &an.a); while (!r) { r = MatchNext(&an.a); } MatchEnd(&an.a); n++; DateStamp(&b); } while ((b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick < 200); printf("%-20s %ld walks in 4 seconds\n", q[t], n); }
}

int main(int c, char **v)
{
    static struct { char *n; void (*f)(void); } g[] = { { "rec", rec }, { "notify", notify }, { "nmsg", nmsg }, { "match", match }, { "flags", flags }, { "enter", enter }, { "bufs", bufs }, { "chain", chaing }, { "mpkt", mpkt }, { "mfail", mfail }, { "mbreak", mbreak }, { "links", links }, { "rmatch", rmatch }, { "mspeed", mspeed }, { 0 } }; int i, k; BPTR cd;
    if (c > 2 && atoi(v[c - 1])) { seed = atoi(v[c - 2]); count = atoi(v[c - 1]); c -= 2; } cd = setup();
    for (k = 1; k < c; k++) for (i = 0; g[i].n; i++) if (!strcmp(v[k], g[i].n)) { printf("== %s\n", g[i].n); g[i].f(); }
    printf("ended\n"); fflush(stdout); CurrentDir(cd); Wait(SIGBREAKF_CTRL_C); return 0;
}
