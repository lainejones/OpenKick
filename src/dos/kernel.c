/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: the kernel of BCPL for the commands and handlers of 1.x. Each entry of the global vector is a stub in glue.S that comes here with its number and the
 * arguments. Numbers and arguments: Bill Kinnersley, "The BCPL Global Vector" (1988). How the functions answer: from watching the commands of 1.3 and calls from outside
 * under 3.1 (tests/bcpltrace.c, tests/bcplunit.c). BPTR to a BSTR where a text is wanted, results in d1 */
#include "dos.h"
#include <dos/filehandler.h>
#include <dos/rdargs.h>
#include <devices/timer.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/utility.h>
#define SysBase (*(struct ExecBase **)4)
static struct Process *self(void) { return (struct Process *)SysBase->ThisTask; }
static void newlist(struct List *l) { l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_Tail = 0; l->lh_TailPred = (struct Node *)&l->lh_Head; }
#define IO(x) ((struct IOStdReq *)BADDR(x))

LONG lvocall(APTR base, LONG lvo, LONG d0, LONG d1, LONG a0, LONG a1, LONG a2);        /* in glue.S */
LONG lvodos(LONG lvo, LONG d1, LONG d2, LONG d3, LONG d4, struct DosLibrary *dos);
void bcplstop(LONG code);
extern ULONG kernelseg[], kernelstubs[];
struct Process *o_bcplproc(STRPTR name, LONG pri, BPTR seg, LONG stack, BOOL packet, struct DosLibrary *DOSBase);

static UBYTE *cs(BPTR b, UBYTE *to) { UBYTE *s = BADDR(b), *d = to; WORD n = b ? *s++ : 0; while (--n >= 0) *d++ = *s++; *d = 0; return to; }
static UBYTE cap(UBYTE c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

/* the program's own vector, or the default one: all that is ours. gv[0], the size, is the caller's */
void bcplfill(ULONG *gv, struct DosLibrary *DOSBase)
{
    WORD i;
    for (i = -KERNEL_LOW; i <= KERNEL_HIGH; i++) if (i) gv[i] = (ULONG)(kernelstubs + KERNEL_LOW + i);
    gv[12] = 0; gv[92] = (ULONG)DOSBase->dl_IntuitionBase; gv[129] = (ULONG)DOSBase; gv[130] = (ULONG)SysBase;
}

/* the globals that a segment written in BCPL brings along: at its end stand the highest number and, going back, pairs of offset and number up to a 0 */
void bcplglobals(BPTR b, ULONG *gv, ULONG max, struct DosLibrary *DOSBase)
{
    ULONG *s, *q;
    for (; b; b = *(BPTR *)BADDR(b)) {
        if (BADDR(b) == (APTR)kernelseg) { bcplfill(gv, DOSBase); continue; }
        s = (ULONG *)BADDR(b) + 1;
        if (s[0] < 2 || s[0] > 0x40000) continue;
        for (q = s + s[0] - 2; q > s && q[0]; q -= 2) if (q[-1] && q[-1] <= max) gv[q[-1]] = (ULONG)s + q[0];
    }
}

#define out(c) FPutC(Output(), c)
static void number(ULONG v, LONG w, WORD base, BOOL sign, struct DosLibrary *DOSBase)          /* base 10: at least w wide; 16 and 8: the last w digits */
{
    UBYTE b[36]; WORD n = 0; BOOL neg = sign && (LONG)v < 0; struct UtilityBase *UtilityBase = (struct UtilityBase *)DOSBase->dl_UtilityBase;
    if (neg) v = -v;
    do {
        if (base == 10) { ULONG q = UDivMod32(v, 10); b[n++] = '0' + (UBYTE)(v - ((q << 3) + (q << 1))); v = q; }
        else { UBYTE d = v & (base - 1); b[n++] = d > 9 ? d + 55 : d + '0'; v >>= base == 16 ? 4 : 3; }
    } while (base == 10 ? v != 0 : n < w && n < 36);
    if (neg) b[n++] = '-';
    if (base == 10) for (; w > n; w--) out(' ');
    while (n) out(b[--n]);
}
static LONG writes(BPTR b, struct DosLibrary *DOSBase) { UBYTE *s = BADDR(b); WORD n = b ? *s : 0, i; for (i = 1; i <= n; i++) out(s[i]); return n; }
static LONG writet(BPTR b, LONG w, struct DosLibrary *DOSBase) { LONG n = writes(b, DOSBase), i; for (i = n; i < w; i++) out(' '); return n; }

static void writef(LONG *a, struct DosLibrary *DOSBase)
{
    UBYTE *s = BADDR(a[0]), *end; UBYTE c, w; LONG *p = a + 1;
    if (!a[0]) return;
    for (end = s + *s, s++; s <= end; ) {
        if ((c = *s++) != '%') { out(c); continue; }
        if (s > end) break;
        c = cap(*s++); w = 0;
        if (c == 'I' || c == 'X' || c == 'O' || c == 'T' || c == 'U') { if (s > end) break; w = cap(*s++); w = w >= 'A' ? w - 55 : w - '0'; }
        switch (c) {
        case 'S': writes(*p++, DOSBase); break;
        case 'C': out((UBYTE)*p++); break;
        case 'N': number(*p++, 0, 10, 1, DOSBase); break;
        case 'I': number(*p++, w, 10, 1, DOSBase); break;
        case 'U': number(*p++, w, 10, 0, DOSBase); break;
        case 'X': number(*p++, w, 16, 0, DOSBase); break;
        case 'O': number(*p++, w, 8, 0, DOSBase); break;
        case 'T': writet(*p++, w, DOSBase); break;
        case '$': p++; break;
        default: out(s[-1]);
        }
    }
}

/* field k of a template: is there /flag in it? */
static BOOL flag(const UBYTE *t, WORD k, UBYTE f)
{
    for (; k; t++) { if (!*t) return 0; if (*t == ',') k--; }
    for (; *t && *t != ','; t++) if (*t == '/' && cap(t[1]) == f) return 1;
    return 0;
}

/* ReadItem(), but what ends the item stays in the input */
static LONG item(UBYTE *b, LONG max, struct DosLibrary *DOSBase)
{
    BPTR in = Input(); LONG c; UBYTE *end = b + max - 1;
    *b = 0; if (max < 1) return ITEM_ERROR;
    do c = FGetC(in); while (c == ' ' || c == '\t');
    if (c == '=') return ITEM_EQUAL;
    if (c == '"') for (;;) {
        c = FGetC(in);
        if (c == '"') { *b = 0; return ITEM_QUOTED; }
        if (c == '*') { c = FGetC(in); if (c == 'n' || c == 'N') { c = '\n'; goto keep; } if (c == 'e' || c == 'E') c = 27; }
        if (c == '\n' || c == -1) { *b = 0; if (c != -1) UnGetC(in, c); return ITEM_ERROR; }
    keep:
        if (b == end) { *b = 0; return ITEM_ERROR; }
        *b++ = c;
    }
    if (c == '\n' || c == ';' || c == -1) { if (c != -1) UnGetC(in, c); return ITEM_NOTHING; }
    for (; c != ' ' && c != '\t' && c != '\n' && c != ';' && c != '=' && c != -1; c = FGetC(in)) { if (b == end) { *b = 0; return ITEM_ERROR; } *b++ = c; }
    *b = 0; if (c != -1) UnGetC(in, c); return ITEM_UNQUOTED;
}

/* The line of the current input after a template. vec gets a BSTR, TRUE or 0 for each key, and the texts behind them. Gives the first free word behind it, 0 for a mistake */
static LONG rdargs(BPTR tmpl, BPTR vec, LONG size, struct DosLibrary *DOSBase)
{
    UBYTE t[256], *s, *room; LONG *v = BADDR(vec), pos, r, c = 0, e; WORD n, i, k;
    cs(tmpl, t); for (n = 1, s = t; *s; s++) if (*s == ',') n++;
again:
    e = 0; if (n + 1 > size) { e = ERROR_BAD_TEMPLATE; goto bad; }
    for (i = 0; i < n; i++) v[i] = 0;
    for (pos = n + 1;; ) {
        if (pos >= size) {                                      /* full: fine if that was all */
            do c = FGetC(Input()); while (c == ' ' || c == '\t');
            if (c == '\n' || c == ';' || c == -1) break;
            e = ERROR_LINE_TOO_LONG; goto bad;
        }
        room = (UBYTE *)(v + pos); k = -1;
        r = item(room + 1, (size - pos) * 4 - 1, DOSBase);
        if (r == ITEM_NOTHING) { c = FGetC(Input()); break; }
        if (r < 0) { e = ERROR_LINE_TOO_LONG; goto bad; }
        if (r == ITEM_UNQUOTED) {
            if (room[1] == '?' && !room[2] && pos == n + 1) {
                if ((c = FGetC(Input())) == '\n') { writes(tmpl, DOSBase); out(':'); out(' '); Flush(Output()); goto again; }
                UnGetC(Input(), c);
            }
            if ((k = FindArg(t, room + 1)) >= 0) {
                if (flag(t, k, 'S')) { v[k] = -1; continue; }
                if ((c = FGetC(Input())) != '=') UnGetC(Input(), c);
                r = item(room + 1, (size - pos) * 4 - 1, DOSBase);
                if (r <= 0) { e = r ? ERROR_LINE_TOO_LONG : ERROR_KEY_NEEDS_ARG; goto bad; }
            }
        }
        if (k < 0) {
            for (i = 0; i < n && (v[i] || flag(t, i, 'S') || flag(t, i, 'K')); i++) ;
            if ((k = i) == n) { e = ERROR_TOO_MANY_ARGS; goto bad; }
        }
        for (i = 0; room[1 + i]; i++) ;
        room[0] = i; v[k] = MKBADDR(room); pos += (i >> 2) + 1;
        if (pos > size) { e = ERROR_LINE_TOO_LONG; goto bad; }
    }
    for (i = 0; i < n; i++) if (!v[i] && flag(t, i, 'A')) { SetIoErr(ERROR_REQUIRED_ARG_MISSING); return 0; }
    return vec + pos;
bad:
    do c = FGetC(Input()); while (c != '\n' && c != -1);
    SetIoErr(e); return 0;
}

static LONG readn(struct DosLibrary *DOSBase)
{
    LONG c, v = 0; BOOL neg = 0, any = 0; BPTR in = Input();
    do c = FGetC(in); while (c == ' ' || c == '\t');
    if (c == '-' || c == '+') { neg = c == '-'; any = 1; c = FGetC(in); }
    for (; c >= '0' && c <= '9'; c = FGetC(in)) { v = (v << 3) + (v << 1) + c - '0'; any = 1; }
    if (c != -1) UnGetC(in, c);
    SetIoErr(any ? 0 : -1); return neg ? -v : v;
}

static inline ULONG mulu(ULONG a, UWORD b) { __asm("mulu.w %1,%0" : "+d"(a) : "d"(b) : "cc"); return a; }
static LONG settime(ULONG *d)
{
    struct { struct timerequest r; struct MsgPort p; } x; UBYTE *b = (UBYTE *)&x; WORD i;
    for (i = 0; i < sizeof(x); i++) b[i] = 0;
    x.p.mp_Node.ln_Type = NT_MSGPORT; x.p.mp_SigBit = SIGB_SINGLE; x.p.mp_SigTask = SysBase->ThisTask; newlist(&x.p.mp_MsgList); x.r.tr_node.io_Message.mn_ReplyPort = &x.p;
    if (OpenDevice("timer.device", UNIT_VBLANK, (APTR)&x.r, 0)) return 0;
    { ULONG t = d[2], m = udiv(&t, TICKS_PER_SECOND), h = d[0]; x.r.tr_node.io_Command = TR_SETSYSTIME; x.r.tr_time.tv_micro = mulu(m, 20000);        /* 86400 = 21600 * 4 */
      x.r.tr_time.tv_secs = (mulu(h, 21600) << 2) + mulu(d[1], 60) + t; }
    DoIO((APTR)&x.r); CloseDevice((APTR)&x.r); return -1;
}

/* the functions of the library that have an entry of their own below 0, with the arguments that C gives them: the offset / 6 */
static const UBYTE direct[KERNEL_LOW + 1] = { [27] = 37, [26] = 36, [25] = 32, [24] = 31, [23] = 30, [21] = 29, [19] = 25, [18] = 23, [17] = 22, [16] = 21, [15] = 20, [14] = 19, [13] = 18, [12] = 17,
    [11] = 14, [10] = 13, [9] = 12, [8] = 11, [6] = 8, [3] = 7, [1] = 5 };

LONG o_kernel(LONG num, LONG *a, ULONG *gv, struct DosLibrary *DOSBase)
{
    struct Process *me = self(); UBYTE b[260], b2[260]; LONG r, i, *p = BADDR(a[0]); UBYTE *s;
#define T(x) ((x) ? -1 : 0)
    if (num < 0) {
        if ((r = direct[-num])) return lvodos(-6 * r, a[0], a[1], a[2], a[3], DOSBase);
        if (num == -20) { for (i = 0; i <= a[1]; i++) p[i] = 0; return 0; }
        if (num == -32) { s = (UBYTE *)p; r = *s; for (i = 0; i < r; i++) s[i] = s[i + 1]; s[r] = 0; return (LONG)s; }
        if (num == -31) { UBYTE *f = (UBYTE *)a[0]; s = BADDR(a[1]); for (i = 0; f[i] && i < 255; i++) s[i + 1] = f[i]; s[0] = i; return a[1]; }
        goto none;
    }
    switch (num) {
    case 2: bcplstop(a[0]);
    case 6: IO(a[0])->io_Command = a[1]; IO(a[0])->io_Data = BADDR(a[2]); IO(a[0])->io_Length = a[3]; IO(a[0])->io_Offset = a[4]; return (LONG)p;
    case 10: r = IoErr(); if (a[0]) SetIoErr(a[1]); return r;            /* what it was */
    case 14: return (LONG)&me->pr_MsgPort;
    case 15: return ((UBYTE *)p)[a[1]];
    case 16: ((UBYTE *)p)[a[1]] = a[2]; return a[2];
    case 19: a[0] = (a[0] << 2) + 4; /* as getvec, with the kind of memory */
        p = AllocVec(a[0], a[1]); goto vec;
    case 29: p = (ULONG)a[0] < 0x3fffffff ? AllocVec((a[0] << 2) + 4, MEMF_PUBLIC | MEMF_CLEAR) : 0;
    vec: if (!p) SetIoErr(ERROR_NO_FREE_STORE); return MKBADDR(p);
    case 21: case 22: {
        struct IOStdReq *q = IO(a[0]); struct MsgPort w;
        if (num == 22) { q->io_Message.mn_ReplyPort = &me->pr_MsgPort; q->io_Message.mn_Node.ln_Name = BADDR(a[1]); SendIO((APTR)q); return -1; }
        w.mp_Node.ln_Type = NT_MSGPORT; w.mp_Flags = PA_SIGNAL; w.mp_SigBit = SIGB_SINGLE; w.mp_SigTask = me; newlist(&w.mp_MsgList);
        q->io_Message.mn_ReplyPort = &w; return DoIO((APTR)q); }      /* the error, not a truth value: Install and DiskDoctor look for 0 */
    case 28: bcplglobals(a[0], gv, gv[0], DOSBase); return -1;
    case 30: r = 0; if (a[0]) { r = p[-1]; FreeVec(p); } return r;
    case 31: r = OpenDevice(cs(a[1], b), a[2], (APTR)p, a[3]); return T(!r);
    case 32: CloseDevice((APTR)p); return -1;
    case 33: { struct Process *q = o_bcplproc(cs(a[3], b), a[2], p[p[0]], a[1] << 2, 1, DOSBase); return q ? (LONG)&q->pr_MsgPort : 0; }
    case 34: bcplstop(0);
    case 35: return ParentDir(a[0]);
    case 36: Signal(((struct MsgPort *)a[0])->mp_SigTask, a[1] << 12); return 0;
    case 37: return T(SetSignal(0, a[0] << 12) & a[0] << 12);
    case 38: Alert(a[0]); return 0;
    case 39: return MKBADDR(DOSBase->dl_Root);
    case 40: return Read(Input(), (APTR)a[0], a[1]);
    case 43: return Write(Output(), (APTR)a[0], a[1]);
    case 41: case 100: return MKBADDR(WaitPkt());
    case 42: SendPkt((APTR)p, ((struct DosPacket *)p)->dp_Port, &me->pr_MsgPort); return -1;
    case 44: s = BADDR(a[1]); r = p[0]; for (i = 0; i <= r; i++) s[i] = p[i]; return r >> 2;
    case 45: { LONG *to = BADDR(a[1]); s = (UBYTE *)p; r = *s; for (i = 0; i <= r; i++) to[i] = s[i]; return r; }
    case 46: UnLoadSeg(a[0]); bcplstop(0);
    case 47: Delay(a[0]); return 0;
    case 48: { ULONG room[sizeof(struct StandardPacket) / 4 + 1]; struct StandardPacket *sp = (struct StandardPacket *)(((ULONG)room + 3) & ~3); struct MsgPort w; struct DosPacket *d = &sp->sp_Pkt;
        w.mp_Node.ln_Type = NT_MSGPORT; w.mp_Flags = PA_SIGNAL; w.mp_SigBit = SIGB_SINGLE; w.mp_SigTask = me; newlist(&w.mp_MsgList);
        sp->sp_Msg.mn_Node.ln_Name = (char *)d; sp->sp_Msg.mn_Length = sizeof(*sp); d->dp_Link = &sp->sp_Msg; d->dp_Type = a[2]; d->dp_Res1 = a[3]; d->dp_Res2 = a[4];      CopyMem(a + 5, &d->dp_Arg1, 28);           /* the Shell sees by dp_Res1 whether it is NewCLI or Run */
        SendPkt(d, (struct MsgPort *)a[1], &w); while (!GetMsg(&w)) Wait(SIGF_SINGLE);
        SetIoErr(d->dp_Res2); return d->dp_Res1; }
    case 49: ReplyPkt((APTR)p, a[1], a[2]); return -1;
    case 51: return a[0] ? CurrentDir(a[1]) : me->pr_CurrentDir;
    case 53: return writet(a[0], a[1], DOSBase);
    case 54: return FGetC(Input());
    case 55: UnGetC(Input(), -1); return -1;
    case 56: out((UBYTE)a[0]); return a[0];
    case 57: r = Read(Input(), p, a[1] << 2); return r > 0 ? r >> 2 : r;
    case 58: r = Write(Output(), p, a[1] << 2); return r > 0 ? r >> 2 : r;
    case 59: return Open(cs(a[0], b), MODE_OLDFILE);
    case 60: return Open(cs(a[0], b), MODE_NEWFILE);
    case 61: return SelectInput(a[0]);
    case 62: return SelectOutput(a[0]);
    case 63: return T(Close(Input()));
    case 64: return T(Close(Output()));
    case 65: return Input();
    case 66: return Output();
    case 67: return readn(DOSBase);
    case 68: out('\n'); return '\n';
    case 69: number(a[0], a[1], 10, 1, DOSBase); return -1;
    case 70: number(a[0], 0, 10, 1, DOSBase); return -1;
    case 71: number(a[0], a[1], 16, 0, DOSBase); return -1;
    case 72: number(a[0], a[1], 8, 0, DOSBase); return -1;
    case 73: return writes(a[0], DOSBase);
    case 74: writef(a, DOSBase); return 0;
    case 75: return (ULONG)a[0] < 256 ? cap(a[0]) : a[0];
    case 76: return (LONG)cap(a[0]) - cap(a[1]);
    case 77: { UBYTE *x = (UBYTE *)p, *y = BADDR(a[1]); UBYTE m = *x, n = *y; for (i = 1; i <= m && i <= n; i++) if ((r = cap(x[i]) - cap(y[i]))) return r; return m == n ? 0 : m < n ? -1 : 1; }
    case 78: return rdargs(a[0], a[1], a[2], DOSBase);
    case 79: s = (UBYTE *)p; r = item(s + 1, (a[1] << 2) - 1, DOSBase); for (i = 0; i < 255 && s[1 + i]; i++) ; if (!r || r == ITEM_EQUAL) i = 0; s[0] = i; return r;
    case 80: return FindArg(cs(a[0], b), cs(a[1], b2));
    case 81: return LoadSeg(cs(a[0], b));
    case 82: UnLoadSeg(a[0]); return -1;
    case 84: case 114: return -1;                               /* a place for the program's own; what the other is for did not show */
    case 85: { struct DosList *d = MakeDosEntry(cs(a[0], b), DLT_DEVICE); if (d && !AddDosEntry(d)) { FreeDosEntry(d); d = 0; SetIoErr(ERROR_OBJECT_EXISTS); } return MKBADDR(d); }
    case 86: DateStamp((APTR)p); return a[0];
    case 88: return lvocall(SysBase, a[0], a[1], a[2], a[3], a[4], a[5]);
    case 89: return me->pr_SegList;
    case 90: return T(DeleteFile(cs(a[0], b)));
    case 91: return T(Rename(cs(a[0], b), cs(a[1], b2)));
    case 93: return a[0] ? T(Close(a[0])) : 0;
    case 94: return ((UWORD *)p)[a[1]];
    case 95: ((UWORD *)p)[a[1]] = a[2]; return a[2];
    case 101: return Execute(cs(a[0], b), a[1], a[2]);
    case 102: return (LONG)DeviceProc(cs(a[0], b));
    case 103: return lvocall((APTR)a[0], a[1], a[2], a[3], a[4], a[5], 0);
    case 104: if (a[0]) { Fault(a[0], 0, b, 200); FPuts(Output(), b); out('\n'); } return -1;
    case 105: return (LONG)me->pr_ConsoleTask;
    case 106: return (LONG)me->pr_FileSystemTask;
    case 107: { UBYTE *f = BADDR(a[2]), *to = (UBYTE *)p; r = a[3]; for (i = 0; r <= f[0] && f[r] != (UBYTE)a[1]; r++) to[++i] = f[r]; to[0] = i; return r > f[0] ? 0 : r + 1; }
    case 108: case 123: return Lock(cs(a[0], b), ACCESS_READ);
    case 109: UnLock(a[0]); return 0;
    case 110: return ((LONG *)a[1])[a[0]];
    case 111: ((LONG *)a[1])[a[0]] = a[2]; return a[1] + (a[0] << 2);
    case 113: return DupLock(a[0]);
    case 115: s = BADDR(a[1]); r = *(UBYTE *)p; for (i = 0; i <= r; i++) s[i] = ((UBYTE *)p)[i]; return (LONG)p;
    case 121: return RunCommand(a[0], a[1], BADDR(a[2]), a[3]);
    case 124: { struct DosList *d = LockDosList(LDF_DEVICES | LDF_READ); d = FindDosEntry(d, cs(a[0], b), LDF_DEVICES); UnLockDosList(LDF_DEVICES | LDF_READ); return MKBADDR(d); }
    case 125: return CreateDir(cs(a[0], b));
    case 126: { LONG *q = BADDR(a[1]); for (i = 0; i < 3; i++) if (p[i] != q[i]) return p[i] < q[i] ? -1 : 1; return 0; }
    case 128: return settime((ULONG *)p);
    case 134: return me->pr_CLI;
    }
none:
    return o_noglobal(DOSBase);
}
