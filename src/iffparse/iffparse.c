/* SPDX-License-Identifier: MPL-2.0 */
/* iffparse.library: reads and writes IFF files chunk by chunk. Written from the autodocs and from what 3.1's library gives back, see docs/iffparse.md. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <utility/hooks.h>
#include <devices/clipboard.h>
#include <libraries/iffparse.h>
#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/dos.h>

#define SysBase (*(struct ExecBase **)4)
#define REG(r) __asm(#r)

struct Base { struct Library lib; BPTR seg; struct Library *dos; UWORD pad; };      /* entry.S */
#define FRESH 0x10000                            /* iff_Flags: opened, nothing read or written yet */
#define LEAVE 0x20000                            /* the parser is about to leave the top chunk */
#define SKIP 512

struct Buf { struct Buf *next; ULONG size, used; UBYTE data[0]; };                  /* what waits to be written */
struct Con { struct ContextNode n; struct MinList items; UBYTE *where; };           /* where: this chunk's size, when it waits in a Buf */
struct Han {
    struct IFFHandle h;
    struct Hook *hook;
    struct MinList stack;                        /* of Con, the top one first */
    struct MinList items;                        /* the default context's */
    struct Buf *first, *last;
    struct Hook own;                             /* for files and the clipboard */
    UBYTE skip[SKIP];
};
struct Item { struct LocalContextItem l; struct Hook *purge; ULONG size; };         /* the data follows */
struct Handler { struct Hook *hook; APTR object; };
struct Part { struct CollectionItem c; ULONG size; };                               /* the chunk follows */
struct Coll { struct CollectionItem *first, *outer; };                              /* outer: the list this one goes on with */

extern const char p_dosname[], p_clipname[];
extern ULONG p_hook(struct Hook *, APTR, APTR);

#define TOP(i) ((struct Con *)((i)->stack.mlh_TailPred == (struct MinNode *)&(i)->stack ? NULL : (i)->stack.mlh_Head))
static struct Con *below(struct Con *c) { struct MinNode *n; return c && (n = c->n.cn_Node.mln_Succ) && n->mln_Succ ? (struct Con *)n : NULL; }
static void list(struct MinList *l) { l->mlh_Head = (struct MinNode *)&l->mlh_Tail; l->mlh_Tail = NULL; l->mlh_TailPred = (struct MinNode *)&l->mlh_Head; }
static void head(struct MinList *l, struct MinNode *n) { n->mln_Succ = l->mlh_Head; n->mln_Pred = (struct MinNode *)l; l->mlh_Head->mln_Pred = n; l->mlh_Head = n; }
static void take(struct MinNode *n) { n->mln_Pred->mln_Succ = n->mln_Succ; n->mln_Succ->mln_Pred = n->mln_Pred; }
static int group(LONG id) { return id == ID_FORM || id == ID_LIST || id == ID_CAT || id == ID_PROP; }

/* ------------------------------------------------------------------ the library */

struct Library *p_init(register struct Base *b REG(d0), register BPTR seg REG(a0))
{
    b->seg = seg; b->lib.lib_Revision = 100;
    if ((b->dos = OpenLibrary((STRPTR)p_dosname, 36))) return &b->lib;
    { ULONG n = b->lib.lib_NegSize; FreeMem((UBYTE *)b - n, n + b->lib.lib_PosSize); }
    return NULL;
}
struct Library *p_open(register struct Base *b REG(a6)) { b->lib.lib_OpenCnt++; b->lib.lib_Flags &= ~LIBF_DELEXP; return &b->lib; }
ULONG p_expunge(register struct Base *b REG(a6))
{
    BPTR s = b->seg; ULONG n = b->lib.lib_NegSize;
    if (b->lib.lib_OpenCnt) { b->lib.lib_Flags |= LIBF_DELEXP; return 0; }
    Remove(&b->lib.lib_Node); CloseLibrary(b->dos);
    FreeMem((UBYTE *)b - n, n + b->lib.lib_PosSize);
    return s;
}
ULONG p_close(register struct Base *b REG(a6)) { return !--b->lib.lib_OpenCnt && b->lib.lib_Flags & LIBF_DELEXP ? p_expunge(b) : 0; }

/* ------------------------------------------------------------------ names of chunks */

/* printable, and no space in front unless it is all spaces */
LONG p_GoodID(register ULONG id REG(d0))
{
    int i; ULONG x = id;
    if (id == ID_NULL) return 1;
    for (i = 0; i < 4; i++, x >>= 8) if ((UBYTE)x < ' ' || (UBYTE)x > '~') return 0;
    return id >> 24 != ' ';
}
/* and only capitals, digits and spaces */
LONG p_GoodType(register ULONG id REG(d0))
{
    int i; ULONG x = id;
    if (!p_GoodID(id)) return 0;
    for (i = 0; i < 4; i++, x >>= 8) { UBYTE c = x; if (c != ' ' && (c < '0' || c > '9') && (c < 'A' || c > 'Z')) return 0; }
    return 1;
}
static void poke(UBYTE *p, ULONG v) { p[3] = v; v >>= 8; p[2] = v; v >>= 8; p[1] = v; v >>= 8; p[0] = v; }
STRPTR p_IDtoStr(register ULONG id REG(d0), register STRPTR buf REG(a0)) { poke((UBYTE *)buf, id); buf[4] = 0; return buf; }

/* ------------------------------------------------------------------ local items */

struct LocalContextItem *p_AllocLocalItem(register LONG type REG(d0), register LONG id REG(d1), register LONG ident REG(d2), register ULONG size REG(d3))
{
    struct Item *i;
    if (size > 0x7fffff00 || !(i = AllocMem(sizeof(*i) + size, MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    i->size = sizeof(*i) + size; i->l.lci_Type = type; i->l.lci_ID = id; i->l.lci_Ident = ident;
    return &i->l;
}
APTR p_LocalItemData(register struct Item *i REG(a0)) { return i ? i + 1 : NULL; }
void p_SetLocalItemPurge(register struct Item *i REG(a0), register struct Hook *h REG(a1)) { i->purge = h; }
void p_FreeLocalItem(register struct Item *i REG(a0)) { if (i) FreeMem(i, i->size); }

static void purge(struct Item *i)
{
    LONG m = IFFCMD_PURGELCI;
    take(&i->l.lci_Node);
    if (i->purge) p_hook(i->purge, i, &m); else p_FreeLocalItem(i);
}
static void purgeall(struct MinList *l) { while (l->mlh_Head->mln_Succ) purge((struct Item *)l->mlh_Head); }
static struct Item *find(struct MinList *l, ULONG type, ULONG id, ULONG ident)
{
    struct Item *i;
    for (i = (struct Item *)l->mlh_Head; i->l.lci_Node.mln_Succ; i = (struct Item *)i->l.lci_Node.mln_Succ)
        if (i->l.lci_ID == id && i->l.lci_Type == type && i->l.lci_Ident == ident) return i;
    return NULL;
}
/* the top chunk first, the default context last */
struct Item *p_FindLocalItem(register struct Han *iff REG(a0), register ULONG type REG(d0), register ULONG id REG(d1), register ULONG ident REG(d2))
{
    struct Con *c; struct Item *i;
    for (c = TOP(iff); c; c = below(c)) if ((i = find(&c->items, type, id, ident))) return i;
    return find(&iff->items, type, id, ident);
}
static void store(struct MinList *l, struct Item *i)
{
    struct Item *old = find(l, i->l.lci_Type, i->l.lci_ID, i->l.lci_Ident);
    if (old) purge(old);
    head(l, &i->l.lci_Node);
}
void p_StoreItemInContext(register struct Han *iff REG(a0), register struct Item *i REG(a1), register struct Con *c REG(a2)) { store(&c->items, i); }

struct Con *p_CurrentChunk(register struct Han *iff REG(a0)) { return TOP(iff); }
struct Con *p_ParentChunk(register struct Con *c REG(a0)) { return below(c); }
/* the chunk whose properties hold for the current one: the nearest FORM or LIST around it */
struct Con *p_FindPropContext(register struct Han *iff REG(a0))
{
    struct Con *c = TOP(iff);
    while ((c = below(c))) if (c->n.cn_ID == ID_FORM || c->n.cn_ID == ID_LIST) break;
    return c;
}
LONG p_StoreLocalItem(register struct Han *iff REG(a0), register struct Item *i REG(a1), register LONG where REG(d0))
{
    struct Con *c = NULL;
    if (where == IFFSLI_PROP) { if (!(c = p_FindPropContext(iff))) return IFFERR_NOSCOPE; }
    else if (where == IFFSLI_TOP) c = TOP(iff);
    else if (where != IFFSLI_ROOT) return IFFERR_NOSCOPE;
    store(c ? &c->items : &iff->items, i);
    return 0;
}

/* ------------------------------------------------------------------ the stream */

static LONG stream(struct Han *iff, LONG cmd, APTR buf, LONG n)
{
    struct IFFStreamCmd c;
    if (!iff->hook) return 1;
    c.sc_Command = cmd; c.sc_Buf = buf; c.sc_NBytes = n;
    return p_hook(iff->hook, iff, &c);
}
static LONG get(struct Han *iff, APTR buf, LONG n) { return !n ? 0 : stream(iff, IFFCMD_READ, buf, n) ? IFFERR_READ : 0; }
static LONG seek(struct Han *iff, LONG n) { return !n ? 0 : stream(iff, IFFCMD_SEEK, NULL, n) ? IFFERR_SEEK : 0; }
static LONG skip(struct Han *iff, LONG n)
{
    LONG e = 0, k;
    if (iff->h.iff_Flags & (IFFF_FSEEK | IFFF_RSEEK)) return seek(iff, n);
    for (; n > 0 && !e; n -= k) { k = n > SKIP ? SKIP : n; e = get(iff, iff->skip, k); }
    return e;
}
/* A size that is not known yet has to be filled in later. A stream that cannot go back gets everything at the end. */
static UBYTE *room(struct Han *iff, LONG n)
{
    struct Buf *b = iff->last;
    if (!b || b->size - b->used < n) {
        ULONG z = n > 1000 ? n : 1000;
        if (!(b = AllocMem(sizeof(*b) + z, MEMF_PUBLIC))) return NULL;
        b->next = NULL; b->size = z; b->used = 0;
        if (iff->last) iff->last->next = b; else iff->first = b;
        iff->last = b;
    }
    b->used += n;
    return b->data + b->used - n;
}
static LONG put(struct Han *iff, const void *p, LONG n)
{
    if (!n) return 0;
    if (iff->h.iff_Flags & IFFF_RSEEK) return stream(iff, IFFCMD_WRITE, (APTR)p, n) ? IFFERR_WRITE : 0;
    { UBYTE *q = room(iff, n); if (!q) return IFFERR_NOMEM; CopyMem((APTR)p, q, n); }
    return 0;
}
static LONG flush(struct Han *iff, LONG e)               /* e: only throw it away */
{
    struct Buf *b;
    while ((b = iff->first)) {
        if (!e && stream(iff, IFFCMD_WRITE, b->data, b->used)) e = IFFERR_WRITE;
        iff->first = b->next; FreeMem(b, sizeof(*b) + b->size);
    }
    iff->last = NULL;
    return e;
}

/* ------------------------------------------------------------------ data in the top chunk */

/* less than 0: the chunk holds more than its size already */
static LONG clip(struct Con *c, LONG n)
{
    LONG left = c->n.cn_Size - c->n.cn_Scan;
    if (n < 0) n = 0;
    return c->n.cn_Size != IFFSIZE_UNKNOWN && n > left ? left : n;
}
LONG p_ReadChunkBytes(register struct Han *iff REG(a0), register UBYTE *buf REG(a1), register LONG n REG(d0))
{
    struct Con *c = TOP(iff); LONG e;
    if (!c) return IFFERR_EOF;
    if ((n = clip(c, n)) < 0) return IFFERR_READ;
    if ((e = get(iff, buf, n))) return e;
    c->n.cn_Scan += n;
    return n;
}
LONG p_WriteChunkBytes(register struct Han *iff REG(a0), register UBYTE *buf REG(a1), register LONG n REG(d0))
{
    struct Con *c = TOP(iff); LONG e;
    if (!c) return IFFERR_EOF;
    if ((n = clip(c, n)) < 0) return IFFERR_WRITE;
    if ((e = put(iff, buf, n))) return e;
    c->n.cn_Scan += n;
    return n;
}
static ULONG divide(ULONG a, ULONG b)
{
    ULONG r = 0; int i;
    if (!((a | b) >> 16)) return (UWORD)a / (UWORD)b;
    for (i = 0; i < 32; i++) { ULONG t = r >> 31; r = r + r + (a >> 31); a += a; if (t || r >= b) { r -= b; a++; } }
    return a;
}
/* whole records only */
static LONG records(struct Con *c, LONG size, LONG n)
{
    LONG m = clip(c, 0x7fffffff);
    if (size <= 0 || n <= 0 || m <= 0) return 0;
    m = divide(m, size);
    return n < m ? n : m;
}
LONG p_ReadChunkRecords(register struct Han *iff REG(a0), register UBYTE *buf REG(a1), register LONG size REG(d0), register LONG n REG(d1))
{
    struct Con *c = TOP(iff); LONG e;
    if (!c) return IFFERR_EOF;
    n = records(c, size, n);
    return (e = p_ReadChunkBytes(iff, buf, n * size)) < 0 ? e : n;
}
LONG p_WriteChunkRecords(register struct Han *iff REG(a0), register UBYTE *buf REG(a1), register LONG size REG(d0), register LONG n REG(d1))
{
    struct Con *c = TOP(iff); LONG e;
    if (!c) return IFFERR_EOF;
    n = records(c, size, n);
    if (c->n.cn_Size != IFFSIZE_UNKNOWN && c->n.cn_Scan > c->n.cn_Size && c->n.cn_Scan - c->n.cn_Size < size) return 0;     /* overfull by less than one */
    return (e = p_WriteChunkBytes(iff, buf, n * size)) < 0 ? e : n;
}

/* ------------------------------------------------------------------ into a chunk and out of it */

static struct Con *enter(struct Han *iff, LONG id, LONG size, LONG type)
{
    struct Con *c = AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
    if (!c) return NULL;
    c->n.cn_ID = id; c->n.cn_Size = size; c->n.cn_Type = type; list(&c->items);
    head(&iff->stack, &c->n.cn_Node); iff->h.iff_Depth++;
    return c;
}
static void leave(struct Han *iff)
{
    struct Con *c = TOP(iff);
    purgeall(&c->items); take(&c->n.cn_Node); iff->h.iff_Depth--;
    FreeMem(c, sizeof(*c));
}

static LONG pushread(struct Han *iff)
{
    struct Con *up = TOP(iff); LONG h[2], e;
    if (up) {
        if ((e = p_ReadChunkBytes(iff, (UBYTE *)h, 8)) != 8) return e < 0 ? e : IFFERR_READ;
        if (h[1] > up->n.cn_Size - up->n.cn_Scan) return IFFERR_MANGLED;
        if (!p_GoodID(h[0])) return IFFERR_SYNTAX;
        if (h[1] < 0) return IFFERR_MANGLED;
    } else {
        iff->h.iff_Flags &= ~FRESH;
        if ((e = get(iff, h, 8))) return e;
        if (!p_GoodID(h[0])) return IFFERR_NOTIFF;
        if (h[1] < 0) return IFFERR_MANGLED;
    }
    return enter(iff, h[0], h[1], up ? up->n.cn_Type : 0) ? 0 : IFFERR_NOMEM;
}
/* PushChunk by the program itself reads only name and size; the parser goes on with the type and looks whether the chunk may be here */
static LONG next(struct Han *iff)
{
    struct Con *c, *up; LONG e, id, in;
    if (!TOP(iff) && !(iff->h.iff_Flags & FRESH)) return IFFERR_EOF;
    if ((e = pushread(iff))) return e;
    c = TOP(iff); up = below(c); id = c->n.cn_ID; in = up ? up->n.cn_ID : 0;
    if (!up) {
        if (!group(id) || id == ID_PROP) return IFFERR_NOTIFF;
        if (c->n.cn_Size & 1) return IFFERR_MANGLED;                    /* 40.1 and later; 39.2 took such a file */
    } else if (id == ID_PROP ? in != ID_LIST : !group(id) && in != ID_FORM && in != ID_PROP) return IFFERR_SYNTAX;
    if (group(id)) {
        if ((e = p_ReadChunkBytes(iff, (UBYTE *)&c->n.cn_Type, 4)) != 4) return e < 0 ? e : IFFERR_READ;
        if (!p_GoodType(c->n.cn_Type)) return IFFERR_MANGLED;
    }
    return 0;
}
static LONG pushwrite(struct Han *iff, LONG type, LONG id, LONG size)
{
    struct Con *up = TOP(iff), *c; LONG h[2], e; UBYTE *where = NULL;
    if (!up && !(iff->h.iff_Flags & FRESH)) return IFFERR_EOF;
    if (size < IFFSIZE_UNKNOWN) return IFFERR_MANGLED;
    iff->h.iff_Flags &= ~FRESH;
    if (!p_GoodID(id)) return IFFERR_SYNTAX;
    if (!up) { if (!group(id) || id == ID_PROP) return IFFERR_NOTIFF; }
    else {
        LONG in = up->n.cn_ID;
        if (id == ID_PROP) { if (in != ID_LIST) return IFFERR_SYNTAX; }
        else if (group(id)) { if (!p_GoodType(type)) return IFFERR_NOTIFF; }
        else if (in != ID_FORM && in != ID_PROP) return IFFERR_SYNTAX;
    }
    h[0] = id; h[1] = size;
    if (iff->h.iff_Flags & IFFF_RSEEK || (up && clip(up, 8) != 8)) {
        if (up) { if ((e = p_WriteChunkBytes(iff, (UBYTE *)h, 8)) != 8) return e < 0 ? e : IFFERR_WRITE; }
        else if ((e = put(iff, h, 8))) return e;
    } else {                                     /* the size's place is needed later */
        if (!(where = room(iff, 8))) return IFFERR_NOMEM;
        poke(where, id); poke(where += 4, size);
        if (up) up->n.cn_Scan += 8;
    }
    if (!(c = enter(iff, id, size, up && !group(id) ? up->n.cn_Type : 0))) return IFFERR_NOMEM;
    c->where = where;
    if (group(id)) {
        if ((e = p_WriteChunkBytes(iff, (UBYTE *)&type, 4)) != 4) return e < 0 ? e : IFFERR_WRITE;
        c->n.cn_Type = type;
    }
    return 0;
}
LONG p_PushChunk(register struct Han *iff REG(a0), register LONG type REG(d0), register LONG id REG(d1), register LONG size REG(d2))
{
    return iff->h.iff_Flags & IFFF_WRITE ? pushwrite(iff, type, id, size) : TOP(iff) ? pushread(iff) : IFFERR_EOF;
}

LONG p_PopChunk(register struct Han *iff REG(a0))
{
    struct Con *c = TOP(iff), *up = below(c); LONG e = 0, n, w = iff->h.iff_Flags & IFFF_WRITE; UBYTE zero = 0;
    if (!c) return IFFERR_EOF;
    if (w) {
        n = c->n.cn_Scan;
        if (c->n.cn_Size != IFFSIZE_UNKNOWN && n != c->n.cn_Size) return IFFERR_MANGLED;
        if (n & 1 && (e = put(iff, &zero, 1))) return e;
        if (c->n.cn_Size == IFFSIZE_UNKNOWN) {
            if (c->where) poke(c->where, n);
            else {
                LONG back = ((n + 1) & ~1) + 4;
                if (!(e = seek(iff, -back)) && !(e = put(iff, &n, 4))) e = seek(iff, back - 4);
            }
        }
    } else {
        n = c->n.cn_Size;
        if ((e = skip(iff, ((n + 1) & ~1) - c->n.cn_Scan))) return e;
    }
    leave(iff);
    if (e) return e;
    if (up) {
        up->n.cn_Scan += (n + 1) & ~1;
        if (up->n.cn_Size != IFFSIZE_UNKNOWN && up->n.cn_Scan > up->n.cn_Size) return IFFERR_MANGLED;
    } else if (w) return flush(iff, 0);
    return 0;
}

/* ------------------------------------------------------------------ handlers */

static LONG handler(struct Han *iff, LONG type, LONG id, LONG where, struct Hook *h, APTR object, LONG ident)
{
    struct Item *i = (struct Item *)p_AllocLocalItem(type, id, ident, sizeof(struct Handler)); LONG e;
    if (!i) return IFFERR_NOMEM;
    { struct Handler *d = (struct Handler *)(i + 1); d->hook = h; d->object = object; }
    if ((e = p_StoreLocalItem(iff, i, where))) p_FreeLocalItem(i);
    return e;
}
LONG p_EntryHandler(register struct Han *iff REG(a0), register LONG type REG(d0), register LONG id REG(d1), register LONG where REG(d2), register struct Hook *h REG(a1), register APTR object REG(a2))
{
    return handler(iff, type, id, where, h, object, IFFLCI_ENTRYHANDLER);
}
LONG p_ExitHandler(register struct Han *iff REG(a0), register LONG type REG(d0), register LONG id REG(d1), register LONG where REG(d2), register struct Hook *h REG(a1), register APTR object REG(a2))
{
    return handler(iff, type, id, where, h, object, IFFLCI_EXITHANDLER);
}
static LONG call(struct Han *iff, LONG ident, LONG cmd)
{
    struct Con *c = TOP(iff); struct Item *i = p_FindLocalItem(iff, c->n.cn_Type, c->n.cn_ID, ident); struct Handler *h = (struct Handler *)(i + 1);
    return i ? p_hook(h->hook, h->object, &cmd) : 0;
}

static ULONG dostop(register struct Hook *h REG(a0), register APTR o REG(a2), register LONG *m REG(a1)) { return IFF_RETURN2CLIENT; }
static ULONG doend(register struct Hook *h REG(a0), register APTR o REG(a2), register LONG *m REG(a1)) { return IFFERR_EOC; }

static ULONG doprop(register struct Hook *h REG(a0), register struct Han *iff REG(a2), register LONG *m REG(a1))
{
    struct Con *c = TOP(iff); LONG n = c->n.cn_Size, e, got; struct Item *i = (struct Item *)p_AllocLocalItem(c->n.cn_Type, c->n.cn_ID, IFFLCI_PROP, sizeof(struct StoredProperty) + n);
    struct StoredProperty *p = (struct StoredProperty *)(i + 1);
    if (!i) return IFFERR_NOMEM;
    p->sp_Size = n; p->sp_Data = p + 1;
    if ((got = p_ReadChunkBytes(iff, (UBYTE *)(p + 1), n)) != n && got) e = got > 0 ? IFFERR_READ : got;    /* 0: a FORM with nothing but its type, kept as 3.1 does */
    else e = p_StoreLocalItem(iff, i, IFFSLI_PROP);
    if (e) p_FreeLocalItem(i);
    return e;
}
static ULONG docollpurge(register struct Hook *h REG(a0), register struct Item *i REG(a2), register LONG *m REG(a1))
{
    struct Coll *l = (struct Coll *)(i + 1); struct CollectionItem *c, *n;
    for (c = l->first; c != l->outer; c = n) { n = c->ci_Next; FreeMem(c, ((struct Part *)c)->size); }
    p_FreeLocalItem(i);
    return 0;
}
static const struct Hook stophook = { { 0 }, (APTR)dostop, 0, 0 }, endhook = { { 0 }, (APTR)doend, 0, 0 }, prophook = { { 0 }, (APTR)doprop, 0, 0 }, collpurge = { { 0 }, (APTR)docollpurge, 0, 0 };

struct CollectionItem *p_FindCollection(register struct Han *iff REG(a0), register LONG type REG(d0), register LONG id REG(d1))
{
    struct Item *i = p_FindLocalItem(iff, type, id, IFFLCI_COLLECTION);
    return i ? ((struct Coll *)(i + 1))->first : NULL;
}
struct StoredProperty *p_FindProp(register struct Han *iff REG(a0), register LONG type REG(d0), register LONG id REG(d1))
{
    return p_LocalItemData(p_FindLocalItem(iff, type, id, IFFLCI_PROP));
}
/* The newest first. Each FORM or LIST has a list of its own that goes on with the one around it. */
static ULONG docoll(register struct Hook *h REG(a0), register struct Han *iff REG(a2), register LONG *m REG(a1))
{
    struct Con *c = TOP(iff), *in; LONG n = c->n.cn_Size, e = 0, type = c->n.cn_Type, id = c->n.cn_ID;
    struct Part *p; struct Item *i; struct Coll *l; LONG got;
    if (n > 0x7fffff00 || !(p = AllocMem(sizeof(*p) + n, MEMF_PUBLIC))) return IFFERR_NOMEM;
    p->size = sizeof(*p) + n; p->c.ci_Size = n; p->c.ci_Data = p + 1;
    if (n >= 4) *(LONG *)(p + 1) = 0;
    if ((got = p_ReadChunkBytes(iff, (UBYTE *)(p + 1), n)) != n && got) e = got > 0 ? IFFERR_READ : got;
    else if (!(in = p_FindPropContext(iff))) e = IFFERR_NOSCOPE;
    else {
        e = 0;
        if (!(i = find(&in->items, type, id, IFFLCI_COLLECTION))) {
            if (!(i = (struct Item *)p_AllocLocalItem(type, id, IFFLCI_COLLECTION, sizeof(*l)))) e = IFFERR_NOMEM;
            else { i->purge = (struct Hook *)&collpurge; l = (struct Coll *)(i + 1); l->first = l->outer = p_FindCollection(iff, type, id); store(&in->items, i); }
        }
        if (!e) { l = (struct Coll *)(i + 1); p->c.ci_Next = l->first; l->first = &p->c; }
    }
    if (e) FreeMem(p, p->size);
    return e;
}
static const struct Hook collhook = { { 0 }, (APTR)docoll, 0, 0 };

LONG p_PropChunk(register struct Han *iff REG(a0), register LONG type REG(d0), register LONG id REG(d1)) { return p_EntryHandler(iff, type, id, IFFSLI_TOP, (struct Hook *)&prophook, iff); }
LONG p_StopChunk(register struct Han *iff REG(a0), register LONG type REG(d0), register LONG id REG(d1)) { return p_EntryHandler(iff, type, id, IFFSLI_TOP, (struct Hook *)&stophook, iff); }
LONG p_CollectionChunk(register struct Han *iff REG(a0), register LONG type REG(d0), register LONG id REG(d1)) { return p_EntryHandler(iff, type, id, IFFSLI_TOP, (struct Hook *)&collhook, iff); }
LONG p_StopOnExit(register struct Han *iff REG(a0), register LONG type REG(d0), register LONG id REG(d1)) { return p_ExitHandler(iff, type, id, IFFSLI_TOP, (struct Hook *)&endhook, iff); }
static LONG pairs(struct Han *iff, const LONG *a, LONG n, const struct Hook *h)
{
    LONG e = 0;
    for (; n > 0 && !e; n--, a += 2) e = p_EntryHandler(iff, a[0], a[1], IFFSLI_TOP, (struct Hook *)h, iff);
    return e;
}
LONG p_PropChunks(register struct Han *iff REG(a0), register const LONG *a REG(a1), register LONG n REG(d0)) { return pairs(iff, a, n, &prophook); }
LONG p_StopChunks(register struct Han *iff REG(a0), register const LONG *a REG(a1), register LONG n REG(d0)) { return pairs(iff, a, n, &stophook); }
LONG p_CollectionChunks(register struct Han *iff REG(a0), register const LONG *a REG(a1), register LONG n REG(d0)) { return pairs(iff, a, n, &collhook); }

/* ------------------------------------------------------------------ the parser */

LONG p_ParseIFF(register struct Han *iff REG(a0), register LONG mode REG(d0))
{
    struct Con *c; LONG e;
    for (;;) {
        if (iff->h.iff_Flags & LEAVE) {
            LONG d = iff->h.iff_Depth;
            e = p_PopChunk(iff);
            if (iff->h.iff_Depth != d) iff->h.iff_Flags &= ~LEAVE;      /* it is out, even when the chunk around it is too small */
            if (e) return e;
        }
        if ((c = TOP(iff)) && (!group(c->n.cn_ID) || c->n.cn_Scan == c->n.cn_Size)) {
            iff->h.iff_Flags |= LEAVE;
            if (mode == IFFPARSE_RAWSTEP) return IFFERR_EOC;
            e = call(iff, IFFLCI_EXITHANDLER, IFFCMD_EXIT);
            if (!e && mode == IFFPARSE_STEP) e = IFFERR_EOC;
        } else if (c && c->n.cn_Scan > c->n.cn_Size) return IFFERR_MANGLED;
        else {
            if ((e = next(iff)) || mode == IFFPARSE_RAWSTEP) return e;
            e = call(iff, IFFLCI_ENTRYHANDLER, IFFCMD_ENTRY);
            if (!e && mode == IFFPARSE_STEP) return 0;
        }
        if (e) return e == IFF_RETURN2CLIENT ? 0 : e;
    }
}

/* ------------------------------------------------------------------ handles */

struct Han *p_AllocIFF(void)
{
    struct Han *iff = AllocMem(sizeof(*iff), MEMF_PUBLIC | MEMF_CLEAR);
    if (iff) { list(&iff->stack); list(&iff->items); }
    return iff;
}
void p_InitIFF(register struct Han *iff REG(a0), register LONG flags REG(d0), register struct Hook *h REG(a1)) { iff->h.iff_Flags = flags; iff->hook = h; }
LONG p_OpenIFF(register struct Han *iff REG(a0), register LONG mode REG(d0))
{
    if (!iff) return IFFERR_NOMEM;
    iff->h.iff_Flags = (iff->h.iff_Flags & ~(IFFF_RWBITS | LEAVE)) | (mode & IFFF_RWBITS) | FRESH;
    return iff->hook ? stream(iff, IFFCMD_INIT, NULL, 0) : IFFERR_NOHOOK;
}
void p_CloseIFF(register struct Han *iff REG(a0))
{
    LONG e = 0;
    if (!iff) return;
    while (TOP(iff)) {                           /* after the first error only the memory */
        LONG d = iff->h.iff_Depth;
        if (!e) e = p_PopChunk(iff);
        if (iff->h.iff_Depth == d) leave(iff);
    }
    flush(iff, 1);
    if (iff->hook) stream(iff, IFFCMD_CLEANUP, NULL, 0);
}
void p_FreeIFF(register struct Han *iff REG(a0))
{
    if (!iff) return;
    while (TOP(iff)) leave(iff);
    flush(iff, 1); purgeall(&iff->items);
    FreeMem(iff, sizeof(*iff));
}

/* ------------------------------------------------------------------ files */

static ULONG dodos(register struct Hook *h REG(a0), register struct IFFHandle *iff REG(a2), register struct IFFStreamCmd *c REG(a1))
{
    struct Library *DOSBase = h->h_Data; LONG n = c->sc_NBytes;
    switch (c->sc_Command) {
    case IFFCMD_READ: return Read(iff->iff_Stream, c->sc_Buf, n) != n;
    case IFFCMD_WRITE: return Write(iff->iff_Stream, c->sc_Buf, n) != n;
    case IFFCMD_SEEK: return Seek(iff->iff_Stream, n, OFFSET_CURRENT) == -1;
    }
    return 0;
}
void p_InitIFFasDOS(register struct Han *iff REG(a0), register struct Base *b REG(a6))
{
    iff->own.h_Entry = (APTR)dodos; iff->own.h_Data = b->dos;
    p_InitIFF(iff, IFFF_FSEEK | IFFF_RSEEK, &iff->own);
}

/* ------------------------------------------------------------------ the clipboard */

static LONG clipio(struct IOClipReq *r, LONG cmd, APTR data, LONG n)
{
    r->io_Command = cmd; r->io_Data = data; r->io_Length = n;
    return DoIO((struct IORequest *)r) || r->io_Actual != n;
}
static ULONG doclip(register struct Hook *h REG(a0), register struct IFFHandle *iff REG(a2), register struct IFFStreamCmd *c REG(a1))
{
    struct IOClipReq *r = &((struct ClipboardHandle *)iff->iff_Stream)->cbh_Req; UBYTE b;
    switch (c->sc_Command) {
    case IFFCMD_INIT: r->io_ClipID = 0; r->io_Offset = 0; break;
    case IFFCMD_READ: return clipio(r, CMD_READ, c->sc_Buf, c->sc_NBytes);
    case IFFCMD_WRITE: return clipio(r, CMD_WRITE, c->sc_Buf, c->sc_NBytes);
    case IFFCMD_SEEK: r->io_Offset += c->sc_NBytes; break;
    case IFFCMD_CLEANUP:
        if (iff->iff_Flags & IFFF_WRITE) clipio(r, CMD_UPDATE, NULL, 0);
        else { r->io_Offset = 0x7ffffff0; clipio(r, CMD_READ, &b, 1); }         /* reading past the end tells the device that we are done */
    }
    return 0;
}
void p_InitIFFasClip(register struct Han *iff REG(a0))
{
    iff->own.h_Entry = (APTR)doclip;
    p_InitIFF(iff, IFFF_FSEEK | IFFF_RSEEK, &iff->own);
}

static void port(struct MsgPort *p, BYTE sig)
{
    p->mp_Node.ln_Type = NT_MSGPORT; p->mp_Flags = PA_SIGNAL; p->mp_SigBit = sig; p->mp_SigTask = FindTask(NULL);
    list((struct MinList *)&p->mp_MsgList); p->mp_MsgList.lh_Type = NT_MESSAGE;
}
struct ClipboardHandle *p_OpenClipboard(register LONG unit REG(d0))
{
    struct ClipboardHandle *c = AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR); BYTE a, b;
    if (!c) return NULL;
    if ((a = AllocSignal(-1)) != -1) {
        if ((b = AllocSignal(-1)) != -1) {
            port(&c->cbh_CBport, a); port(&c->cbh_SatisfyPort, b);
            c->cbh_Req.io_Message.mn_ReplyPort = &c->cbh_CBport; c->cbh_Req.io_Message.mn_Length = sizeof(c->cbh_Req); c->cbh_Req.io_Message.mn_Node.ln_Type = NT_REPLYMSG;
            if (!OpenDevice((STRPTR)p_clipname, unit, (struct IORequest *)&c->cbh_Req, 0)) return c;
            FreeSignal(b);
        }
        FreeSignal(a);
    }
    FreeMem(c, sizeof(*c));
    return NULL;
}
void p_CloseClipboard(register struct ClipboardHandle *c REG(a0))
{
    if (!c) return;
    CloseDevice((struct IORequest *)&c->cbh_Req);
    FreeSignal(c->cbh_CBport.mp_SigBit); FreeSignal(c->cbh_SatisfyPort.mp_SigBit);
    FreeMem(c, sizeof(*c));
}
