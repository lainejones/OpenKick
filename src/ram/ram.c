/* SPDX-License-Identifier: MPL-2.0 */
/* RAM: handler for OpenKick.
 *
 * Every packet answers like 3.1's ram-handler 39.4 (tests/ramcmp.c sends the same ones to both); docs/ram.md lists where it does not.
 * Inside it is different: names are found by a hash, files are chains of pieces that grow with the file, every open file
 * knows its piece, and ExNext goes on from a number, not from an address, so an entry deleted meanwhile does no harm.
 * No global variables: this runs in the ROM.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <devices/timer.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/exall.h>
#include <dos/notify.h>
#include <dos/record.h>
#include <utility/hooks.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>

extern const char k_dosname[], k_volname[], k_utilname[], k_timername[];
extern LONG k_hook(struct Hook *h, APTR object, APTR message);

#define NAMELEN 30
#define COMMLEN 79

struct Piece {                          /* of a file; the data follows */
    struct Piece *next;
    ULONG size;
};
#define DATA(p) ((UBYTE *)((p) + 1))

struct Rec {                            /* a locked record */
    struct Rec *next;
    struct File *file;
    ULONG off, len;
    LONG shared;
};

struct Entry {                           /* a file, a drawer or a hard link */
    struct Entry *next, *prev, *parent;
    struct Entry *child;                 /* drawer: the first entry, the newest */
    struct Entry *scan;                  /* drawer: what ExNext gave last, so that listing does not search */
    struct Entry *target;                /* link: what it stands for */
    struct Entry *links, *nextlink;      /* the links to this one, newest first */
    ULONG hash, seq;
    LONG type;                          /* ST_USERDIR or ST_FILE; a link has its target's */
    LONG users;                         /* locks and open files; -1 = one, exclusive */
    struct DateStamp date;
    ULONG prot;
    UBYTE *comment;                     /* BSTR in memory of its own, or NULL */
    ULONG size, room;                   /* bytes in the file, in its pieces */
    struct Piece *first, *last;
    struct File *files;
    struct Rec *recs;
    UBYTE name[NAMELEN + 2];            /* BSTR */
};

struct Lock {
    struct FileLock fl;
    struct Entry *node;
    LONG made;                          /* from CreateDir */
};

struct File {                           /* an open file */
    struct File *next;
    struct Entry *node;
    struct Piece *piece;                /* where pos is, or NULL: not looked for yet */
    ULONG inpiece, pos;
    UBYTE wrote, excl;
};

struct Note {                           /* a notify message on its way */
    struct NotifyMessage m;
    struct Note *next;
    struct NotifyRequest *nr;           /* NULL: the request is gone */
};

struct Wait {                           /* LockRecord with a timeout */
    struct Wait *next;
    struct DosPacket *pkt;
    LONG from;                          /* when it came, and how long it waits */
    LONG ticks;
};

struct Ram {
    struct ExecBase *sys;
    struct DosLibrary *dos;
    struct Library *util;
    struct MsgPort *port, *back, *tport;
    struct timerequest *timer;
    struct DeviceList *vol;
    struct Entry *root;
    ULONG seq, used;                    /* next entry's number; bytes in use */
    LONG err;                           /* res2 */
    struct NotifyRequest *nrs;          /* chained through nr_Reserved[0] */
    struct Note *notes;
    struct Wait *waits;
    UBYTE *label;                       /* the volume's name, once it was changed */
    UBYTE ticking;
    UBYTE upper[256];                   /* utility.library's capitals: another system folds other characters */
};
#define SysBase (r->sys)
#define DOSBase (r->dos)
#define UtilityBase (r->util)

struct Path {
    struct Entry *dir;                   /* where the last part of the name belongs */
    struct Entry *entry, *node;          /* what has the name, and what it stands for */
    const UBYTE *leaf;
    LONG len;
};

static LONG fail(struct Ram *r, LONG err) { r->err = err; return 0; }
#define FAIL(e) return fail(r, e)

/* ---- memory, names ---- */

static void *get(struct Ram *r, ULONG size)
{
    void *p = AllocMem(size, MEMF_PUBLIC | MEMF_CLEAR);
    if (p) r->used += size; else r->err = ERROR_NO_FREE_STORE;
    return p;
}
static void drop(struct Ram *r, void *p, ULONG size) { FreeMem(p, size); r->used -= size; }

static ULONG hashof(struct Ram *r, const UBYTE *s, LONG n)
{
    ULONG h = n;
    while (n--) h = (h << 5) - h + r->upper[*s++];
    return h;
}
static struct Entry *find(struct Ram *r, struct Entry *dir, const UBYTE *s, LONG n)
{
    struct Entry *e; ULONG h; LONG i;
    if (n > NAMELEN) n = NAMELEN;
    h = hashof(r, s, n);
    for (e = dir->child; e; e = e->next)
        if (e->hash == h && e->name[0] == n) {
            for (i = 0; i < n && r->upper[s[i]] == r->upper[e->name[i + 1]]; i++) ;
            if (i == n) return e;
        }
    return 0;
}

/* Follows a name from a lock. FALSE: the way there does not exist. Else p->dir and the last part are set, and p->entry if it exists. */
static BOOL walk(struct Ram *r, struct Lock *lock, const UBYTE *s, LONG n, struct Path *p)
{
    struct Entry *cur = lock ? lock->node : r->root;
    LONG i;
    for (i = 0; i < n; i++) if (s[i] == ':') { s += i + 1; n -= i + 1; break; }
    p->entry = p->node = p->dir = 0;
    for (;;) {
        p->leaf = s; p->len = 0;
        if (!n) { p->entry = p->node = cur; return TRUE; }
        if (*s == '/') {
            cur = cur->parent; s++; n--;
            if (!cur) FAIL(ERROR_OBJECT_NOT_FOUND);
            continue;
        }
        for (i = 0; i < n && s[i] != '/'; i++) ;
        if (cur->type < 0) FAIL(ERROR_OBJECT_WRONG_TYPE);
        p->entry = find(r, cur, s, i);
        if (i == n) {
            p->dir = cur; p->len = i;
            if (p->entry) p->node = p->entry->target ? p->entry->target : p->entry;
            return TRUE;
        }
        if (!p->entry) FAIL(ERROR_OBJECT_NOT_FOUND);
        cur = p->entry->target ? p->entry->target : p->entry;
        p->entry = 0;
        s += i + 1; n -= i + 1;
    }
}
static BOOL bwalk(struct Ram *r, LONG lock, LONG name, struct Path *p)
{
    UBYTE *b = BADDR(name);
    return walk(r, BADDR(lock), b + 1, b[0], p);
}
/* the same, and it must be there */
static struct Entry *must(struct Ram *r, LONG lock, LONG name, struct Path *p)
{
    if (!bwalk(r, lock, name, p)) return 0;
    if (!p->node) r->err = ERROR_OBJECT_NOT_FOUND;
    return p->node;
}
static BOOL goodname(struct Ram *r, struct Path *p)
{
    LONG i;
    if (!p->len) FAIL(p->node->type < 0 ? ERROR_OBJECT_WRONG_TYPE : ERROR_INVALID_COMPONENT_NAME);
    for (i = 0; i < p->len; i++) if (p->leaf[i] < 32 || p->leaf[i] == ':') FAIL(ERROR_INVALID_COMPONENT_NAME);
    return TRUE;
}
static void setname(struct Ram *r, struct Entry *e, struct Path *p)
{
    LONG i, n = p->len > NAMELEN ? NAMELEN : p->len;
    e->name[0] = n;
    for (i = 0; i < n; i++) e->name[i + 1] = p->leaf[i];
    e->name[n + 1] = 0;
    e->hash = hashof(r, e->name + 1, n);
}

/* ---- entries ---- */

static void stamp(struct Ram *r, struct Entry *n) { DateStamp(&n->date); }

static void insert(struct Ram *r, struct Entry *dir, struct Entry *e)
{
    e->parent = dir; e->prev = 0; e->next = dir->child;
    if (dir->child) dir->child->prev = e;
    dir->child = e;
    e->seq = ++r->seq;
}
static void take(struct Entry *e)
{
    if (e->parent->scan == e) e->parent->scan = 0;
    if (e->prev) e->prev->next = e->next; else e->parent->child = e->next;
    if (e->next) e->next->prev = e->prev;
}
static struct Entry *create(struct Ram *r, struct Path *p, LONG type)
{
    struct Entry *e;
    if (!goodname(r, p)) return 0;
    if (p->dir->type < 0) { r->err = ERROR_OBJECT_WRONG_TYPE; return 0; }
    if (!(e = get(r, sizeof(*e)))) return 0;
    e->type = type;
    setname(r, e, p);
    stamp(r, e);
    insert(r, p->dir, e);
    stamp(r, p->dir);
    r->err = ERROR_OBJECT_NOT_FOUND;        /* stays as the second result of the success, as in 3.1: Execute shows it after "Invalid directive" */
    return e;
}

/* ---- notification ---- */

static void tell(struct Ram *r, struct NotifyRequest *nr)
{
    struct Note *n;
    if (nr->nr_Flags & NRF_SEND_SIGNAL) {
        Signal(nr->nr_stuff.nr_Signal.nr_Task, 1UL << nr->nr_stuff.nr_Signal.nr_SignalNum);
        return;
    }
    if (!(nr->nr_Flags & NRF_SEND_MESSAGE)) return;
    if ((nr->nr_Flags & NRF_WAIT_REPLY) && nr->nr_MsgCount) { nr->nr_Flags |= NRF_MAGIC; return; }
    if (!(n = get(r, sizeof(*n)))) return;
    n->m.nm_ExecMessage.mn_ReplyPort = r->back;
    n->m.nm_ExecMessage.mn_Length = sizeof(struct NotifyMessage);
    n->m.nm_Class = NOTIFY_CLASS;
    n->m.nm_Code = NOTIFY_CODE;
    n->m.nm_NReq = n->nr = nr;
    n->next = r->notes; r->notes = n;
    nr->nr_MsgCount++;
    PutMsg(nr->nr_stuff.nr_Msg.nr_Port, &n->m.nm_ExecMessage);
}
static LONG length(const UBYTE *s) { LONG n = 0; while (s[n]) n++; return n; }
static struct Entry *noted(struct Ram *r, struct NotifyRequest *nr)
{
    struct Path p;
    return walk(r, 0, nr->nr_FullName, length(nr->nr_FullName), &p) ? p.node : 0;
}
static void changed(struct Ram *r, struct Entry *n)
{
    struct NotifyRequest *nr;
    for (nr = r->nrs; nr; nr = (struct NotifyRequest *)nr->nr_Reserved[0]) if (noted(r, nr) == n) tell(r, nr);
}
static void freenote(struct Ram *r, struct Note *n)
{
    struct Note **p;
    for (p = &r->notes; *p; p = &(*p)->next) if (*p == n) { *p = n->next; drop(r, n, sizeof(*n)); return; }
}
static void replied(struct Ram *r)
{
    struct Note *n;
    while ((n = (struct Note *)GetMsg(r->back))) {
        struct NotifyRequest *nr = n->nr;
        freenote(r, n);
        if (!nr) continue;
        if (nr->nr_MsgCount) nr->nr_MsgCount--;
        if ((nr->nr_Flags & NRF_MAGIC) && !nr->nr_MsgCount) { nr->nr_Flags &= ~NRF_MAGIC; tell(r, nr); }
    }
}
/* second results of a success that are 3.1's: here, in create() and in relabel() */
static void seen(struct Ram *r, struct NotifyRequest *nr) { if (!r->err && !noted(r, nr)) r->err = ERROR_OBJECT_NOT_FOUND; }
static LONG addnotify(struct Ram *r, struct NotifyRequest *nr)
{
    struct NotifyRequest **p = &r->nrs;
    while (*p) p = (struct NotifyRequest **)&(*p)->nr_Reserved[0];
    *p = nr;
    nr->nr_Reserved[0] = 0;
    nr->nr_MsgCount = 0;
    nr->nr_Flags &= ~NRF_MAGIC;
    if ((nr->nr_Flags & NRF_NOTIFY_INITIAL) && noted(r, nr)) tell(r, nr);
    return DOSTRUE;
}
static LONG remnotify(struct Ram *r, struct NotifyRequest *nr)
{
    struct NotifyRequest **p; struct Note *n, *nx;
    for (p = &r->nrs; *p && *p != nr; p = (struct NotifyRequest **)&(*p)->nr_Reserved[0]) ;
    if (!*p) return DOSTRUE;
    *p = (struct NotifyRequest *)nr->nr_Reserved[0];
    nr->nr_Reserved[0] = 0;
    for (n = r->notes; n; n = nx) {
        nx = n->next;
        if (n->nr != nr) continue;
        n->nr = 0;
        {   /* still waiting at the program's port? Then it goes now */
            struct MsgPort *mp = nr->nr_stuff.nr_Msg.nr_Port; struct Message *q; BOOL there = FALSE;
            Forbid();
            for (q = (struct Message *)mp->mp_MsgList.lh_Head; q->mn_Node.ln_Succ; q = (struct Message *)q->mn_Node.ln_Succ)
                if (q == &n->m.nm_ExecMessage) { Remove((struct Node *)q); there = TRUE; break; }
            Permit();
            if (there) freenote(r, n);
        }
    }
    nr->nr_MsgCount = 0;
    nr->nr_Flags &= ~NRF_MAGIC;
    return DOSTRUE;
}

/* ---- locks ---- */

static BOOL claim(struct Ram *r, struct Entry *n, BOOL excl)
{
    if (n->users < 0 || (excl && n->users)) FAIL(ERROR_OBJECT_IN_USE);
    if (excl) n->users = -1; else n->users++;
    return TRUE;
}
static void release(struct Entry *n) { if (n->users < 0) n->users = 0; else if (n->users) n->users--; }

static LONG newlock(struct Ram *r, struct Entry *n, BOOL excl)
{
    struct Lock *l;
    if (!claim(r, n, excl)) return 0;
    if (!(l = get(r, sizeof(*l)))) { release(n); return 0; }
    l->node = n; l->made = 0;
    l->fl.fl_Key = (LONG)n;
    l->fl.fl_Access = excl ? EXCLUSIVE_LOCK : SHARED_LOCK;
    l->fl.fl_Task = r->port;
    l->fl.fl_Volume = MKBADDR(r->vol);
    return MKBADDR(l);
}
static struct Entry *nodeof(struct Ram *r, LONG lock)
{
    struct Lock *l = BADDR(lock);
    return l ? l->node : r->root;
}
static LONG unlock(struct Ram *r, LONG lock)
{
    struct Lock *l = BADDR(lock);
    if (l && l->made) l->node->prot &= ~FIBF_ARCHIVE;       /* a new drawer is done, as a written file is when it is closed */
    if (l) { release(l->node); drop(r, l, sizeof(*l)); }
    return DOSTRUE;
}

/* ---- file contents ---- */

/* room for this many bytes; what there is no memory for is missing afterwards */
static BOOL grow(struct Ram *r, struct Entry *n, ULONG need)
{
    while (n->room < need) {
        ULONG want = need - n->room, extra = n->room >> 3, size;
        struct Piece *p;
        if (extra > 32768) extra = 32768;
        if (n->room && extra < 1016) extra = 1016;
        size = want > extra ? want : extra;
        if (size > 0x7ffffff0) size = 0x7ffffff0;
        size = ((size + sizeof(*p) + 31) & ~31) - sizeof(*p);
        while (!(p = AllocMem(size + sizeof(*p), MEMF_PUBLIC))) {
            if (size <= 1016) FAIL(ERROR_DISK_FULL);
            size = ((size >> 1) & ~31) + 24;            /* in smaller pieces, then */
        }
        r->used += size + sizeof(*p);
        p->next = 0; p->size = size;
        if (n->last) n->last->next = p; else n->first = p;
        n->last = p;
        n->room += size;
    }
    return TRUE;
}
/* gives back the pieces that no byte below size is in */
static void cut(struct Ram *r, struct Entry *n, ULONG size)
{
    struct Piece *p = n->first, *keep = 0, *x; struct File *f;
    ULONG sum = 0;
    while (p && sum < size) { sum += p->size; keep = p; p = p->next; }
    if (!p) return;
    for (f = n->files; f; f = f->next) f->piece = 0;
    if (keep) keep->next = 0; else n->first = 0;
    n->last = keep; n->room = sum;
    for (; p; p = x) { x = p->next; drop(r, p, p->size + sizeof(*p)); }
}
/* the piece that pos is in; at the end of the last one: that one */
static void seekpiece(struct File *f)
{
    struct Piece *p = f->node->first; ULONG at = f->pos;
    if (f->piece) return;
    while (p && at >= p->size && p->next) { at -= p->size; p = p->next; }
    f->piece = p; f->inpiece = at;
}
/* mem = 0: write zeros */
static void copy(struct Ram *r, struct File *f, UBYTE *mem, ULONG n, BOOL write)
{
    seekpiece(f);
    while (n) {
        ULONG k;
        if (f->inpiece >= f->piece->size) { f->piece = f->piece->next; f->inpiece = 0; }
        k = f->piece->size - f->inpiece;
        if (k > n) k = n;
        if (!mem) { UBYTE *z = DATA(f->piece) + f->inpiece; ULONG i = k; while (i--) *z++ = 0; }
        else if (write) CopyMem(mem, DATA(f->piece) + f->inpiece, k); else CopyMem(DATA(f->piece) + f->inpiece, mem, k);
        if (mem) mem += k;
        n -= k; f->pos += k; f->inpiece += k;
    }
}
static LONG fread(struct Ram *r, struct File *f, UBYTE *mem, LONG n)
{
    ULONG left = f->pos < f->node->size ? f->node->size - f->pos : 0;
    if (n <= 0) return 0;
    if ((ULONG)n > left) n = left;
    if (n) copy(r, f, mem, n, FALSE);
    return n;
}
static LONG fwrite(struct Ram *r, struct File *f, UBYTE *mem, LONG n)
{
    struct Entry *e = f->node; ULONG end = f->pos + n;
    f->wrote = 1;                       /* 0 bytes count, too */
    if (n <= 0) return 0;
    if (end < f->pos || !grow(r, e, end)) { cut(r, e, e->size); r->err = ERROR_DISK_FULL; return -1; }
    copy(r, f, mem, n, TRUE);
    if (e->size < f->pos) e->size = f->pos;
    f->wrote = 1;
    return n;
}
/* the place that an offset and a mode mean, -1 if there is none */
static LONG place(struct File *f, LONG off, LONG mode)
{
    LONG base = mode == OFFSET_BEGINNING ? 0 : mode == OFFSET_CURRENT ? f->pos : f->node->size;
    if (mode < OFFSET_BEGINNING || mode > OFFSET_END) return -1;
    return off >= 0 && base + off < 0 ? -1 : base + off;
}
static LONG fseek(struct Ram *r, struct File *f, LONG off, LONG mode)
{
    LONG to = place(f, off, mode), old = f->pos;
    if (to < 0 || to > f->node->size) { r->err = ERROR_SEEK_ERROR; return -1; }
    if (to != old) {
        /* a step inside the piece needs no search */
        if (f->piece && f->inpiece + (to - old) < f->piece->size) f->inpiece += to - old; else f->piece = 0;
        f->pos = to;
    }
    return old;
}
static LONG fsetsize(struct Ram *r, struct File *f, LONG off, LONG mode)
{
    LONG to = place(f, off, mode); struct Entry *e = f->node; struct File *o;
    if (to < 0) { r->err = ERROR_SEEK_ERROR; return -1; }
    for (o = e->files; o; o = o->next) if (o != f && (ULONG)to < o->pos) to = o->pos;      /* not shorter than where somebody else is */
    if (to > e->size) {
        if (!grow(r, e, to)) { cut(r, e, e->size); r->err = ERROR_DISK_FULL; return -1; }
        f->pos = e->size; f->piece = 0;
        copy(r, f, 0, to - e->size, TRUE);              /* zeros, not what the memory held before */
    } else cut(r, e, to);
    if (to > e->size || f->pos > to) f->pos = to;       /* a longer file: at its end */
    f->piece = 0;
    e->size = to;
    f->wrote = 1;
    return to;
}

/* ---- open, close ---- */

static LONG attach(struct Ram *r, struct FileHandle *fh, struct Entry *n, BOOL excl)      /* n is claimed */
{
    struct File *f = get(r, sizeof(*f));
    if (!f) return 0;
    f->node = n; f->excl = excl;
    f->next = n->files; n->files = f;
    fh->fh_Arg1 = (LONG)f;
    fh->fh_Port = 0;
    return DOSTRUE;
}
static LONG open(struct Ram *r, struct DosPacket *k)
{
    struct FileHandle *fh = BADDR(k->dp_Arg1);
    struct Path p; struct Entry *n; BOOL excl = k->dp_Type == ACTION_FINDOUTPUT, fresh = FALSE;
    if (!bwalk(r, k->dp_Arg2, k->dp_Arg3, &p)) return 0;
    n = p.node;
    if (!n) {
        if (k->dp_Type == ACTION_FINDINPUT) FAIL(ERROR_OBJECT_NOT_FOUND);
        if (!(n = create(r, &p, ST_FILE))) return 0;
        fresh = TRUE;
    }
    /* what is checked first decides which error a program gets: as 3.1 does it */
    if (excl && n->type > 0) FAIL(p.len ? ERROR_OBJECT_EXISTS : ERROR_INVALID_COMPONENT_NAME);
    if (excl && (n->prot & FIBF_DELETE)) FAIL(ERROR_DELETE_PROTECTED);
    if (!claim(r, n, excl)) return 0;
    if (n->type > 0) { release(n); FAIL(ERROR_OBJECT_WRONG_TYPE); }
    if (!attach(r, fh, n, excl)) { release(n); return 0; }
    if (excl && !fresh) {                                               /* listed first and spelled as asked for, as a new one is */
        struct Entry *dir = n->parent;
        if (p.len && p.entry == n) setname(r, n, &p);
        take(n); insert(r, dir, n);
        cut(r, n, 0); n->size = 0; stamp(r, n); stamp(r, dir);
    }
    if (excl || fresh) n->files->wrote = 1;
    if (fresh) changed(r, p.dir);
    return DOSTRUE;
}

static BOOL reclock(struct Ram *r, struct File *f, struct DosPacket *k)
{
    struct Rec *q; ULONG off = k->dp_Arg2, len = k->dp_Arg3; BOOL sh = (k->dp_Arg4 & 2) != 0;
    for (q = f->node->recs; q; q = q->next)
        if (q->file != f && !(sh && q->shared) && q->off < off + len && off < q->off + q->len) FAIL(ERROR_LOCK_COLLISION);
    if (!(q = get(r, sizeof(*q)))) return FALSE;
    q->file = f; q->off = off; q->len = len; q->shared = sh;
    q->next = f->node->recs; f->node->recs = q;
    return TRUE;
}
static void answer(struct Ram *r, struct DosPacket *k, LONG r1, LONG r2)
{
    struct MsgPort *to = k->dp_Port;
    k->dp_Res1 = r1; k->dp_Res2 = r2;
    k->dp_Port = r->port;
    k->dp_Link->mn_Node.ln_Name = (char *)k;
    PutMsg(to, k->dp_Link);
}
static LONG now(struct Ram *r)          /* 1/50 s since midnight */
{
    struct DateStamp d;
    DateStamp(&d);
    return (UWORD)d.ds_Minute * (UWORD)3000 + d.ds_Tick;
}
/* those who wait for a record: again */
static void retry(struct Ram *r)
{
    struct Wait **p = &r->waits, *w;
    while ((w = *p)) {
        LONG gone = now(r) - w->from;
        BOOL ok = reclock(r, (struct File *)w->pkt->dp_Arg1, w->pkt);
        if (gone < 0) gone += 1440L * 3000;
        if (ok || gone >= w->ticks) {
            *p = w->next;
            answer(r, w->pkt, ok ? DOSTRUE : DOSFALSE, ok ? 0 : ERROR_LOCK_TIMEOUT);
            drop(r, w, sizeof(*w));
        } else p = &w->next;
    }
}
static void tick(struct Ram *r)
{
    if (r->ticking || !r->waits || !r->timer) return;
    r->timer->tr_node.io_Command = TR_ADDREQUEST;
    r->timer->tr_time.tv_secs = 0;
    r->timer->tr_time.tv_micro = 20000;
    SendIO(&r->timer->tr_node);
    r->ticking = 1;
}
static LONG freerec(struct Ram *r, struct File *f, ULONG off, ULONG len)
{
    struct Rec **p, *q;
    for (p = &f->node->recs; (q = *p); p = &q->next)
        if (q->file == f && q->off == off && q->len == len) { *p = q->next; drop(r, q, sizeof(*q)); retry(r); return DOSTRUE; }
    FAIL(ERROR_RECORD_NOT_LOCKED);
}
static LONG close(struct Ram *r, struct File *f)
{
    struct Entry *n = f->node; struct File **p; struct Rec **q, *x; struct Wait **w, *y; BOOL recs = FALSE;
    for (p = &n->files; *p && *p != f; p = &(*p)->next) ;
    if (*p) *p = f->next;
    for (w = &r->waits; (y = *w); )
        if ((struct File *)y->pkt->dp_Arg1 == f) { *w = y->next; answer(r, y->pkt, DOSFALSE, ERROR_LOCK_TIMEOUT); drop(r, y, sizeof(*y)); } else w = &y->next;
    for (q = &n->recs; (x = *q); ) if (x->file == f) { *q = x->next; drop(r, x, sizeof(*x)); recs = TRUE; } else q = &x->next;
    release(n);
    if (f->wrote) { n->prot &= ~FIBF_ARCHIVE; stamp(r, n); }
    if (f->wrote) changed(r, n);
    drop(r, f, sizeof(*f));
    if (recs) retry(r);
    return DOSTRUE;
}

/* ---- delete, rename, links ---- */

static void setcomment(struct Ram *r, struct Entry *n, UBYTE *mem)
{
    if (n->comment) drop(r, n->comment, n->comment[0] + 2);
    n->comment = mem;
}
static void unlist(struct Entry *l)                                      /* link l off its target's list */
{
    struct Entry **p;
    for (p = &l->target->links; *p; p = &(*p)->nextlink) if (*p == l) { *p = l->nextlink; return; }
}
static LONG delete(struct Ram *r, LONG lock, LONG name)
{
    struct Path p; struct Entry *e, *n, *dir, *c;
    if (!must(r, lock, name, &p)) return 0;
    e = p.entry; n = p.node;
    if (n == r->root || (e == n && n->child && !n->links)) FAIL(ERROR_DIRECTORY_NOT_EMPTY);
    if (e == n && (n->prot & FIBF_DELETE)) FAIL(ERROR_DELETE_PROTECTED);        /* a hard link goes, whatever its target says */
    if (n->users) FAIL(ERROR_OBJECT_IN_USE);
    changed(r, n);
    dir = e->parent;
    if (e != n) unlist(e);
    else if ((c = n->links)) {                                          /* the newest link becomes the thing itself */
        struct Entry *l;
        c->target = 0;
        c->links = c->nextlink; c->nextlink = 0;
        for (l = c->links; l; l = l->nextlink) l->target = c;
        c->type = n->type; c->date = n->date; c->prot = n->prot; c->comment = n->comment; n->comment = 0;
        c->size = n->size; c->room = n->room; c->first = n->first; c->last = n->last; n->first = n->last = 0;
        c->child = n->child;
        for (l = c->child; l; l = l->next) l->parent = c;
    } else cut(r, n, 0);
    take(e);
    setcomment(r, e, 0);
    drop(r, e, sizeof(*e));
    stamp(r, dir);
    return DOSTRUE;
}
static LONG rename(struct Ram *r, struct DosPacket *k)
{
    struct Path a, b; struct Entry *e, *x;
    if (!must(r, k->dp_Arg1, k->dp_Arg2, &a)) return 0;
    e = a.entry;
    if (!a.len) FAIL(e->type < 0 ? ERROR_OBJECT_WRONG_TYPE : ERROR_OBJECT_NOT_FOUND);
    if (!bwalk(r, k->dp_Arg3, k->dp_Arg4, &b)) return 0;
    if (b.entry && b.entry != e && b.len) FAIL(ERROR_OBJECT_EXISTS);
    if (a.node->users < 0) FAIL(ERROR_OBJECT_IN_USE);
    for (x = b.len ? b.dir : b.node->parent; x; x = x->parent) if (x == e) FAIL(ERROR_OBJECT_IN_USE);
    if (!goodname(r, &b)) return 0;
    changed(r, a.node);
    stamp(r, e->parent);
    take(e);
    setname(r, e, &b);
    insert(r, b.dir, e);
    stamp(r, b.dir);
    changed(r, a.node);
    return DOSTRUE;
}
static LONG makelink(struct Ram *r, struct DosPacket *k)
{
    struct Path p; struct Entry *e, *to;
    if (k->dp_Arg4 != LINK_HARD) FAIL(ERROR_NOT_IMPLEMENTED);
    if (!bwalk(r, k->dp_Arg1, k->dp_Arg2, &p)) return 0;
    if (p.entry) FAIL(ERROR_OBJECT_EXISTS);
    if (k->dp_Arg3 && ((struct FileLock *)BADDR(k->dp_Arg3))->fl_Task != r->port) FAIL(ERROR_INVALID_LOCK);     /* of another file system */
    to = nodeof(r, k->dp_Arg3);
    if (!(e = create(r, &p, to->type))) return 0;
    e->target = to;
    e->nextlink = to->links; to->links = e;
    changed(r, p.dir);
    return DOSTRUE;
}

/* ---- looking ---- */

static ULONG blocks(struct Entry *n) { return n->type > 0 ? 1 : (n->size >> 10) + 1; }

static LONG fillfib(struct Ram *r, struct FileInfoBlock *b, struct Entry *e)
{
    struct Entry *n = e->target ? e->target : e; LONG i;
    b->fib_DirEntryType = b->fib_EntryType = e->target ? (n->type > 0 ? ST_LINKDIR : ST_LINKFILE) : n->type;
    for (i = 0; i <= e->name[0] + 1; i++) b->fib_FileName[i] = e->name[i];
    b->fib_Protection = n->prot;
    b->fib_Size = n->size;
    b->fib_NumBlocks = blocks(n);
    b->fib_Date = n->date;
    b->fib_OwnerUID = b->fib_OwnerGID = 0;
    if (n->comment) for (i = 0; i <= n->comment[0] + 1; i++) b->fib_Comment[i] = n->comment[i];
    else b->fib_Comment[0] = b->fib_Comment[1] = 0;
    return DOSTRUE;
}
/* the entry after the one with this number: the list is newest first */
static struct Entry *after(struct Entry *dir, ULONG seq)
{
    struct Entry *e = dir->scan;
    if (!e || e->seq != seq) for (e = dir->child; e && e->seq >= seq; e = e->next) ;
    else e = e->next;
    return e;
}
static LONG examine(struct Ram *r, struct FileInfoBlock *b, struct Entry *n)
{
    fillfib(r, b, n);
    b->fib_DiskKey = -1;                                                /* before the first */
    return DOSTRUE;
}
static LONG exnext(struct Ram *r, struct FileInfoBlock *b, struct Entry *dir)
{
    struct Entry *e;
    if (dir->type < 0) FAIL(ERROR_OBJECT_WRONG_TYPE);
    if (!(e = after(dir, b->fib_DiskKey))) FAIL(ERROR_NO_MORE_ENTRIES);
    fillfib(r, b, e);
    b->fib_DiskKey = e->seq;
    dir->scan = e;
    return DOSTRUE;
}
static UBYTE *text(UBYTE *to, const UBYTE *s, LONG n) { while (n--) *to++ = *s++; *to = 0; return to + 1; }

static LONG exall(struct Ram *r, struct DosPacket *k)
{
    struct Entry *dir = nodeof(r, k->dp_Arg1), *e; UBYTE *p = (UBYTE *)k->dp_Arg2, *end = p + k->dp_Arg3;
    LONG type = k->dp_Arg4; struct ExAllControl *c = (struct ExAllControl *)k->dp_Arg5; struct ExAllData *d, *last = 0; ULONG key;
    static const UBYTE sizes[] = { 0, 8, 12, 16, 20, 32, 36 };
    c->eac_Entries = 0;
    if (dir->type < 0) FAIL(ERROR_OBJECT_WRONG_TYPE);
    if (type < ED_NAME || type > ED_COMMENT) FAIL(ERROR_BAD_NUMBER);
    key = c->eac_LastKey ? c->eac_LastKey : ~0UL;
    for (e = after(dir, key); e; key = e->seq, e = e->next) {
        struct Entry *n = e->target ? e->target : e; LONG cl = n->comment ? n->comment[0] : 0;
        ULONG need = sizes[type] + e->name[0] + 1 + (type >= ED_COMMENT ? cl + 1 : 0);
        if (c->eac_MatchString && !MatchPatternNoCase(c->eac_MatchString, e->name + 1)) continue;
        need = (need + 3) & ~3;
        if (p + need > end) { c->eac_LastKey = key; dir->scan = e->prev; return DOSTRUE; }
        d = (struct ExAllData *)p;
        d->ed_Next = 0;
        d->ed_Name = p + sizes[type];
        if (type >= ED_TYPE) d->ed_Type = e->target ? (n->type > 0 ? ST_LINKDIR : ST_LINKFILE) : n->type;
        if (type >= ED_SIZE) d->ed_Size = n->size;
        if (type >= ED_PROTECTION) d->ed_Prot = n->prot;
        if (type >= ED_DATE) { d->ed_Days = n->date.ds_Days; d->ed_Mins = n->date.ds_Minute; d->ed_Ticks = n->date.ds_Tick; }
        {
            UBYTE *t = text(d->ed_Name, e->name + 1, e->name[0]);
            if (type >= ED_COMMENT) { d->ed_Comment = t; text(t, n->comment ? n->comment + 1 : t, cl); }
        }
        if (c->eac_MatchFunc && !k_hook(c->eac_MatchFunc, &type, d)) continue;
        if (last) last->ed_Next = d;
        last = d;
        c->eac_Entries++;
        p += need;
    }
    FAIL(ERROR_NO_MORE_ENTRIES);
}
static LONG diskinfo(struct Ram *r, struct InfoData *i)
{
    i->id_NumSoftErrors = 0;
    i->id_UnitNumber = -1;
    i->id_DiskState = ID_VALIDATED;
    i->id_NumBlocks = i->id_NumBlocksUsed = (r->used + 1023) >> 10;     /* always full, like 3.1: programs know that of RAM: */
    i->id_BytesPerBlock = 1024;
    i->id_DiskType = ID_DOS_DISK;
    i->id_VolumeNode = MKBADDR(r->vol);
    i->id_InUse = 0;
    return DOSTRUE;
}
static LONG relabel(struct Ram *r, UBYTE *b)
{
    LONG i, n = b[0] > NAMELEN ? NAMELEN : b[0]; UBYTE *m = AllocMem(NAMELEN + 2, MEMF_PUBLIC | MEMF_CLEAR);
    if (!m) FAIL(ERROR_NO_FREE_STORE);
    if (!AttemptLockDosList(LDF_VOLUMES | LDF_WRITE)) { FreeMem(m, NAMELEN + 2); FAIL(ERROR_OBJECT_IN_USE); }
    r->root->name[0] = m[0] = n;
    for (i = 0; i < n; i++) r->root->name[i + 1] = m[i + 1] = b[i + 1];
    r->root->name[n + 1] = 0;
    r->vol->dl_Name = MKBADDR(m);
    UnLockDosList(LDF_VOLUMES | LDF_WRITE);
    if (r->label) FreeMem(r->label, NAMELEN + 2);       /* the first name belongs to dos.library */
    r->label = m;
    r->err = ERROR_INVALID_COMPONENT_NAME;
    return DOSTRUE;
}
static LONG changemode(struct Ram *r, struct DosPacket *k)
{
    struct Entry *n; struct Lock *l = 0; struct File *f = 0; BOOL excl = k->dp_Arg3 == EXCLUSIVE_LOCK || k->dp_Arg3 == MODE_NEWFILE;
    if (k->dp_Arg1 == CHANGE_LOCK) { l = BADDR(k->dp_Arg2); if (!l) FAIL(ERROR_OBJECT_WRONG_TYPE); n = l->node; }
    else if (k->dp_Arg1 == CHANGE_FH) { f = (struct File *)((struct FileHandle *)BADDR(k->dp_Arg2))->fh_Arg1; n = f->node; }
    else FAIL(ERROR_OBJECT_WRONG_TYPE);
    if (excl && n->users != -1 && n->users != 1) FAIL(ERROR_OBJECT_IN_USE);
    if (excl) n->users = -1; else if (n->users < 0) n->users = 1;
    if (l) l->fl.fl_Access = excl ? EXCLUSIVE_LOCK : SHARED_LOCK;
    if (f) f->excl = excl;
    return DOSTRUE;
}

/* ---- packets ---- */

/* FALSE: no answer yet */
static BOOL packet(struct Ram *r, struct DosPacket *k)
{
    LONG a1 = k->dp_Arg1, a2 = k->dp_Arg2, a3 = k->dp_Arg3, a4 = k->dp_Arg4, res = 0;
    struct Path p; struct Entry *n; struct File *f = (struct File *)a1;
    r->err = 0;
    switch (k->dp_Type) {
    case ACTION_READ: res = fread(r, f, (UBYTE *)a2, a3); break;
    case ACTION_WRITE: res = fwrite(r, f, (UBYTE *)a2, a3); break;
    case ACTION_SEEK: res = fseek(r, f, a2, a3); break;
    case ACTION_SET_FILE_SIZE: res = fsetsize(r, f, a2, a3); break;
    case ACTION_FINDINPUT: case ACTION_FINDOUTPUT: case ACTION_FINDUPDATE: res = open(r, k); break;
    case ACTION_END: res = close(r, f); break;
    case ACTION_LOCATE_OBJECT: if ((n = must(r, a1, a2, &p))) res = newlock(r, n, a3 == EXCLUSIVE_LOCK); break;
    case ACTION_COPY_DIR: res = newlock(r, nodeof(r, a1), FALSE); break;
    case ACTION_FREE_LOCK: res = unlock(r, a1); break;
    case ACTION_PARENT: n = nodeof(r, a1); if (n->parent) res = newlock(r, n->parent, FALSE); break;
    case ACTION_SAME_LOCK: res = nodeof(r, a1) == nodeof(r, a2) ? 1 : 0; break;
    case ACTION_EXAMINE_OBJECT: res = examine(r, BADDR(a2), nodeof(r, a1)); break;
    case ACTION_EXAMINE_NEXT: res = exnext(r, BADDR(a2), nodeof(r, a1)); break;
    case ACTION_EXAMINE_FH: res = examine(r, BADDR(a2), f->node); break;
    case ACTION_EXAMINE_ALL: res = exall(r, k); break;
    case ACTION_COPY_DIR_FH: res = newlock(r, f->node, FALSE); break;
    case ACTION_PARENT_FH: res = newlock(r, f->node->parent, FALSE); break;
    case ACTION_FH_FROM_LOCK:
        if (!a2 || nodeof(r, a2)->type > 0) { r->err = ERROR_OBJECT_WRONG_TYPE; break; }
        if ((res = attach(r, BADDR(a1), nodeof(r, a2), nodeof(r, a2)->users < 0))) drop(r, BADDR(a2), sizeof(struct Lock));     /* the claim goes along */
        break;
    case ACTION_CREATE_DIR:
        if (!bwalk(r, a1, a2, &p)) break;
        if (!p.len) { r->err = ERROR_INVALID_COMPONENT_NAME; break; }
        if (p.entry) { r->err = ERROR_OBJECT_EXISTS; break; }
        if (!(n = create(r, &p, ST_USERDIR))) break;
        if ((res = newlock(r, n, TRUE))) ((struct Lock *)BADDR(res))->made = 1;
        changed(r, p.dir);
        break;
    case ACTION_DELETE_OBJECT: res = delete(r, a1, a2); break;
    case ACTION_RENAME_OBJECT: res = rename(r, k); break;
    case ACTION_MAKE_LINK: res = makelink(r, k); break;
    case ACTION_READ_LINK: r->err = ERROR_NOT_IMPLEMENTED; break;
    case ACTION_SET_PROTECT: case ACTION_SET_COMMENT: case ACTION_SET_DATE:
        if (!(n = must(r, a2, a3, &p))) break;
        if (n == r->root) { r->err = ERROR_OBJECT_WRONG_TYPE; break; }
        if (k->dp_Type == ACTION_SET_PROTECT) n->prot = a4;
        else if (k->dp_Type == ACTION_SET_DATE) { n->date = *(struct DateStamp *)a4; changed(r, n); }
        else {
            UBYTE *c = BADDR(a4), *m = 0; LONG i;
            if (c[0] > COMMLEN) { r->err = ERROR_COMMENT_TOO_BIG; break; }
            if (c[0]) {
                if (!(m = get(r, c[0] + 2))) break;
                for (i = 0; i <= c[0]; i++) m[i] = c[i];
            }
            setcomment(r, n, m);
        }
        res = DOSTRUE;
        break;
    case ACTION_CHANGE_MODE: res = changemode(r, k); break;
    case ACTION_LOCK_RECORD:
        if (reclock(r, f, k)) { res = DOSTRUE; break; }
        if (r->err == ERROR_LOCK_COLLISION && !(a4 & 1)) {
            struct Wait *w;
            r->err = ERROR_LOCK_TIMEOUT;
            if (k->dp_Arg5 && r->timer && (w = get(r, sizeof(*w)))) {
                w->pkt = k; w->ticks = k->dp_Arg5; w->from = now(r);
                if (w->ticks < 0) w->ticks = 0x7fffffff;
                w->next = r->waits; r->waits = w;
                tick(r);
                return FALSE;
            }
        }
        break;
    case ACTION_FREE_RECORD: res = freerec(r, f, a2, a3); break;
    case ACTION_ADD_NOTIFY: res = addnotify(r, (struct NotifyRequest *)a1); seen(r, (struct NotifyRequest *)a1); break;
    case ACTION_REMOVE_NOTIFY: res = remnotify(r, (struct NotifyRequest *)a1); seen(r, (struct NotifyRequest *)a1); break;
    case ACTION_DISK_INFO: res = diskinfo(r, BADDR(a1)); break;
    case ACTION_INFO: res = diskinfo(r, BADDR(a2)); break;
    case ACTION_RENAME_DISK: res = relabel(r, BADDR(a1)); break;
    case ACTION_CURRENT_VOLUME: res = MKBADDR(r->vol); break;
    case ACTION_IS_FILESYSTEM: case ACTION_FLUSH: res = DOSTRUE; break;
    default: r->err = ERROR_ACTION_NOT_KNOWN;
    }
    answer(r, k, res, r->err);
    return TRUE;
}

static BOOL setup(struct Ram *r)
{
    struct Path p; LONG i;
    if (!(r->dos = (struct DosLibrary *)OpenLibrary(k_dosname, 37))) return FALSE;
    if (!(r->util = OpenLibrary(k_utilname, 37))) return FALSE;
    for (i = 0; i < 256; i++) r->upper[i] = ToUpper(i);
    if (!(r->back = CreateMsgPort()) || !(r->tport = CreateMsgPort())) return FALSE;
    if ((r->timer = (struct timerequest *)CreateIORequest(r->tport, sizeof(struct timerequest)))
        && OpenDevice(k_timername, UNIT_VBLANK, &r->timer->tr_node, 0)) { DeleteIORequest(&r->timer->tr_node); r->timer = 0; }
    if (!(r->root = get(r, sizeof(struct Entry)))) return FALSE;
    p.leaf = (const UBYTE *)k_volname; p.len = length(p.leaf);
    setname(r, r->root, &p);
    r->root->type = ST_USERDIR;
    stamp(r, r->root);
    if (!(r->vol = (struct DeviceList *)MakeDosEntry((STRPTR)k_volname, DLT_VOLUME))) return FALSE;
    r->vol->dl_Task = r->port;
    r->vol->dl_VolumeDate = r->root->date;
    r->vol->dl_DiskType = ID_DOS_DISK;
    return TRUE;
}

void k_main(void)
{
    struct ExecBase *sys = *(struct ExecBase **)4;
    struct Ram *r; struct DosPacket *k; struct Message *m; struct DeviceNode *dn; struct Process *me; BOOL in;
#undef SysBase
#define SysBase sys
    me = (struct Process *)FindTask(0);
    WaitPort(&me->pr_MsgPort);
    m = GetMsg(&me->pr_MsgPort);
    k = (struct DosPacket *)m->mn_Node.ln_Name;
    r = AllocMem(sizeof(*r), MEMF_PUBLIC | MEMF_CLEAR);
#undef SysBase
#define SysBase (r->sys)
    if (r) { r->sys = sys; r->port = &me->pr_MsgPort; }
    if (!r || !setup(r)) {
        struct Ram t;                       /* no memory at the start: whatever was made stays, nothing works anyway */
        if (!r) { r = &t; r->sys = sys; r->port = &me->pr_MsgPort; }
        answer(r, k, DOSFALSE, ERROR_NO_FREE_STORE);
        return;
    }
    dn = BADDR(k->dp_Arg3);
    dn->dn_Task = r->port;
    /* the volume. Somebody else may hold the list, perhaps while waiting for us: then answer first */
    in = AttemptLockDosList(LDF_VOLUMES | LDF_WRITE) != 0;
    if (in) { AddDosEntry((struct DosList *)r->vol); UnLockDosList(LDF_VOLUMES | LDF_WRITE); }
    answer(r, k, DOSTRUE, 0);
    if (!in) AddDosEntry((struct DosList *)r->vol);
    for (;;) {
        ULONG b = 1UL << r->back->mp_SigBit, t = 1UL << r->tport->mp_SigBit, s = Wait((1UL << r->port->mp_SigBit) | b | t);
        if (s & b) replied(r);
        if ((s & t) && r->ticking && GetMsg(r->tport)) { r->ticking = 0; retry(r); tick(r); }
        while ((m = GetMsg(r->port))) packet(r, (struct DosPacket *)m->mn_Node.ln_Name);
    }
}
