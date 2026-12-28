/* SPDX-License-Identifier: MPL-2.0 */
/* utilcmp MODULE [ROUNDS] - the same calls to the utility.library of the running
   Kickstart (A) and to the one in MODULE (B, not added to the system), results
   compared. Every test leaves a trace of numbers; the two traces must be equal.
   Also: which scratch registers A never changes and B does, and the speed. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/libraries.h>
#include <exec/ports.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <devices/timer.h>
#include <utility/date.h>
#include <utility/name.h>
#include <utility/pack.h>
#include <utility/tagitem.h>
#include <utility/hooks.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void call(APTR base, LONG lvo, ULONG *r);
ULONG hookfn();

struct Device *TimerBase;

#define MAXT 20000
static ULONG trace[2][MAXT];
static int ntrace, side;
static struct Library *lib[2];
static ULONG seed;
static int fails, tests;

static void emit(ULONG v)
{
    if (ntrace < MAXT)
        trace[side][ntrace] = v;
    ntrace++;
}

static ULONG rnd(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

/* scratch registers that changed, per vector and side; other registers must never change */
static UBYTE changed[2][50];
static char broke[2][50];

/* d0 d1 a0 a1 a2 -> d0; d1 in lastd1 */
static ULONG lastd1;
static ULONG go(int lvo, ULONG d0, ULONG d1, APTR a0, APTR a1, APTR a2)
{
    ULONG r[16];
    int i, k = lvo / 6;

    r[0] = d0;
    r[1] = d1;
    for (i = 2; i < 8; i++)
        r[i] = 0xDADA0000 + i;
    r[8] = (ULONG)a0;
    r[9] = (ULONG)a1;
    r[10] = (ULONG)a2;
    for (i = 11; i < 14; i++)
        r[i] = 0xAAAA0000 + i;
    call(lib[side], -lvo, r);
    for (i = 2; i < 8; i++)
        if (r[i] != 0xDADA0000 + i)
            broke[side][k] = 1;
    for (i = 11; i < 14; i++)
        if (r[i] != 0xAAAA0000 + i)
            broke[side][k] = 1;
    if (r[10] != (ULONG)a2 || r[14] != (ULONG)lib[side] || r[15])
        broke[side][k] = 1;
    if (r[1] != d1)
        changed[side][k] |= 1;
    if (r[8] != (ULONG)a0)
        changed[side][k] |= 2;
    if (r[9] != (ULONG)a1)
        changed[side][k] |= 4;
    lastd1 = r[1];
    return r[0];
}

#define FindTagItem_ 30
#define GetTagData_ 36
#define PackBoolTags_ 42
#define NextTagItem_ 48
#define FilterTagChanges_ 54
#define MapTags_ 60
#define AllocateTagItems_ 66
#define CloneTagItems_ 72
#define FreeTagItems_ 78
#define RefreshTagItemClones_ 84
#define TagInArray_ 90
#define FilterTagItems_ 96
#define CallHookPkt_ 102
#define Amiga2Date_ 120
#define Date2Amiga_ 126
#define CheckDate_ 132
#define SMult32_ 138
#define UMult32_ 144
#define SDivMod32_ 150
#define UDivMod32_ 156
#define Stricmp_ 162
#define Strnicmp_ 168
#define ToUpper_ 174
#define ToLower_ 180
#define ApplyTagChanges_ 186
#define SMult64_ 198
#define UMult64_ 204
#define PackStructureTags_ 210
#define UnpackStructureTags_ 216
#define AddNamedObject_ 222
#define AllocNamedObjectA_ 228
#define AttemptRemNamedObject_ 234
#define FindNamedObject_ 240
#define FreeNamedObject_ 246
#define NamedObjectName_ 252
#define ReleaseNamedObject_ 258
#define RemNamedObject_ 264
#define GetUniqueID_ 270

static const char *names[50] = {
    0, 0, 0, 0, 0, "FindTagItem", "GetTagData", "PackBoolTags", "NextTagItem", "FilterTagChanges", "MapTags",
    "AllocateTagItems", "CloneTagItems", "FreeTagItems", "RefreshTagItemClones", "TagInArray", "FilterTagItems",
    "CallHookPkt", 0, 0, "Amiga2Date", "Date2Amiga", "CheckDate", "SMult32", "UMult32", "SDivMod32", "UDivMod32",
    "Stricmp", "Strnicmp", "ToUpper", "ToLower", "ApplyTagChanges", 0, "SMult64", "UMult64", "PackStructureTags",
    "UnpackStructureTags", "AddNamedObject", "AllocNamedObjectA", "AttemptRemNamedObject", "FindNamedObject",
    "FreeNamedObject", "NamedObjectName", "ReleaseNamedObject", "RemNamedObject", "GetUniqueID" };

/* ---- random tag lists: three chained arrays with every control tag */

#define N 12
static struct TagItem L[2][3][N + 4];

static ULONG rtag(void)
{
    return TAG_USER + rnd() % 10;
}

static void mklist(int w)
{
    int a, i;

    memset(L[w], 0, sizeof(L[w]));
    for (a = 0; a < 3; a++) {
        int n = rnd() % N;
        for (i = 0; i < n; i++) {
            ULONG k = rnd() % 16;
            struct TagItem *t = &L[w][a][i];
            t->ti_Data = rnd() % 4;
            if (k == 0)
                t->ti_Tag = TAG_IGNORE;
            else if (k == 1) {
                t->ti_Tag = TAG_SKIP;
                t->ti_Data = rnd() % 3;             /* may skip the end: more zeroes follow */
            } else
                t->ti_Tag = rtag();
        }
        L[w][a][n].ti_Tag = TAG_DONE;
        if (a < 2 && rnd() % 3) {
            L[w][a][n].ti_Tag = TAG_MORE;
            L[w][a][n].ti_Data = rnd() % 8 ? (ULONG)L[w][a + 1] : 0;
        }
    }
}

static struct TagItem *lst(int w)
{
    return rnd() % 16 ? L[w][0] : NULL;
}

static ULONG rel(ULONG p)
{
    return p >= (ULONG)L && p <= (ULONG)L + sizeof(L) ? p - (ULONG)L + 1 : p;
}

static void dump(void)
{
    ULONG *p = (ULONG *)L, i;

    for (i = 0; i < sizeof(L) / 4; i++)
        emit(rel(p[i]));
}

static void t_find(void)
{
    ULONG t = rnd() % 8 ? rtag() : rnd() % 4;

    mklist(0);
    emit(rel(go(FindTagItem_, t, 77, lst(0), 0, 0)));
    emit(go(GetTagData_, t, 0x12345678, lst(0), 0, 0));
}

static void t_next(void)
{
    struct TagItem *s;
    ULONG r;
    int i;

    mklist(0);
    s = lst(0);
    for (i = 0; i < 40; i++) {
        r = go(NextTagItem_, 5, 6, &s, 0, 0);
        emit(rel(r));
        emit(rel((ULONG)s));
        if (!r)
            break;
    }
}

static void t_packbool(void)
{
    mklist(0);
    mklist(1);
    emit(go(PackBoolTags_, rnd(), 1, lst(0), lst(1), 0));
}

static void t_filterchanges(void)
{
    mklist(0);
    mklist(1);
    emit(go(FilterTagChanges_, rnd() % 2, 1, lst(0), lst(1), 0) * 0);
    dump();
}

static void t_apply(void)
{
    mklist(0);
    mklist(1);
    go(ApplyTagChanges_, 3, 1, lst(0), lst(1), 0);
    dump();
}

static void t_map(void)
{
    int i;

    mklist(0);
    mklist(1);
    for (i = 0; i < N; i++)
        if (L[1][0][i].ti_Tag >= TAG_USER && rnd() % 2)
            L[1][0][i].ti_Data = rtag();
    go(MapTags_, rnd() % 2, 1, lst(0), lst(1), 0);
    dump();
}

static void t_filteritems(void)
{
    Tag a[6];
    int i, n = rnd() % 6;

    mklist(0);
    for (i = 0; i < n; i++)
        a[i] = rtag();
    a[n] = 0;
    emit(go(FilterTagItems_, rnd() % 2, 1, lst(0), a, 0));
    dump();
    emit(go(TagInArray_, rnd() % 6 ? rtag() : rnd() % 3, 1, a, 0, 0));
}

static void t_clone(void)
{
    struct TagItem *c, *p;
    ULONG n;

    mklist(0);
    p = lst(0);
    c = (struct TagItem *)go(CloneTagItems_, 9, 9, p, 0, 0);
    emit(c != 0);
    if (c) {
        for (n = 0; n < 100 && c[n].ti_Tag; n++) {
            emit(c[n].ti_Tag);
            emit(c[n].ti_Data);
        }
        emit(n);
        for (n = 0; c[n].ti_Tag; n++)
            c[n].ti_Tag = TAG_IGNORE;
        go(RefreshTagItemClones_, 1, 1, c, p, 0);
        for (n = 0; n < 100 && c[n].ti_Tag; n++) {
            emit(c[n].ti_Tag);
            emit(c[n].ti_Data);
        }
        go(FreeTagItems_, 1, 1, c, 0, 0);
    }
}

static void t_alloc(void)
{
    ULONG n = rnd() % 20, i;
    struct TagItem *p = (struct TagItem *)go(AllocateTagItems_, n, 1, 0, 0, 0);

    emit(n);
    emit(p != 0);
    if (p) {
        for (i = 0; i < n; i++)             /* cleared? */
            emit(p[i].ti_Tag | p[i].ti_Data);
        go(FreeTagItems_, 1, 1, p, 0, 0);
    }
    go(FreeTagItems_, 1, 1, 0, 0, 0);
}

static void t_hook(void)
{
    struct Hook h;

    memset(&h, 0, sizeof(h));
    h.h_Entry = (APTR)hookfn;
    emit(go(CallHookPkt_, 1, 2, &h, (APTR)rnd(), (APTR)rnd()));
}

/* ---- maths */

static ULONG num(void)
{
    static const ULONG edge[] = { 0, 1, 2, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x10001, 0x7FFFFFFF, 0x80000000,
                                  0x80000001, 0xFFFF0000, 0xFFFF8000, 0xFFFFFFFE, 0xFFFFFFFF };
    ULONG k = rnd() % 4;

    return k == 0 ? edge[rnd() % 15] : k == 1 ? rnd() : k == 2 ? rnd() >> (rnd() % 32) : -(rnd() >> (rnd() % 32));
}

static void t_mul(void)
{
    ULONG a = num(), b = num();

    emit(a);
    emit(b);
    emit(go(SMult32_, a, b, 0, 0, 0));
    emit(go(UMult32_, a, b, 0, 0, 0));
    emit(go(SMult64_, a, b, 0, 0, 0));
    emit(lastd1);
    emit(go(UMult64_, a, b, 0, 0, 0));
    emit(lastd1);
}

static void t_div(void)
{
    ULONG a = num(), b = num();

    if (!b)
        b = 3;
    emit(a);
    emit(b);
    emit(go(UDivMod32_, a, b, 0, 0, 0));
    emit(lastd1);
    if (a == 0x80000000 && b == 0xFFFFFFFF)     /* no right answer: see t_divover */
        return;
    emit(go(SDivMod32_, a, b, 0, 0, 0));
    emit(lastd1);
}

static void t_divover(void)
{
    emit(go(SDivMod32_, 0x80000000, 0xFFFFFFFF, 0, 0, 0));
    emit(lastd1);
}

/* ---- strings */

static void t_case(void)               /* every character, then with rubbish above it */
{
    static ULONG next[2];
    ULONG c = next[side]++;

    if (c > 255)
        c = rnd();

    emit(c);
    emit(go(ToUpper_, c, 1, 0, 0, 0));
    emit(go(ToLower_, c, 1, 0, 0, 0));
}

static LONG sign(LONG v)
{
    return v < 0 ? -1 : v > 0;
}

static void t_str(void)
{
    static char a[12], b[12];
    static const char set[] = "aAbBzZ[]_`@{\xe0\xc0\xf7\xd7\xdf\xff\xfe\xde\x80 1";
    int i, n = rnd() % 8, wide = rnd() % 2;

    for (i = 0; i < n; i++) {
        a[i] = wide ? rnd() : set[rnd() % (sizeof(set) - 1)];
        b[i] = rnd() % 4 ? a[i] ^ (rnd() % 2 ? 0x20 : 0) : set[rnd() % (sizeof(set) - 1)];
    }
    a[n] = b[n] = 0;
    if (rnd() % 4 == 0)
        a[rnd() % (n + 1)] = 0;
    for (i = 0; i < 12; i += 4) {
        emit(*(ULONG *)(a + i));
        emit(*(ULONG *)(b + i));
    }
    emit(sign(go(Stricmp_, 1, 1, a, b, 0)));
    emit(sign(go(Strnicmp_, rnd() % 10, 1, a, b, 0)));
}

/* the value itself, not only its sign */
static void t_strvalue(void)
{
    char a[2], b[2];

    a[1] = b[1] = 0;
    a[0] = rnd();
    b[0] = rnd();
    emit((UBYTE)a[0] << 8 | (UBYTE)b[0]);
    emit(go(Stricmp_, 1, 1, a, b, 0));
    emit(go(Strnicmp_, 1, 1, a, b, 0));
}

/* ---- dates */

static void putdate(struct ClockData *c)
{
    emit(c->year << 16 | c->month << 8 | c->mday);
    emit(c->hour << 24 | c->min << 16 | c->sec << 8 | c->wday);
}

static void t_date(void)
{
    struct ClockData c;
    ULONG s = rnd() % 4 ? rnd() : (rnd() % 49710) * 86400 - rnd() % 2;

    emit(s);
    memset(&c, 0, sizeof(c));
    go(Amiga2Date_, s, 1, &c, 0, 0);
    putdate(&c);
    emit(go(Date2Amiga_, 1, 1, &c, 0, 0));
    emit(go(CheckDate_, 1, 1, &c, 0, 0));
}

static void t_check(void)
{
    struct ClockData c;

    c.year = 1978 + rnd() % 140;
    c.month = rnd() % 14;
    c.mday = rnd() % 4 ? 1 + rnd() % 28 : rnd() % 33;
    c.hour = rnd() % 25;
    c.min = rnd() % 8 ? rnd() % 60 : 60;
    c.sec = rnd() % 8 ? rnd() % 60 : 60;
    c.wday = rnd() % 9;
    if (rnd() % 20 == 0)
        c.year = 1970 + rnd() % 8;
    putdate(&c);
    emit(go(CheckDate_, 1, 1, &c, 0, 0));
}

/* ---- structures */

struct S { BYTE b; UBYTE ub; WORD w; UWORD uw; LONG l; ULONG flags; UBYTE bits, pad; };
#define T0 (TAG_USER + 0)
#define T1 (TAG_USER + 5)
static const ULONG table[] = {
    PACK_STARTTABLE(T0),
    PACK_ENTRY(T0, T0 + 0, S, b, PKCTRL_BYTE | PKCTRL_PACKUNPACK),
    PACK_ENTRY(T0, T0 + 1, S, ub, PKCTRL_UBYTE | PKCTRL_PACKUNPACK),
    PACK_ENTRY(T0, T0 + 2, S, w, PKCTRL_WORD | PKCTRL_PACKONLY),
    PACK_ENTRY(T0, T0 + 3, S, uw, PKCTRL_UWORD | PKCTRL_UNPACKONLY),
    PACK_ENTRY(T0, T0 + 4, S, w, PKCTRL_WORD | PKCTRL_UNPACKONLY),
    PACK_NEWOFFSET(T1),
    PACK_ENTRY(T1, T1 + 0, S, l, PKCTRL_LONG | PKCTRL_PACKUNPACK),
    PACK_LONGBIT(T1, T1 + 1, S, flags, PKCTRL_BIT | PKCTRL_PACKUNPACK, 0x00020000),
    PACK_LONGBIT(T1, T1 + 2, S, flags, PKCTRL_FLIPBIT | PKCTRL_PACKUNPACK, 0x00000100),
    PACK_BYTEBIT(T1, T1 + 3, S, bits, PKCTRL_BIT | PKCTRL_PACKUNPACK | PSTF_EXISTS, 0x10),
    PACK_BYTEBIT(T1, T1 + 4, S, bits, PKCTRL_FLIPBIT | PKCTRL_PACKUNPACK | PSTF_EXISTS, 0x02),
    PACK_ENDTABLE
};

static void t_pack(void)
{
    struct S s;
    ULONG i, *p = (ULONG *)&s, out[N];
    struct TagItem *l;

    mklist(0);
    l = lst(0);
    for (i = 0; i < sizeof(s) / 4; i++)
        p[i] = rnd();
    for (i = 0; i < N; i++)
        if (L[0][0][i].ti_Tag >= TAG_USER && rnd() % 2)
            L[0][0][i].ti_Data = rnd();
    emit(go(PackStructureTags_, 1, 1, &s, (APTR)table, l));
    for (i = 0; i < sizeof(s) / 4; i++)
        emit(p[i]);
    memset(L[0], 0, sizeof(L[0]));
    for (i = 0; i < N - 1; i++) {
        L[0][0][i].ti_Tag = rtag();
        L[0][0][i].ti_Data = (ULONG)&out[i];
        out[i] = 0x55555555;
    }
    emit(go(UnpackStructureTags_, 1, 1, &s, (APTR)table, L[0][0]));
    for (i = 0; i < N - 1; i++)
        emit(out[i]);
}

/* ---- named objects */

static APTR obj(const char *name, ULONG ns, ULONG flags, LONG pri, ULONG user)
{
    struct TagItem t[5];

    t[0].ti_Tag = ANO_NameSpace; t[0].ti_Data = ns;
    t[1].ti_Tag = ANO_Flags; t[1].ti_Data = flags;
    t[2].ti_Tag = ANO_Priority; t[2].ti_Data = pri;
    t[3].ti_Tag = ANO_UserSpace; t[3].ti_Data = user;
    t[4].ti_Tag = TAG_DONE;
    return (APTR)go(AllocNamedObjectA_, 1, 1, (APTR)name, t, 0);
}

static void t_objects(void)
{
    APTR o[6], sp, f, m2;
    const char *n[6] = { "Okick.one", "okick.TWO", "OKICK.one", "zz", "aa", "okick.two" };
    struct Message m, mm;
    struct MsgPort *port = CreateMsgPort();
    ULONG flags = rnd() % 4, i;

    emit(go(AllocNamedObjectA_, 1, 1, 0, 0, 0));
    f = (APTR)go(AllocNamedObjectA_, 1, 1, "plain", 0, 0);
    emit(f != 0);
    emit(((struct NamedObject *)f)->no_Object != 0);
    emit(strcmp((char *)go(NamedObjectName_, 1, 1, f, 0, 0), "plain"));
    emit(go(NamedObjectName_, 1, 1, 0, 0, 0));
    emit(go(AddNamedObject_, 1, 1, 0, 0, 0));
    emit(go(AddNamedObject_, 1, 1, f, f, 0));               /* f has no name space */
    emit(go(FindNamedObject_, 1, 1, 0, "no such thing", 0));
    go(FreeNamedObject_, 1, 1, f, 0, 0);

    sp = obj("okick.space", TRUE, flags, 0, 0);
    emit(flags);
    /* the root name space. Not with sp: in 3.1 a name space that is added to
       another one shows the contents of that one from then on (see t_nested) */
    m2 = obj("okick.root", FALSE, 0, 0, 0);
    emit(go(AddNamedObject_, 1, 1, 0, m2, 0));
    f = (APTR)go(FindNamedObject_, 1, 1, 0, "OKICK.Root", 0);
    emit(f != 0);
    go(ReleaseNamedObject_, 1, 1, f, 0, 0);
    emit(go(AttemptRemNamedObject_, 1, 1, m2, 0, 0));
    emit(go(FindNamedObject_, 1, 1, 0, "okick.root", 0));
    go(FreeNamedObject_, 1, 1, m2, 0, 0);
    for (i = 0; i < 6; i++) {
        o[i] = obj(n[i], FALSE, 0, (LONG)(rnd() % 3) - 1, rnd() % 9);
        emit(((struct NamedObject *)o[i])->no_Object != 0);
        emit((ULONG)((struct NamedObject *)o[i])->no_Object & 3);
        emit(go(AddNamedObject_, 1, 1, sp, o[i], 0));
    }
    /* everything in order; then by name */
    for (f = 0, i = 0; i < 10; i++) {
        APTR g = (APTR)go(FindNamedObject_, 1, 1, sp, 0, f);
        int k;
        for (k = 0; k < 6 && o[k] != g; k++)
            ;
        emit(g ? k : 99);
        if (f)
            go(ReleaseNamedObject_, 1, 1, f, 0, 0);
        f = g;
        if (!f)
            break;
    }
    for (i = 0; i < 6; i++) {
        int k;
        f = (APTR)go(FindNamedObject_, 1, 1, sp, (APTR)n[i], 0);
        for (k = 0; k < 6 && o[k] != f; k++)
            ;
        emit(k);
        go(ReleaseNamedObject_, 1, 1, f, 0, 0);
    }
    go(ReleaseNamedObject_, 1, 1, 0, 0, 0);

    /* o[3]: the two ways to remove, with and without somebody holding on to it */
    memset(&m, 0, sizeof(m));
    m.mn_ReplyPort = port;
    m.mn_Length = sizeof(m);
    m.mn_Node.ln_Name = (char *)77;
    mm = m;
    emit(go(FindNamedObject_, 1, 1, sp, "ZZ", 0) == (ULONG)o[3] ? 1 : 2);   /* +1 use */
    if (rnd() % 2) {
        emit(go(FindNamedObject_, 1, 1, sp, "zz", 0) != 0);                 /* +2 */
        emit(go(AttemptRemNamedObject_, 1, 1, o[3], 0, 0));
        go(RemNamedObject_, 1, 1, o[3], &m, 0);
        emit(GetMsg(port) != 0);
        f = (APTR)go(FindNamedObject_, 1, 1, sp, "zz", 0);
        emit(f != 0);
        if (f)
            go(ReleaseNamedObject_, 1, 1, f, 0, 0);
        emit(go(AttemptRemNamedObject_, 1, 1, o[3], 0, 0));
        for (i = 0; i < 4; i++) {
            go(ReleaseNamedObject_, 1, 1, o[3], 0, 0);
            if (GetMsg(port))
                break;
        }
        emit(i);
        emit(m.mn_Node.ln_Name == (char *)o[3] ? 1 : m.mn_Node.ln_Name == NULL ? 2 : 3);
    } else {
        for (i = 0; i < 4; i++) {
            if (go(AttemptRemNamedObject_, 1, 1, o[3], 0, 0))
                break;
            go(ReleaseNamedObject_, 1, 1, o[3], 0, 0);
        }
        emit(i);
    }
    emit(go(FindNamedObject_, 1, 1, sp, "zz", 0));
    /* a second request while the first waits */
    f = (APTR)go(FindNamedObject_, 1, 1, sp, "AA", 0);
    emit(f != 0);
    if (f) {
        m2 = (APTR)go(FindNamedObject_, 1, 1, sp, "aa", 0);
        emit(f == m2);
        m.mn_Node.ln_Name = mm.mn_Node.ln_Name = (char *)77;
        go(RemNamedObject_, 1, 1, f, &m, 0);
        go(RemNamedObject_, 1, 1, f, &mm, 0);
        for (i = 0; i < 6; i++) {
            struct Message *g;
            int back = 0;
            while ((g = GetMsg(port))) {
                back |= g == &m;
                emit(i << 8 | (g == &m) << 4 | (g->mn_Node.ln_Name == (char *)f ? 1 : g->mn_Node.ln_Name ? 3 : 2));
            }
            if (back)
                break;
            go(ReleaseNamedObject_, 1, 1, f, 0, 0);
        }
        emit(i);
    }
    /* the rest is left in place: a few hundred bytes per round */
    DeleteMsgPort(port);
}

/* a name space inside another: must keep its own contents. 3.1 gets this wrong. */
static int nested(int which)
{
    APTR a, b, x, y;
    int ok;

    side = which;
    a = obj("outer", TRUE, 0, 0, 0);
    b = obj("inner", TRUE, 0, 0, 0);
    x = obj("x", FALSE, 0, 0, 0);
    go(AddNamedObject_, 1, 1, b, x, 0);
    go(AddNamedObject_, 1, 1, a, b, 0);
    y = (APTR)go(FindNamedObject_, 1, 1, a, "x", 0);
    ok = !y && (APTR)go(FindNamedObject_, 1, 1, a, "inner", 0) == b
        && (APTR)go(FindNamedObject_, 1, 1, b, "x", 0) == x;
    return ok;
}

static void t_id(void)
{
    ULONG a = go(GetUniqueID_, 1, 1, 0, 0, 0);

    emit(go(GetUniqueID_, 1, 1, 0, 0, 0) - a);
}

/* ---- running them */

static void test(const char *name, void (*fn)(void), int rounds)
{
    int i, k, bad = 0, first = 1;
    ULONG s0 = 0x1234567;

    for (i = 0; i < rounds; i++) {
        int n[2];
        for (side = 0; side < 2; side++) {
            seed = s0 + i * 7919;
            for (k = 0; k < 3; k++)
                rnd();
            ntrace = 0;
            fn();
            n[side] = ntrace;
        }
        for (k = 0; k < n[0] && k < n[1] && trace[0][k] == trace[1][k]; k++)
            ;
        if (n[0] != n[1] || k < n[0]) {
            bad++;
            if (first) {
                int j;
                printf("  %s round %d: value %d differs (A has %d, B %d)\n", name, i, k, n[0], n[1]);
                for (j = k > 6 ? k - 6 : 0; j < k + 14 && j < (n[0] > n[1] ? n[0] : n[1]); j++)
                    printf("    %3d  A %08lx  B %08lx%s\n", j, (unsigned long)(j < n[0] ? trace[0][j] : 0),
                           (unsigned long)(j < n[1] ? trace[1][j] : 0),
                           j >= n[0] || j >= n[1] || trace[0][j] != trace[1][j] ? "  <--" : "");
                first = 0;
            }
        }
    }
    printf("%-14s %5d rounds, %d different\n", name, rounds, bad);
    fflush(stdout);
    if (fn == t_divover)                    /* no right answer: for information */
        return;
    tests++;
    fails += bad != 0;
}

static ULONG ticks(void)
{
    struct EClockVal e;

    ReadEClock(&e);
    return e.ev_lo;
}

static void speed(const char *name, int lvo, ULONG d0, ULONG d1, APTR a0, APTR a1)
{
    ULONG t[2], r[16];
    int i, pass;

    for (side = 0; side < 2; side++) {
        t[side] = ~0;
        for (pass = 0; pass < 3; pass++) {
            ULONG s = ticks();
            for (i = 0; i < 300; i++) {
                r[0] = d0; r[1] = d1; r[8] = (ULONG)a0; r[9] = (ULONG)a1; r[13] = 0;
                call(lib[side], -lvo, r);
            }
            s = ticks() - s;
            if (s < t[side])
                t[side] = s;
        }
    }
    printf("speed %-14s A %6lu  B %6lu  (%lu%%)\n", name, (unsigned long)t[0], (unsigned long)t[1],
           (unsigned long)(t[1] * 100 / (t[0] ? t[0] : 1)));
}

static struct Library *load(const char *file)
{
    BPTR seg = LoadSeg((STRPTR)file), s;

    for (s = seg; s; s = *(BPTR *)BADDR(s)) {
        UWORD *p = (UWORD *)BADDR(s) + 2, *end = (UWORD *)((UBYTE *)BADDR(s) + ((ULONG *)BADDR(s))[-1] - 8);
        for (; p < end; p++)
            if (*p == 0x4AFC && *(ULONG *)(p + 1) == (ULONG)p) {
                ULONG *t = (ULONG *)((struct Resident *)p)->rt_Init;
                return MakeLibrary((APTR)t[1], (APTR)t[2], (APTR)t[3], t[0], seg);
            }
    }
    return NULL;
}

int main(int argc, char **argv)
{
    int n = argc > 2 ? atoi(argv[2]) : 1000, i;
    struct timerequest tr;
    static struct ClockData cd = { 1, 2, 3, 24, 12, 2026, 0 };
    static struct TagItem tl[12];
    static struct TagItem *state;

    if (argc < 2 || !(lib[1] = load(argv[1])) || !(lib[0] = OpenLibrary("utility.library", 37))) {
        printf("usage: utilcmp MODULE [ROUNDS]\n");
        return 20;
    }
    memset(&tr, 0, sizeof(tr));
    if (OpenDevice("timer.device", UNIT_ECLOCK, (struct IORequest *)&tr, 0))
        return 20;
    TimerBase = tr.tr_node.io_Device;
    printf("A: %s\nB: %s\n", (char *)lib[0]->lib_IdString, (char *)lib[1]->lib_IdString);

    test("find", t_find, n);
    test("next", t_next, n);
    test("packbool", t_packbool, n);
    test("filterchanges", t_filterchanges, n / 4);
    test("applychanges", t_apply, n / 4);
    test("map", t_map, n / 4);
    test("filteritems", t_filteritems, n / 4);
    test("clone", t_clone, n / 2);
    test("allocate", t_alloc, 100);
    test("hook", t_hook, 50);
    test("multiply", t_mul, n * 2);
    test("divide", t_div, n * 2);
    test("divide-over", t_divover, 1);
    test("case", t_case, 256 + n);
    test("strings", t_str, n * 3);
    test("string-value", t_strvalue, n);
    test("date", t_date, n);
    test("checkdate", t_check, n * 2);
    test("structures", t_pack, n / 2);
    if (lib[0]->lib_Version >= 39)
        test("objects", t_objects, 40);
    if (lib[0]->lib_Version >= 39) {
        i = nested(1);
        printf("nested name spaces: A %s, B %s\n", nested(0) ? "right" : "wrong (known 3.1 bug)", i ? "right" : "WRONG");
        tests++;
        fails += !i;
    }
    test("uniqueid", t_id, 5);

    for (i = 5; i < 50; i++) {
        UBYTE more = changed[1][i] & ~changed[0][i];
        if (broke[0][i] || broke[1][i])
            printf("%s: changes registers it must keep (A %d, B %d)\n", names[i], broke[0][i], broke[1][i]);
        if (broke[1][i])
            fails++;
        if (more && names[i])
            printf("note: %s keeps%s%s%s in A, not in B\n", names[i], more & 1 ? " d1" : "", more & 2 ? " a0" : "",
                   more & 4 ? " a1" : "");
    }

    for (i = 0; i < 10; i++) {
        tl[i].ti_Tag = TAG_USER + i;
        tl[i].ti_Data = i;
    }
    state = tl;
    speed("FindTagItem", FindTagItem_, TAG_USER + 9, 0, tl, 0);
    speed("GetTagData", GetTagData_, TAG_USER + 4, 0, tl, 0);
    speed("UMult32", UMult32_, 123456, 789, 0, 0);
    speed("UMult64", UMult64_, 123456789, 987654321, 0, 0);
    speed("UDivMod32", UDivMod32_, 123456789, 1000, 0, 0);
    speed("UDivMod32 big", UDivMod32_, 1234567890, 100000, 0, 0);
    speed("SDivMod32", SDivMod32_, -123456789, 1000, 0, 0);
    speed("Stricmp", Stricmp_, 0, 0, "Startup-Sequence", "startup-sequence");
    speed("Amiga2Date", Amiga2Date_, 0x5BE00000, 0, &cd, 0);
    speed("Date2Amiga", Date2Amiga_, 0, 0, &cd, 0);
    (void)state;

    printf("%d of %d tests the same%s\n", tests - fails, tests, fails ? " - FAILED" : "");
    CloseDevice((struct IORequest *)&tr);
    CloseLibrary(lib[0]);
    return fails ? 10 : 0;
}
