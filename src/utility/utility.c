/* SPDX-License-Identifier: MPL-2.0 */
/* utility.library for OpenKick - everything that is not in entry.S.
   Written from the NDK headers, the autodocs and tests against the original.

   No writable data: the module runs from ROM. All state is in the library base. */
#define __NOLIBBASE__
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/libraries.h>
#include <exec/lists.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <exec/semaphores.h>
#include <utility/date.h>
#include <utility/name.h>
#include <utility/pack.h>
#include <utility/tagitem.h>
#include <utility/utility.h>
#include <proto/exec.h>

#define REG(r, decl) register decl __asm(#r)

struct NameSpace {
    struct SignalSemaphore sem;
    struct List list;
    ULONG flags;
};

/* what is behind the NamedObject pointer the caller sees */
struct Object {
    struct NamedObject pub;
    struct Node node;               /* ln_Name, ln_Pri; the link in the name space */
    struct NameSpace *in;           /* the name space it is in, or NULL */
    struct NameSpace *space;        /* the one attached to it, or NULL */
    struct Message *removal;        /* somebody waits for it to be free */
    ULONG uses;
    UWORD pad;                      /* what follows must be on a long */
};
typedef char object_long[sizeof(struct Object) & 3 ? -1 : 1];
typedef char space_long[sizeof(struct NameSpace) & 3 ? -1 : 1];

#define OBJ(n) ((struct Object *)((UBYTE *)(n) - (ULONG)&((struct Object *)0)->node))

struct UBase {
    struct UtilityBase ub;
    struct ExecBase *sys;
    ULONG id;
    struct NameSpace root;
};

extern const char u_name[], u_id[];

/* entry.S */
struct TagItem *FindTagItem(REG(d0, Tag tag), REG(a0, const struct TagItem *list));
struct TagItem *NextTagItem(REG(a0, struct TagItem **state));
LONG TagInArray(REG(d0, Tag tag), REG(a0, const Tag *array));
LONG Stricmp(REG(a0, const char *a), REG(a1, const char *b));

typedef char base_fits[sizeof(struct UBase) <= 128 ? 1 : -1];      /* the size in entry.S */

/* ---------------------------------------------------------------- library */

static void space_init(struct ExecBase *SysBase, struct NameSpace *s, ULONG flags)
{
    InitSemaphore(&s->sem);
    s->list.lh_Head = (struct Node *)&s->list.lh_Tail;
    s->list.lh_Tail = NULL;
    s->list.lh_TailPred = (struct Node *)&s->list.lh_Head;
    s->flags = flags;
}

struct UBase *u_init(REG(d0, struct UBase *u), REG(a0, BPTR seg), REG(a6, struct ExecBase *SysBase))
{
    struct Library *l = &u->ub.ub_LibNode;

    l->lib_Node.ln_Type = NT_LIBRARY;
    l->lib_Node.ln_Name = (char *)u_name;
    l->lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    l->lib_Version = 40;
    l->lib_Revision = 100;
    l->lib_IdString = (APTR)u_id;
    u->sys = SysBase;
    space_init(SysBase, &u->root, 0);
    return u;
}

struct Library *u_open(REG(a6, struct Library *l))
{
    l->lib_OpenCnt++;
    return l;
}

LONG u_close(REG(a6, struct Library *l))
{
    l->lib_OpenCnt--;
    return 0;
}

ULONG u_GetUniqueID(REG(a6, struct UBase *u))
{
    struct ExecBase *SysBase = u->sys;
    ULONG id;

    Disable();
    id = ++u->id;
    Enable();
    return id;
}

/* ---------------------------------------------------------------- tags */

ULONG u_PackBoolTags(REG(d0, ULONG flags), REG(a0, struct TagItem *list0), REG(a1, struct TagItem *map))
{
    struct TagItem *list = list0;
    struct TagItem *t, *m;

    while ((t = NextTagItem(&list)))
        if ((m = FindTagItem(t->ti_Tag, map))) {
            if (t->ti_Data)
                flags |= m->ti_Data;
            else
                flags &= ~m->ti_Data;
        }
    return flags;
}

void u_FilterTagChanges(REG(a0, struct TagItem *change0), REG(a1, struct TagItem *orig), REG(d0, ULONG apply))
{
    struct TagItem *change = change0;
    struct TagItem *t, *o;

    while ((t = NextTagItem(&change)))
        if ((o = FindTagItem(t->ti_Tag, orig))) {
            if (o->ti_Data == t->ti_Data)
                t->ti_Tag = TAG_IGNORE;
            else if (apply)
                o->ti_Data = t->ti_Data;
        }
}

void u_ApplyTagChanges(REG(a0, struct TagItem *list0), REG(a1, struct TagItem *change))
{
    struct TagItem *list = list0;
    struct TagItem *t, *c;

    while ((t = NextTagItem(&list)))
        if ((c = FindTagItem(t->ti_Tag, change)))
            t->ti_Data = c->ti_Data;
}

void u_MapTags(REG(a0, struct TagItem *list0), REG(a1, struct TagItem *map), REG(d0, ULONG type))
{
    struct TagItem *list = list0;
    struct TagItem *t, *m;

    while ((t = NextTagItem(&list))) {
        if ((m = FindTagItem(t->ti_Tag, map)))
            t->ti_Tag = m->ti_Data ? m->ti_Data : TAG_IGNORE;
        else if (type == MAP_REMOVE_NOT_FOUND)
            t->ti_Tag = TAG_IGNORE;
    }
}

ULONG u_FilterTagItems(REG(a0, struct TagItem *list0), REG(a1, Tag *array), REG(d0, ULONG logic))
{
    struct TagItem *list = list0;
    struct TagItem *t;
    ULONG n = 0;

    while ((t = NextTagItem(&list))) {
        if (!TagInArray(t->ti_Tag, array) == !logic)
            t->ti_Tag = TAG_IGNORE;
        else
            n++;
    }
    return n;
}

struct TagItem *u_AllocateTagItems(REG(d0, ULONG n), REG(a6, struct UBase *u))
{
    struct ExecBase *SysBase = u->sys;

    return n ? AllocVec(n * sizeof(struct TagItem), MEMF_PUBLIC | MEMF_CLEAR) : NULL;
}

void u_FreeTagItems(REG(a0, struct TagItem *list), REG(a6, struct UBase *u))
{
    struct ExecBase *SysBase = u->sys;

    FreeVec(list);
}

void u_RefreshTagItemClones(REG(a0, struct TagItem *clone), REG(a1, struct TagItem *orig0))
{
    struct TagItem *orig = orig0;
    struct TagItem *t;

    if (!clone)
        return;
    while ((t = NextTagItem(&orig)))
        *clone++ = *t;
    clone->ti_Tag = TAG_DONE;
}

struct TagItem *u_CloneTagItems(REG(a0, struct TagItem *list), REG(a6, struct UBase *u))
{
    struct TagItem *s = list, *clone;
    ULONG n = 1;

    while (NextTagItem(&s))
        n++;
    if ((clone = u_AllocateTagItems(n, u)))
        u_RefreshTagItemClones(clone, list);
    return clone;
}

/* ---------------------------------------------------------------- structures and tags */

/* the next entry of a pack table that this direction handles: its tag, or 0 */
static ULONG pack_next(const ULONG **table, Tag *base, ULONG skip, ULONG *entry)
{
    const ULONG *p = *table;
    ULONG e;

    while ((e = *p++)) {
        if (e == 0xFFFFFFFF)
            *base = *p++;
        else if (!(e & skip)) {
            *table = p;
            *entry = e;
            return 1;
        }
    }
    return 0;
}

#define PK_TAG(base, e) ((base) + (((e) >> 16) & 0x3FF))
#define PK_BIT(e) (1 << (((e) >> 13) & 7))
#define PK_TYPE(e) (((e) >> 27) & 3)

ULONG u_PackStructureTags(REG(a0, UBYTE *pack), REG(a1, const ULONG *table0), REG(a2, struct TagItem *list))
{
    const ULONG *table = table0;
    Tag base = *table++;
    ULONG e, n = 0;

    while (pack_next(&table, &base, PSTF_PACK, &e)) {
        struct TagItem *t = FindTagItem(PK_TAG(base, e), list);
        UBYTE *p = pack + (e & 0x1FFF);
        ULONG v;

        if (!t)
            continue;
        n++;
        v = t->ti_Data;
        switch (PK_TYPE(e)) {
        case 0: *p = v; break;
        case 1: *(UWORD *)p = v; break;
        case 2: *(ULONG *)p = v; break;
        default:
            if (e & PSTF_EXISTS)
                v = 1;
            if (!v == !(e & PSTF_SIGNED))
                *p &= ~PK_BIT(e);
            else
                *p |= PK_BIT(e);
        }
    }
    return n;
}

ULONG u_UnpackStructureTags(REG(a0, UBYTE *pack), REG(a1, const ULONG *table0), REG(a2, struct TagItem *list))
{
    const ULONG *table = table0;
    Tag base = *table++;
    ULONG e, n = 0;

    while (pack_next(&table, &base, PSTF_UNPACK, &e)) {
        struct TagItem *t = FindTagItem(PK_TAG(base, e), list);
        UBYTE *p = pack + (e & 0x1FFF);
        LONG v;

        if (!t)
            continue;
        n++;
        switch (PK_TYPE(e)) {
        case 0: v = e & PSTF_SIGNED ? (LONG)*(BYTE *)p : (LONG)*p; break;
        case 1: v = e & PSTF_SIGNED ? (LONG)*(WORD *)p : (LONG)*(UWORD *)p; break;
        case 2: v = *(LONG *)p; break;
        default: v = !(*p & PK_BIT(e)) == !(e & PSTF_SIGNED) ? 0 : -1;    /* the original's TRUE is -1 */
        }
        *(LONG *)t->ti_Data = v;
    }
    return n;
}

/* ---------------------------------------------------------------- dates */

#define DAY 86400UL

/* One DIVU.W: the quotient must fit in 16 bits. Remainder in *rem. */
static inline ULONG divw(ULONG n, UWORD d, UWORD *rem)
{
    __asm("divu.w %2,%0" : "=d"(n) : "0"(n), "d"(d) : "cc");
    *rem = n >> 16;
    return (UWORD)n;
}

/* days before each month of a year that starts in March */
static const UWORD march[12] = { 0, 31, 61, 92, 122, 153, 184, 214, 245, 275, 306, 337 };

/* Days since 1.1.1978, for the years a ULONG of seconds can hold (to 2114).
   2100 is the only year among them that breaks the rule of four. */
static ULONG days(UWORD y, UWORD m, UWORD d)
{
    if (m < 3) {
        m += 12;
        y--;
    }
    return (ULONG)y * (UWORD)365 + (y >> 2) - (y >= 2100) + march[m - 3] + d - 722391 - 15;
}

void u_Amiga2Date(REG(d0, ULONG sec), REG(a0, struct ClockData *c))
{
    ULONG d = sec / DAY, y, m;
    UWORD r, x;

    c->hour = divw(divw(sec - d * DAY, 60, &r), 60, &x);
    c->min = x;
    c->sec = r;
    divw(d, 7, &r);
    c->wday = r;                        /* 1.1.1978 was a Sunday */

    d += 671;                           /* since 1.3.1976: leap days come last */
    if (d >= 45290)
        d++;                            /* there is no 29.2.2100 */
    y = 1976 + 4 * divw(d, 1461, &r);
    for (x = 0; x < 3 && r >= 365; x++)
        r -= 365;
    y += x;
    for (m = 11; r < march[m]; m--)
        ;
    c->mday = r - march[m] + 1;
    if (m > 9) {
        m -= 12;
        y++;
    }
    c->month = m + 3;
    c->year = y;
}

ULONG u_Date2Amiga(REG(a0, struct ClockData *c))
{
    ULONG m = c->month;

    if (m - 1 > 11)
        m = 1;                          /* nothing sensible to say, but stay inside the table */
    /* DAY = 675 * 128: two 16 bit multiplications and a shift */
    m = days(c->year, m, c->mday);
    m = ((((m >> 16) * (UWORD)675) << 16) + (ULONG)(UWORD)m * (UWORD)675) << 7;
    return m + (ULONG)c->hour * (UWORD)3600 + (ULONG)c->min * (UWORD)60 + c->sec;
}

ULONG u_CheckDate(REG(a0, struct ClockData *c))
{
    ULONG y = c->year, m = c->month, s;

    if (y < 1978 || y > 2114 || m - 1 > 11 || c->hour > 23 || c->min > 59 || c->sec > 59)
        return 0;
    if (c->mday == 0 || c->mday > (m == 12 ? 31 : days(y, m + 1, 1) - days(y, m, 1)))
        return 0;
    s = u_Date2Amiga(c);
    if (y == 2114 && s < 0x80000000UL)
        return 0;                       /* past the last second a ULONG can hold */
    return s;
}

/* ---------------------------------------------------------------- named objects */

static int same(struct NameSpace *s, const char *a, const char *b)
{
    if (!(s->flags & NSF_CASE))
        return !Stricmp(a, b);
    while (*a == *b) {
        if (!*a)
            return 1;
        a++;
        b++;
    }
    return 0;
}

static struct NameSpace *space_of(struct UBase *u, struct Object *o)
{
    return o ? o->space : &u->root;
}

struct NamedObject *u_AllocNamedObjectA(REG(a0, const char *name), REG(a1, struct TagItem *tags0),
                                        REG(a6, struct UBase *u))
{
    struct TagItem *tags = tags0;
    struct ExecBase *SysBase = u->sys;
    ULONG space = 0, user = 0, flags = 0, len = 0, size;
    BYTE pri = 0;
    struct TagItem *t;
    struct Object *o;
    UBYTE *p;

    if (!name)
        return NULL;
    while ((t = NextTagItem(&tags)))
        switch (t->ti_Tag) {
        case ANO_NameSpace: space = t->ti_Data; break;
        case ANO_UserSpace: user = t->ti_Data; break;
        case ANO_Priority: pri = t->ti_Data; break;
        case ANO_Flags: flags = t->ti_Data; break;
        }
    while (name[len++])
        ;
    size = sizeof(*o) + (space ? sizeof(struct NameSpace) : 0) + ((user + 3) & ~3UL) + len;
    if (!(o = AllocVec(size, MEMF_PUBLIC | MEMF_CLEAR)))
        return NULL;
    p = (UBYTE *)(o + 1);
    if (space) {
        o->space = (struct NameSpace *)p;
        space_init(SysBase, o->space, flags);
        p += sizeof(struct NameSpace);
    }
    if (user) {
        o->pub.no_Object = p;
        p += (user + 3) & ~3UL;
    }
    o->node.ln_Name = (char *)p;
    o->node.ln_Pri = pri;
    o->uses = 1;
    while ((*p++ = *name++))
        ;
    return &o->pub;
}

void u_FreeNamedObject(REG(a0, struct Object *o), REG(a6, struct UBase *u))
{
    struct ExecBase *SysBase = u->sys;

    FreeVec(o);
}

const char *u_NamedObjectName(REG(a0, struct Object *o))
{
    return o ? o->node.ln_Name : NULL;
}

LONG u_AddNamedObject(REG(a0, struct Object *space), REG(a1, struct Object *o), REG(a6, struct UBase *u))
{
    struct ExecBase *SysBase = u->sys;
    struct NameSpace *s = space_of(u, space);
    struct Node *n;
    LONG ok = FALSE;

    if (!s || !o || o->in)
        return FALSE;
    ObtainSemaphore(&s->sem);
    if (s->flags & NSF_NODUPS)
        for (n = s->list.lh_Head; n->ln_Succ; n = n->ln_Succ)
            if (same(s, n->ln_Name, o->node.ln_Name))
                goto out;
    Enqueue(&s->list, &o->node);
    o->in = s;
    ok = -1;                        /* the original's TRUE */
out:
    ReleaseSemaphore(&s->sem);
    return ok;
}

struct NamedObject *u_FindNamedObject(REG(a0, struct Object *space), REG(a1, const char *name),
                                      REG(a2, struct Object *last), REG(a6, struct UBase *u))
{
    struct ExecBase *SysBase = u->sys;
    struct NameSpace *s = space_of(u, space);
    struct NamedObject *found = NULL;
    struct Node *n;

    if (!s)
        return NULL;
    ObtainSemaphore(&s->sem);
    for (n = last ? last->node.ln_Succ : s->list.lh_Head; n && n->ln_Succ; n = n->ln_Succ)
        if (!name || same(s, n->ln_Name, name)) {
            Forbid();
            OBJ(n)->uses++;
            Permit();
            found = &OBJ(n)->pub;
            break;
        }
    ReleaseSemaphore(&s->sem);
    return found;
}

/* The list of a name space and 'in' belong to its semaphore; 'uses' and
   'removal' are changed under Forbid(), because an object that is on its way
   out is in no name space any more. */

void u_ReleaseNamedObject(REG(a0, struct Object *o), REG(a6, struct UBase *u))
{
    struct ExecBase *SysBase = u->sys;
    struct Message *m;

    if (!o)
        return;
    Forbid();
    if (--o->uses == 0 && (m = o->removal)) {
        o->removal = NULL;
        ReplyMsg(m);                    /* from here on the object may be gone */
    }
    Permit();
}

/* Take it off its list, if it is on one and (with 'idle') nobody else uses it. */
static int take_out(struct ExecBase *SysBase, struct Object *o, struct Message *m, int idle)
{
    struct NameSpace *s = o->in;
    int ok = 0;

    if (!s)
        return 0;
    ObtainSemaphore(&s->sem);
    if (o->in == s) {                   /* nobody was faster */
        Forbid();
        if (!idle || o->uses <= 1) {
            Remove(&o->node);
            o->in = NULL;
            o->removal = m;
            ok = 1;
        }
        Permit();
    }
    ReleaseSemaphore(&s->sem);
    return ok;
}

LONG u_AttemptRemNamedObject(REG(a0, struct Object *o), REG(a6, struct UBase *u))
{
    return take_out(u->sys, o, NULL, 1);    /* here the original's TRUE is 1 */
}

/* No new user can find it from now on. The message comes back when the last
   one has let go, or at once and with no name if somebody else removed it. */
void u_RemNamedObject(REG(a0, struct Object *o), REG(a1, struct Message *m), REG(a6, struct UBase *u))
{
    struct ExecBase *SysBase = u->sys;

    m->mn_Node.ln_Name = (char *)o;
    if (!take_out(SysBase, o, m, 0)) {
        m->mn_Node.ln_Name = NULL;
        ReplyMsg(m);
        return;                         /* as in the original, the caller keeps its use */
    }
    u_ReleaseNamedObject(o, u);
}
