/* SPDX-License-Identifier: MPL-2.0 */
/* The disk file system for OpenKick: DOS\0 to DOS\7 (OFS and FFS, international names, directory cache, long names).
 *
 * Answers like 3.1's `filesystem` 40.1 (tests/fscmp.c sends the same packets to both); docs/filesystem.md lists where it does not.
 * One process for each drive or partition; no global variables, this runs in the ROM.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/errors.h>
#include <exec/interrupts.h>
#include <devices/trackdisk.h>
#include <devices/timer.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <dos/notify.h>
#include <stddef.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/dosasl.h>
#include <dos/exall.h>
#include <utility/hooks.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>

#ifndef ERROR_DISK_NOT_VALIDATED
#define ERROR_DISK_NOT_VALIDATED 213
#endif

extern const char k_dosname[];
extern LONG k_hook(struct Hook *h, APTR object, APTR message);
extern void k_changed(void);

#define NAMELEN 30              /* of a disk; and of what is on it, but for DOS\6 and DOS\7: g->most */
#define LONGLEN 106
#define T_HEADER 2
#define T_DATA 8                /* OFS */
#define T_LIST 16
#define T_DIRCACHE 33
#define T_COMMENT 64            /* long names: a comment that does not fit behind the name. Long word 2: whose, BSTR from 6 on */

/* ---- blocks, as long words; the fields at the end are counted from there ---- */
#define B_TYPE 0
#define B_KEY 1
#define B_COUNT 2               /* file: how many of the table are used */
#define B_NEXTDATA 4            /* OFS data */
#define B_TABLE 6
#define E(b, n) ((b)[g->longs - (n)])
#define E_OWNER 49
#define E_PROT 48
#define E_SIZE 47
#define E_COMMENT 46            /* BSTR */
#define E_BMPAGES 49            /* root: 25 of them */
#define E_BMEXT 24
#define E_VALID 50              /* root: not 0, the bitmap is right. ~0 usually, 1.3's Format writes 1 */
#define E_ALTERED 10            /* root: date of the last change of the disk */
#define E_LINK 10               /* hard links and what they stand for: the next link */
#define E_DATE 23
#define E_NAME 20               /* BSTR */
#define E_CREATED 7             /* root */
#define E_REAL 11               /* hard link: what it stands for */
#define E_CHAIN 4
#define E_PARENT 3
#define E_EXT 2                 /* file: next list; drawer: directory cache */
#define E_SEC 1
/* DOS\6 and DOS\7, not the root: name and comment, two BSTRs, share 112 bytes, and the date has moved */
#define L_BOTH 46
#define L_BYTES 112
#define L_NOTE 18               /* the block with the comment */
#define L_DATE 15

struct Buf {                    /* one block of the disk in memory */
    struct Buf *next, *prev;    /* the one used last is first */
    struct Buf *chain;
    ULONG block;                /* ~0: nothing in it */
    ULONG checked;              /* the type that it was found to be right for */
    ULONG *data;
    UBYTE dirty;                /* to be written: RAW as it is, SUM or MAP with a sum; NEW: nothing on the disk points to it yet, goes first */
    UBYTE written;              /* only inside flushto() */
};
#define RAW 1
#define SUM 2                   /* the checksum is long word 5 */
#define MAP 3                   /* bitmap: long word 0 */
#define NEW 4
#define HASH 64
#define AHEAD 8                 /* blocks in one request, if they come from the buffers: on a floppy a whole track instead */

#define STAGE 128               /* hard disks: pieces of small files wait here, so that several files go to the disk in one request, from the front to the back */

struct Held {                   /* a file or drawer that somebody holds */
    struct Held *next;
    ULONG key;
    LONG users;                 /* -1: one, exclusive */
    ULONG size;                 /* of an open file */
    ULONG gen;                  /* one more each time that the file gets shorter */
    BOOL changed;               /* size and date are not in the header yet */
    struct Rec *recs;           /* parts of it that are locked */
};

#define MAGIC 0x4f4b4c4b
struct Lock {                   /* fl_Link chains those of a volume, in the drive (g->locks) or not (dol_LockList): the next drive that gets the disk takes them all */
    struct FileLock fl;
    ULONG magic;                /* one of ours, not of another file system */
    struct Held *node;
    BOOL file;                  /* the beginning of a struct File */
    ULONG *heads;               /* listing: for each hash chain the block that comes next; directory cache: block and place */
    BOOL listing;
};

#define EXTS 32
struct File {
    struct Lock l;
    ULONG pos, last;            /* last: where the last read ended */
    LONG type; BOOL hidden;     /* hidden: nobody may read it; 3.1 opens it all the same */
    BOOL wrote;                 /* those who watch the file are told when this one is closed */
    ULONG gen;                  /* as in the node, or what follows is out of date */
    ULONG listno, list;         /* the list block that was used last, and its number; 0 is the header */
    ULONG stride, known, exts[EXTS];    /* exts[i]: list block number i * stride, so that a jump in a large file does not begin at the front */
};

struct Rec {                    /* a locked part of a file, or somebody who waits for one (g->waits, in the order they came) */
    struct Rec *next;
    struct Held *node; struct File *f;
    ULONG from, to; BOOL alone;
    struct DosPacket *k; struct timerequest t;
};
struct Watch {                  /* somebody wants to know when a file or drawer changes */
    struct Watch *next;
    struct NotifyRequest *rq;
    ULONG key;                  /* what the name stands for now; 0: nothing, or another disk */
    ULONG date[3];              /* when its disk was formatted */
    UWORD out; BOOL again;      /* messages that were not answered yet; one more when they are */
};
struct Note { struct NotifyMessage m; struct Watch *w; struct Note *next; };

#define GONE 12
struct Change { struct Task *task; ULONG sig; };

struct G {
    struct ExecBase *sys; struct DosLibrary *dos;
    struct MsgPort *port, *iport;
    struct DeviceNode *dn; struct FileSysStartupMsg *fssm; struct DosEnvec *env;
    struct IOExtTD *io, *chg; struct Interrupt is; struct Change change;
    struct timerequest *timer; struct MsgPort *tport; BOOL motor, ticking;     /* the motor runs; the timer does */
    struct DeviceList *vol; BOOL listed;        /* listed: the volume is in the list of dos.library */
    ULONG size, longs, shift, table;            /* a block: bytes, long words, 1 << shift bytes; entries of its table */
    ULONG odd;                                  /* bytes from block number first of the drive to where the partition really begins */
    ULONG first, total, reserved, root;         /* the partition's first block; blocks in it */
    ULONG payload;                              /* bytes of a file in a data block */
    UWORD wide; BOOL wideknown;                 /* the command to read beyond 4 GB */
    ULONG mask, maxt, row;                      /* row: AHEAD, or the blocks of a floppy's track; requests end where one ends */
    LONG err;
    ULONG type;                                 /* DOS\n, or what else the drive holds */
    LONG used;                                  /* blocks in use, -1: not counted yet */
    BOOL ok, ffs, intl, cached, lng, foreign; LONG most;        /* foreign: a disk, but none of ours */ LONG inhibit;
    ULONG *ahead, aheadat, aheadn;              /* blocks of a file that is read in small pieces, on store */
    ULONG *stage, stageat, stagen; UBYTE staged[STAGE];     /* blocks from stageat on, those marked are here; what is missing between them is in the buffers */
    LONG nbufs; struct Buf *head, *tail, *hash[HASH];
    struct Held *nodes; BPTR locks;
    /* writing */
    ULONG ndirty, rootsum;                      /* rootsum: checksum of the root as it is on the disk */
    ULONG gone[GONE][2]; UWORD ngone;           /* freed since everything was on the disk last: from, to. The disk still points to them */
    BOOL changing;                              /* the disk says that its bitmap is not right; until finish() */
    BOOL lost;                                  /* the user gave up on a block: it stays that way */
    BOOL prot, soft; LONG softkey;              /* write protected: by the disk; by a program */
    ULONG roll;                                 /* where the search for a free block goes on */
    ULONG *bmkey, pages; UWORD *bmfree;         /* blocks of the bitmap, and how many bits of each are free */
    UWORD busy, late;                           /* packets since the last tick; ticks without a rest */
    /* a disk that was not finished: the bitmap is made anew */
    struct Rec *waits; BOOL waiting;            /* waiting: this packet is answered later */
    struct Watch *watches; struct Note *notes; struct MsgPort *nport;
    ULONG ev[3][2]; UWORD nev, names;           /* what this packet has changed: entry and drawer; names: 1 a new file, 2 anything */
    ULONG *map, cdir, cslot, ckey, clist, cfile, cblocks, clast; BOOL bad, quiet, recache;
    struct IOStdReq said[2]; struct InputEvent event[2];         /* a disk is gone, a disk is there */
};
#define SysBase (g->sys)
#define DOSBase (g->dos)

static LONG fail(struct G *g, LONG err) { g->err = err; return 0; }
#define FAIL(e) return fail(g, e)
#define NONE(e) do { g->err = e; return 0; } while (0)       /* the same where a pointer is wanted */

static void bstring(UBYTE *to, const UBYTE *from, ULONG max);
static void copy(void *to, const void *from, ULONG n)
{
    UBYTE *t = to; const UBYTE *f = from;
    if (!(((ULONG)t | (ULONG)f) & 1)) { for (; n >= 4; n -= 4, t += 4, f += 4) *(ULONG *)t = *(ULONG *)f; }
    while (n--) *t++ = *f++;
}

/* ---- the device ---- */

static LONG doio(struct G *g, UWORD cmd, APTR data, ULONG len, ULONG off)
{
    struct IOStdReq *io = &g->io->iotd_Req;
    io->io_Command = cmd; io->io_Data = data; io->io_Length = len; io->io_Offset = off; io->io_Flags = 0;
    return DoIO((struct IORequest *)io);
}
/* Beyond 4 GB: the commands for it, as new style devices (NSD) or as TD64 has them; 0: the drive has neither. Asked once, and only if the partition goes that far:
   other drivers may not know the question */
static UWORD wide(struct G *g)
{
    struct { ULONG kind, size; UWORD type, sub; UWORD *cmds; } q; UWORD *c;
    if (g->wideknown) return g->wide;
    g->wideknown = TRUE; q.kind = q.size = 0; q.cmds = 0;
    if (!doio(g, 0x4000, &q, sizeof(q), 0) && q.size >= sizeof(q) && q.size == g->io->iotd_Req.io_Actual && q.cmds)       /* NSCMD_DEVICEQUERY */
        for (c = q.cmds; *c; c++) if (*c == 0xC000) return g->wide = 0xC000;           /* NSCMD_TD_READ64, _WRITE64 */
    g->io->iotd_Req.io_Actual = 0;
    if (!doio(g, 24, g->tail->data, 0, 0)) g->wide = 24;                                /* TD_READ64, _WRITE64: nothing to read, but known */
    return g->wide;
}
/* a partition that goes over 4 GB on a drive that does not: what lies before can be read, nothing is written */
static BOOL narrow(struct G *g) { return g->first + g->total + (g->odd != 0) > 1UL << (32 - g->shift) && !wide(g); }
/* n blocks from the partition's block b on */
static LONG blockio(struct G *g, UWORD cmd, APTR data, ULONG n, ULONG b)
{
    ULONG at = g->first + b;
    if (at + n + (g->odd != 0) > 1UL << (32 - g->shift)) {
        if (!wide(g)) return IOERR_NOCMD;
        cmd = g->wide + (cmd == CMD_WRITE); g->io->iotd_Req.io_Actual = at >> (32 - g->shift);
    }
    return doio(g, cmd, data, n << g->shift, (at << g->shift) + g->odd);
}
/* is the disk in the drive the one that we work on, as we left it? */
static BOOL same(struct G *g)
{
    ULONG *b; BOOL r = FALSE;
    if (doio(g, TD_CHANGESTATE, 0, 0, 0) || g->io->iotd_Req.io_Actual) return FALSE;
    if (!(b = AllocMem(g->size, g->env->de_TableSize >= DE_BUFMEMTYPE ? g->env->de_BufMemType | MEMF_PUBLIC : MEMF_PUBLIC))) return FALSE;
    if (!blockio(g, CMD_READ, b, 1, g->root)) r = b[5] == g->rootsum && b[B_TYPE] == T_HEADER;
    FreeMem(b, g->size);
    return r;
}
/* a requester of dos.library: it needs more stack than all the rest of us */
struct Ask { struct G *g; LONG n; struct EasyStruct *e; ULONG *a; struct Library *IntuitionBase; };
extern LONG k_ask(LONG (*f)(struct Ask *), struct Ask *a);
static LONG report(struct Ask *a) { struct G *g = a->g; return ErrorReport(a->n, REPORT_VOLUME, (LONG)g->vol, g->port); }
static BOOL gaveup(struct G *g, LONG n) { struct Ask a; a.g = g; a.n = n; return k_ask(report, &a) != 0; }
/* the disk was taken out with changes that are not on it yet */
static BOOL bringback(struct G *g)
{
    if (!g->vol) return FALSE;
    for (;;) {
        SetSignal(0, g->change.sig);
        if (same(g)) return TRUE;
        if (gaveup(g, ERROR_DEVICE_NOT_MOUNTED)) { g->lost = TRUE; SetSignal(g->change.sig, g->change.sig); return FALSE; }
    }
}
/* blocks from or to the disk. Asks the user, as 3.1 does, and tries again as long as wanted */
static BOOL stageout(struct G *g);
static BOOL transfer(struct G *g, UWORD cmd, ULONG block, ULONG n, void *to)
{
    UBYTE *p = to; ULONG most = g->maxt >> g->shift;
    if (!most) most = 1;
    if (g->stagen && block < g->stageat + g->stagen && block + n > g->stageat && !stageout(g)) return FALSE;       /* not past what waits */
    g->motor = TRUE;
    if (block < g->reserved && block && !g->inhibit || block >= g->total || n > g->total - block) FAIL(ERROR_SEEK_ERROR);
    while (n) {
        ULONG k = n < most ? n : most;
        if (g->first + block + k + (g->odd != 0) > 1UL << (32 - g->shift) && !wide(g)) FAIL(ERROR_SEEK_ERROR);     /* over 4 GB, and the drive cannot */
        for (;;) {
            /* never onto another disk: the news of a change may be waiting still */
            LONG e = cmd == CMD_WRITE && !g->inhibit && SetSignal(0, 0) & g->change.sig ? TDERR_DiskChanged : blockio(g, cmd, p, k, block);
            if (!e) break;
            if (e == TDERR_DiskChanged || !g->ok) { if (g->ok && (cmd == CMD_WRITE || g->changing) && bringback(g)) continue; FAIL(ERROR_NO_DISK); }
            if (gaveup(g, e == TDERR_WriteProt ? ERROR_DISK_WRITE_PROTECTED : ABORT_DISK_ERROR)) { if (cmd == CMD_WRITE) g->lost = TRUE; FAIL(e == TDERR_WriteProt ? ERROR_DISK_WRITE_PROTECTED : ABORT_DISK_ERROR); }
        }
        p += k << g->shift; block += k; n -= k;
    }
    return TRUE;
}
#define rdblocks(g, b, n, to) transfer(g, CMD_READ, b, n, to)

/* ---- buffers ---- */

static void unlink_(struct G *g, struct Buf *b)
{
    if (b->prev) b->prev->next = b->next; else g->head = b->next;
    if (b->next) b->next->prev = b->prev; else g->tail = b->prev;
}
static void unhash(struct G *g, struct Buf *b)
{
    struct Buf **p;
    if (b->block == ~0UL) return;
    for (p = &g->hash[b->block & (HASH - 1)]; *p != b; p = &(*p)->chain);
    *p = b->chain; b->block = ~0;
    if (b->dirty) { b->dirty = 0; g->ndirty--; }
}
static void tofront(struct G *g, struct Buf *b) { b->prev = 0; b->next = g->head; if (g->head) g->head->prev = b; else g->tail = b; g->head = b; }
static BOOL flushed(struct G *g);
static ULONG bufmem(struct G *g) { return g->env->de_TableSize >= DE_BUFMEMTYPE ? g->env->de_BufMemType | MEMF_PUBLIC : MEMF_PUBLIC; }
static LONG morebufs(struct G *g, LONG n)
{
    for (; n > 0; n--) {
        struct Buf *b = AllocMem(sizeof(*b) + 12 + g->size, bufmem(g));
        if (!b) break;
        b->block = ~0; b->dirty = b->written = 0; b->data = (ULONG *)(((ULONG)(b + 1) + 15) & ~15);     /* whole cache lines for DMA */
        if ((ULONG)b->data + g->size > (ULONG)(b + 1) + 12 + g->size) b->data = (ULONG *)(((ULONG)(b + 1) + 3) & ~3);
        tofront(g, b); g->nbufs++;
    }
    for (; n < 0 && g->nbufs > 8; n++) {
        struct Buf *b = g->tail;
        if (b->dirty && !flushed(g)) break;
        unhash(g, b); unlink_(g, b); FreeMem(b, sizeof(*b) + 12 + g->size); g->nbufs--;
    }
    return g->nbufs;
}
static struct Buf *look(struct G *g, ULONG block)
{
    struct Buf *b;
    for (b = g->hash[block & (HASH - 1)]; b && b->block != block; b = b->chain);
    return b;
}
static void noahead(struct G *g) { if (g->ahead) { FreeMem(g->ahead, g->row << g->shift); g->ahead = 0; g->aheadn = 0; } }

static ULONG summed(struct G *g, struct Buf *b)
{
    UWORD w = (b->dirty & 3) == MAP ? 0 : 5; ULONG s, i, *p;
    b->data[w] = 0; for (s = 0, p = b->data, i = g->longs; i; i--) s -= *p++;
    return b->data[w] = s;
}
static struct Held *held(struct G *g, ULONG key);
/* the data of files that are on the disk now make room first, so that headers and lists stay; but not the blocks that somebody may still hold */
static void makeroom(struct G *g, LONG any)
{
    struct Buf *b, *next, *back; ULONG i;
    for (i = 0, b = g->head; b && any; b = next, i++) { next = b->next; if (b->written) { any--; b->written = FALSE; if (i >= 8 && b != g->tail) { unlink_(g, b); back = g->tail; back->next = b; b->prev = back; b->next = 0; g->tail = b; } } }
}
/* what waits goes to the disk, and with it the new blocks from the buffers that lie between or right behind: headers, lists, ends of files. Nothing on the disk points to those yet, so they may go at any time.
   Not the header of the file that is being written, or its list block that is not full, if it is the last: it will change once more, and a disk of flash memory stops for 100 ms when it has to go back for one block */
static BOOL full(struct G *g, ULONG *b) { return b[B_COUNT] == g->table && E(b, E_EXT); }
static BOOL later(struct G *g, ULONG *b) { return b[B_TYPE] == T_HEADER ? held(g, b[B_KEY]) != 0 : b[B_TYPE] == T_LIST && !full(g, b) && held(g, E(b, E_PARENT)); }
static BOOL stageout(struct G *g)
{
    ULONG at = g->stageat, n = g->stagen, i, k; struct Buf *b; LONG any = 0;
    if (!n) return TRUE;
    g->stagen = 0;
    for (i = 0; i < STAGE && at + i < g->total; i++) {
        if (i >= n) g->staged[i] = FALSE;
        b = look(g, at + i);
        if (b && b->dirty & NEW && (i < n || (b->dirty & 3) == RAW || !later(g, b->data))) {
            if ((b->dirty & 3) != RAW) summed(g, b);
            if ((b->dirty & 3) == RAW || b->data[B_TYPE] == T_DATA) { b->written = TRUE; any++; }
            CopyMem(b->data, (UBYTE *)g->stage + (i << g->shift), g->size); g->staged[i] = TRUE; b->dirty = 0; g->ndirty--;
        } else if (i >= n) break;
    }
    makeroom(g, any); n = i;
    for (i = 0; i < n; i = k) {
        for (k = i; k < n && g->staged[k]; k++);
        if (k == i) { k++; continue; }
        if (!transfer(g, CMD_WRITE, at + i, k - i, (UBYTE *)g->stage + (i << g->shift)) && g->err == ERROR_NO_DISK) { g->stagen = n; return FALSE; }     /* all of it is still here */
    }
    return TRUE;
}
/* n blocks of a file join what waits; FALSE: they have to go to the disk by themselves */
static BOOL stagein(struct G *g, ULONG key, ULONG n, ULONG list, const void *from)
{
    ULONG i, need = n; struct Buf *b;
    if (g->row != AHEAD || n > STAGE * 5 / 8 || n > STAGE / 2 && (!(b = look(g, list)) || full(g, b->data))) return FALSE;       /* the last piece of a write mostly leaves a table that is not full */
    if (list == key - 1 && need < g->table && g->table < STAGE - 2 && (b = look(g, list)) && b->data[B_TYPE] == T_LIST) need = g->table;      /* a new table: the rest of it should have its place here too */
    if (!g->stage && (AvailMem(MEMF_PUBLIC) < 0x80000 || !(g->stage = AllocMem(STAGE << g->shift, bufmem(g))))) return FALSE;
    if (g->stagen && (key < g->stageat + g->stagen || key > g->stageat + g->stagen + 8 || key + need > g->stageat + STAGE) && !stageout(g)) return FALSE;
    if (!g->stagen) {
        for (i = 0; i < STAGE; i++) g->staged[i] = FALSE;
        for (g->stageat = key, i = 0; i < 2 && (b = look(g, g->stageat - 1)) && b->dirty & NEW; i++) g->stageat--;
    }
    i = key - g->stageat; CopyMem((void *)from, (UBYTE *)g->stage + (i << g->shift), n << g->shift);
    g->stagen = i + n; while (n--) g->staged[i++] = TRUE;
    return TRUE;
}
#define ROWLEFT(b) (g->row - (g->first + (b)) % g->row)       /* blocks up to the end of the track */
/* what has changed goes to the disk: first what is new, then what points to it; each time from the front to the back, neighbours together.
   No passes: what is new, but not the last track if it is not full yet */
static BOOL flushto(struct G *g, LONG passes)
{
    struct Buf *b, *first; LONG pass = 0, any = 0; ULONG at, n, i, s, *d, last = 0;
    if (!stageout(g)) return FALSE;
    if (!passes) for (b = g->head; b; b = b->next) if (b->dirty & NEW && b->block > last) last = b->block;
    do for (at = 0; g->ndirty; at += n) {
        for (first = 0, b = g->head; b; b = b->next) if (b->dirty && b->block >= at && (pass || b->dirty & NEW) && (!first || b->block < first->block)) first = b;
        if (!first) break;
        at = first->block; d = first->data;
        if (last && ROWLEFT(last) > 1 && last - at < ROWLEFT(at)) break;
        for (n = 0; (!n || n < ROWLEFT(at)) && (b = look(g, at + n)) && b->dirty && (pass || b->dirty & NEW); n++) {
            if ((b->dirty & 3) != RAW) { s = summed(g, b); if (at + n == g->root) g->rootsum = s; }
            if (n) {
                if (n == 1) { if (!g->ahead && !(g->ahead = AllocMem(g->row << g->shift, bufmem(g)))) break; g->aheadn = 0; d = g->ahead; CopyMem(first->data, d, g->size); }
                CopyMem(b->data, (UBYTE *)d + (n << g->shift), g->size);
            }
        }
        if (!transfer(g, CMD_WRITE, at, n, d) && g->err == ERROR_NO_DISK) return FALSE;
        for (i = 0; i < n; i++) {       /* also when the user gave up */
            b = look(g, at + i);
            if (b->dirty & NEW && ((b->dirty & 3) == RAW || b->data[B_TYPE] == T_DATA)) { b->written = TRUE; any++; }
            b->dirty = 0; g->ndirty--;
        }
    } while (++pass < passes);
    if (passes == 2) g->ngone = 0;
    makeroom(g, any);
    return TRUE;
}
static BOOL flushed(struct G *g) { return flushto(g, 2); }
/* a buffer for a block that is in none; the data are the caller's business */
static struct Buf *room(struct G *g, ULONG block)
{
    struct Buf *b; LONG pass, i, old = g->nbufs > 8 ? g->nbufs - 8 : 1; if (old > 32) old = 32;
    for (pass = 0; ; pass++) {          /* the oldest that need not be written; else whole tracks go to the disk, then all new blocks, then everything */
        for (b = g->tail, i = old; i && b->dirty; i--) b = b->prev;
        if (i) break;
        if (g->stagen) { if (!stageout(g)) return 0; pass--; continue; }
        if (pass == 3 || !flushto(g, pass)) return 0;
    }
    unhash(g, b); unlink_(g, b); tofront(g, b);
    return b;
}
static void named(struct G *g, struct Buf *b, ULONG block, ULONG checked) { b->block = block; b->checked = checked; b->chain = g->hash[block & (HASH - 1)]; g->hash[block & (HASH - 1)] = b; }
/* a block; stays in memory for at least the next seven calls */
static ULONG *get(struct G *g, ULONG block)
{
    struct Buf *b = look(g, block);
    if (b) { if (b != g->head) { unlink_(g, b); tofront(g, b); } return b->data; }
    if (!(b = room(g, block)) || !rdblocks(g, block, 1, b->data)) return 0;
    named(g, b, block, 0);
    return b->data;
}
/* this one has been changed. To be called when the changes are complete, before any other get() */
static void touch(struct G *g, ULONG *data, UBYTE how)
{
    struct Buf *b;
    for (b = g->head; b->data != data; b = b->next);
    if (!b->dirty) g->ndirty++;
    b->dirty = how | (b->dirty & NEW);
}
/* a new block, all zeros; type 0: raw data; WHOLE: raw, all of it comes from the caller */
#define WHOLE ~0UL
static ULONG *fresh(struct G *g, ULONG block, ULONG type)
{
    struct Buf *b = look(g, block); ULONG *p, i;
    if (!b) { if (!(b = room(g, block))) return 0; named(g, b, block, type); }
    else if (b != g->head) { unlink_(g, b); tofront(g, b); }
    if (type == WHOLE) type = 0; else for (p = b->data, i = g->longs; i; i--) *p++ = 0;
    b->checked = type;
    if (type) { b->data[B_TYPE] = type; b->data[B_KEY] = block; }
    touch(g, b->data, (type ? SUM : RAW) | NEW);
    return b->data;
}
static void forget(struct G *g) { struct Buf *b; noahead(g); g->stagen = 0; for (b = g->head; b; b = b->next) unhash(g, b); }

static LONG easy(struct Ask *q) { struct Library *IntuitionBase = q->IntuitionBase; return EasyRequestArgs(0, q->e, 0, q->a); }
/* the block does not hold what it should: read it again? */
static BOOL again(struct G *g, ULONG block)
{
    static const char text[] = "%s\nis damaged at block %ld", keys[] = "Retry|Cancel"; struct IntuitionBase *IntuitionBase; struct EasyStruct e; ULONG a[2]; UBYTE name[34]; LONG r = 0;
    if ((IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37))) {
        e.es_StructSize = sizeof(e); e.es_Flags = 0; e.es_Title = 0; e.es_TextFormat = (UBYTE *)text; e.es_GadgetFormat = (UBYTE *)keys;
        bstring(name, BADDR(g->vol ? g->vol->dl_Name : g->dn->dn_Name), NAMELEN); a[0] = (ULONG)name + 1; a[1] = block;
        { struct Ask q; q.g = g; q.e = &e; q.a = a; q.IntuitionBase = (struct Library *)IntuitionBase; r = k_ask(easy, &q); } CloseLibrary((struct Library *)IntuitionBase);
    }
    return r == 1;
}
/* a block that must be of the file system: right type, right number, right sum */
static ULONG *good(struct G *g, ULONG block, ULONG type)
{
    ULONG *b, *p, s, i;
    if (block < g->reserved || block >= g->total) NONE(ERROR_NOT_A_DOS_DISK);
    for (;;) {
        if (!(b = get(g, block))) return 0;
        if (g->head->checked == type) return b;
        s = 0; p = b; for (i = g->longs >> 3; i; i--) { s += *p++; s += *p++; s += *p++; s += *p++; s += *p++; s += *p++; s += *p++; s += *p++; }
        if (!s && b[B_TYPE] == type && (block == g->root || b[B_KEY] == block)) { g->head->checked = type; return b; }
        if (g->head->dirty) NONE(ERROR_NOT_A_DOS_DISK);
        unhash(g, g->head);                         /* not from memory the next time */
        if (g->quiet || !again(g, block)) NONE(ERROR_NOT_A_DOS_DISK);
    }
}
#define header(g, k) good(g, k, T_HEADER)

/* ---- names ---- */

static UBYTE *nameof(struct G *g, ULONG *b) { return (UBYTE *)&E(b, g->lng && E(b, E_SEC) != ST_ROOT ? L_BOTH : E_NAME); }
static UBYTE up(struct G *g, UBYTE c)
{
    if (c >= 'a' && c <= 'z') return c - 32;
    return g->intl && c >= 224 && c <= 254 && c != 247 ? c - 32 : c;
}
static ULONG hashof(struct G *g, const UBYTE *s, LONG n)
{
    ULONG h = n;
    while (n--) h = (UWORD)((UWORD)h * 13 + up(g, *s++)) & 0x7ff;
    return (UWORD)h % (UWORD)g->table;
}
static BOOL equal(struct G *g, const UBYTE *b, const UBYTE *s, LONG n)     /* b: BSTR */
{
    if (*b++ != n) return FALSE;
    while (n--) if (up(g, *b++) != up(g, *s++)) return FALSE;
    return TRUE;
}
static ULONG *find(struct G *g, ULONG *d, const UBYTE *s, LONG n)
{
    ULONG k = d[B_TABLE + hashof(g, s, n)], max = g->total; ULONG *b;
    for (; k && max--; k = E(b, E_CHAIN)) {
        if (!(b = header(g, k))) return 0;
        if (equal(g, nameof(g, b), s, n)) return b;
    }
    NONE(ERROR_OBJECT_NOT_FOUND);
}

static ULONG *dateof(struct G *g, ULONG *b) { return &E(b, g->lng && E(b, E_SEC) != ST_ROOT ? L_DATE : E_DATE); }
struct Path { const UBYTE *rest; LONG left; ULONG dir; };       /* at a soft link: what comes after it, and the drawer that it lies in */

/* the object that a name means, seen from block key */
static const UBYTE *plain(BPTR name, LONG *n)            /* without the volume */
{
    const UBYTE *s = BADDR(name); LONG i;
    for (*n = *s++, i = 0; i < *n; i++) if (s[i] == ':') { s += i + 1; *n -= i + 1; break; }
    return s;
}
static ULONG *walkto(struct G *g, ULONG key, const UBYTE *s, LONG n, struct Path *p)
{
    LONG i; ULONG *b;
    if (!(b = header(g, key))) return 0;
    while (n > 0) {
        if (*s == '/') {
            s++; n--;
            if (E(b, E_SEC) == ST_ROOT) NONE(ERROR_OBJECT_NOT_FOUND);
            if (!(b = header(g, E(b, E_PARENT)))) return 0;
            continue;
        }
        if ((LONG)E(b, E_SEC) < 0) NONE(ERROR_OBJECT_WRONG_TYPE);
        for (i = 0; i < n && s[i] != '/'; i++);
        key = E(b, E_SEC) == ST_ROOT ? g->root : b[B_KEY];
        if (!(b = find(g, b, s, i > g->most ? g->most : i))) return 0;
        s += i; n -= i;
        if (E(b, E_SEC) == ST_SOFTLINK) { if (p) { p->rest = s; p->left = n; p->dir = key; return b; } NONE(ERROR_IS_SOFT_LINK); }
        if (E(b, E_SEC) == ST_LINKDIR || E(b, E_SEC) == (ULONG)ST_LINKFILE) if (!(b = header(g, E(b, E_REAL)))) return 0;
        if (n) { s++; n--; }
    }
    return b;
}

static ULONG *walk(struct G *g, ULONG key, BPTR name, struct Path *p) { LONG n; const UBYTE *s = plain(name, &n); return walkto(g, key, s, n, p); }

/* ---- who holds what ---- */

static void remove_(struct G *g, struct DeviceList *v)
{
    LockDosList(LDF_VOLUMES | LDF_WRITE); RemDosEntry((struct DosList *)v); UnLockDosList(LDF_VOLUMES | LDF_WRITE);
    FreeDosEntry((struct DosList *)v);
}

static ULONG keyof_(struct G *g, ULONG *b) { return E(b, E_SEC) == ST_ROOT ? g->root : b[B_KEY]; }
static struct Held *hold(struct G *g, ULONG key, BOOL alone)
{
    struct Held *n;
    for (n = g->nodes; n; n = n->next) if (n->key == key) {
        if (alone || n->users < 0) NONE(ERROR_OBJECT_IN_USE);
        n->users++; return n;
    }
    if (!(n = AllocMem(sizeof(*n), MEMF_PUBLIC | MEMF_CLEAR))) NONE(ERROR_NO_FREE_STORE);
    n->key = key; n->users = alone ? -1 : 1; n->next = g->nodes; g->nodes = n;
    return n;
}
static void release(struct G *g, struct Held *n)
{
    struct Held **p;
    if (n->users > 1) { n->users--; return; }
    for (p = &g->nodes; *p && *p != n; p = &(*p)->next);
    if (*p) *p = n->next;
    FreeMem(n, sizeof(*n));
}
/* a lock (or a file, which has one at its start) joins or leaves the others of its volume, wherever that is */
static void join(struct G *g, struct Lock *l, struct DeviceList *v)
{
    BPTR *p = v == g->vol ? &g->locks : &v->dl_LockList;
    l->magic = MAGIC; l->fl.fl_Task = g->port; l->fl.fl_Volume = MKBADDR(v);
    Forbid(); l->fl.fl_Link = *p; *p = MKBADDR(l); Permit();
}
static BOOL leave(struct G *g, struct Lock *l)
{
    struct DeviceList *v = BADDR(l->fl.fl_Volume); BPTR *p; BOOL last = FALSE;
    if (l->magic != MAGIC) FAIL(ERROR_INVALID_LOCK);
    Forbid();
    for (p = v == g->vol ? &g->locks : &v->dl_LockList; *p && *p != MKBADDR(l); p = &((struct FileLock *)BADDR(*p))->fl_Link);
    if (*p) { *p = l->fl.fl_Link; last = v != g->vol && !v->dl_LockList && !v->dl_Task; l->magic = 0; Permit(); }
    else { Permit(); FAIL(ERROR_INVALID_LOCK); }
    if (last) remove_(g, v);                                    /* nobody waits for that disk any more */
    return TRUE;
}
static LONG newlock(struct G *g, ULONG key, LONG mode)
{
    struct Lock *l; struct Held *n;
    if (!(n = hold(g, key, mode == EXCLUSIVE_LOCK))) return 0;
    if (!(l = AllocMem(sizeof(*l), MEMF_PUBLIC | MEMF_CLEAR))) { release(g, n); FAIL(ERROR_NO_FREE_STORE); }
    l->fl.fl_Key = key; l->fl.fl_Access = mode; l->node = n;
    join(g, l, g->vol);
    return MKBADDR(l);
}
static void endlist(struct G *g, struct Lock *l) { if (l->heads) { FreeMem(l->heads, (g->table + 1) * 4); l->heads = 0; } l->listing = FALSE; }
static LONG freelock(struct G *g, BPTR b)
{
    struct Lock *l = BADDR(b);
    if (!l) return DOSTRUE;
    if (!leave(g, l)) return 0;
    endlist(g, l); release(g, l->node); FreeMem(l, sizeof(*l));
    return DOSTRUE;
}
/* a second one like it; works for a disk that is not in the drive, too */
static LONG duplock(struct G *g, BPTR b)
{
    struct Lock *o = BADDR(b), *l;
    if (!o) return newlock(g, g->root, SHARED_LOCK);
    if (o->node->users < 0) FAIL(ERROR_OBJECT_IN_USE);
    if (!(l = AllocMem(sizeof(*l), MEMF_PUBLIC | MEMF_CLEAR))) FAIL(ERROR_NO_FREE_STORE);
    l->fl.fl_Key = o->fl.fl_Key; l->fl.fl_Access = SHARED_LOCK; l->node = o->node; l->node->users++;
    join(g, l, BADDR(o->fl.fl_Volume));
    return MKBADDR(l);
}
static BOOL here(struct G *g, BPTR b)
{
    struct Lock *l = BADDR(b);
    if (!l) return TRUE;
    if (l->magic != MAGIC || l->fl.fl_Volume != MKBADDR(g->vol)) FAIL(ERROR_DEVICE_NOT_MOUNTED);
    return TRUE;
}
static ULONG lockkey(struct G *g, BPTR b) { return b ? ((struct Lock *)BADDR(b))->node->key : g->root; }

static void answer(struct G *g, struct DosPacket *k, LONG r1, LONG r2)
{
    struct MsgPort *to = k->dp_Port;
    k->dp_Res1 = r1; k->dp_Res2 = r2; k->dp_Port = g->port; k->dp_Link->mn_Node.ln_Name = (char *)k; k->dp_Link->mn_Node.ln_Succ = k->dp_Link->mn_Node.ln_Pred = 0;
    PutMsg(to, k->dp_Link);
}
static void changed(struct G *g, ULONG key, ULONG dir) { if (g->nev < 3) { g->ev[g->nev][0] = key; g->ev[g->nev++][1] = dir; } }
static void unlockall(struct G *g, struct File *f);
static BOOL sync(struct G *g, struct Held *n);
static struct Held *held(struct G *g, ULONG key) { struct Held *n; for (n = g->nodes; n && n->key != key; n = n->next); return n; }

/* ---- FileInfoBlocks ---- */

struct Entry {                  /* what a block or a record of the directory cache says */
    ULONG key, size, prot, owner, date[3]; LONG type; const UBYTE *name, *comment;
};
static const UBYTE nothing[2] = { 0, 0 };

static void entry(struct G *g, ULONG *b, struct Entry *e)
{
    LONG t = E(b, E_SEC); BOOL file = t == ST_FILE || t == ST_LINKFILE;
    e->type = t == ST_ROOT ? ST_USERDIR : t; e->key = keyof_(g, b); e->size = file ? E(b, E_SIZE) : 0; e->owner = E(b, E_OWNER); e->prot = t == ST_ROOT ? 0 : E(b, E_PROT);
    copy(e->date, dateof(g, b), 12); e->name = nameof(g, b);
    e->comment = t == ST_ROOT ? nothing : (UBYTE *)&E(b, E_COMMENT);
    if (g->lng && t != ST_ROOT) {
        ULONG k = E(b, L_NOTE), *c; e->comment = nothing;
        if (k) { if ((c = good(g, k, T_COMMENT))) e->comment = (UBYTE *)(c + 6); } else if (*e->name <= L_BYTES - 2) e->comment = e->name + 1 + *e->name;
    }
}
/* a hard link shows size and date of what it stands for */
static BOOL linked(struct G *g, ULONG *b, struct Entry *e)
{
    if (e->type == ST_LINKFILE || e->type == ST_LINKDIR) { ULONG *r = header(g, E(b, E_REAL)); if (!r) return FALSE; if (e->type < 0) e->size = E(r, E_SIZE); copy(e->date, dateof(g, r), 12); }
    return TRUE;
}
static ULONG blocks(struct G *g, ULONG size)
{
    return (size >> g->shift) + 1;              /* OFS too, and one more than needed for 512, 1024...: as 3.1 */
}
static void bstring(UBYTE *to, const UBYTE *from, ULONG max) { ULONG n = *from; if (n > max) n = max; to[0] = n; copy(to + 1, from + 1, n); to[n + 1] = 0; }
static void fillfib(struct G *g, BPTR f, struct Entry *e)
{
    struct FileInfoBlock *fib = BADDR(f);
    fib->fib_DiskKey = e->key; fib->fib_DirEntryType = fib->fib_EntryType = e->type; fib->fib_Protection = e->prot; fib->fib_Size = e->size; fib->fib_NumBlocks = blocks(g, e->size);
    copy(&fib->fib_Date, e->date, 12); bstring(fib->fib_FileName, e->name, g->most); bstring(fib->fib_Comment, e->comment, 79); copy(&fib->fib_OwnerUID, &e->owner, 4);
}

/* ---- listing ---- */
/* Each header is read once: of all hash chains the block with the lowest number comes next, and its follower takes its place. So the heads of the drive go one way.
 * A disk with a directory cache is read from there; heads[0] is the block, heads[1] the place in it, heads[2] how many of its records are left */

static BOOL startlist(struct G *g, struct Lock *l, ULONG *b)
{
    if (!l->heads && !(l->heads = AllocMem((g->table + 1) * 4, MEMF_PUBLIC))) FAIL(ERROR_NO_FREE_STORE);
    if (g->cached) { l->heads[0] = E(b, E_EXT); l->heads[1] = 0; } else copy(l->heads, b + B_TABLE, g->table * 4);
    l->listing = TRUE;
    return TRUE;
}
/* the next entry; its strings are in a buffer. take = FALSE: look only */
static BOOL nextentry(struct G *g, struct Lock *l, struct Entry *e, BOOL take)
{
    ULONG *h = l->heads, i, best, *b;
    if (g->cached) {
        ULONG k = h[0], at = h[1]; UBYTE *p; UWORD *w;
        for (;;) {
            if (!k) FAIL(ERROR_NO_MORE_ENTRIES);
            if (!(b = good(g, k, T_DIRCACHE))) return FALSE;
            if ((at >> 16) < b[3]) break;
            h[0] = k = b[4]; h[1] = at = 0;
        }
        p = (UBYTE *)(b + 6) + (UWORD)at; w = (UWORD *)p;
        if ((UWORD)at + 26 > g->size - 24) FAIL(ERROR_NOT_A_DOS_DISK);
        copy(&e->key, p, 12);                                   /* key, size, prot */
        copy(&e->owner, p + 12, 4); e->date[0] = w[8]; e->date[1] = w[9]; e->date[2] = w[10]; e->type = (BYTE)p[22]; e->name = p + 23; e->comment = p + 24 + p[23];
        if (e->type > 0) e->size = 0;
        i = ((UWORD)at + 25 + p[23] + *e->comment + 1) & ~1;
        if (i > g->size - 24) FAIL(ERROR_NOT_A_DOS_DISK);
        if (take) h[1] = (at & 0xffff0000) + 0x10000 + i;
        if (e->type != ST_LINKFILE && e->type != ST_LINKDIR) return TRUE;
        return (b = header(g, e->key)) && linked(g, b, e);      /* the cache knows only the link itself */
    }
    for (;;) {
        ULONG *at = 0;
        for (best = ~0, i = 0; i < g->table; i++) if (h[i] && h[i] < best) { best = h[i]; at = &h[i]; }
        if (!at) FAIL(ERROR_NO_MORE_ENTRIES);
        if (!(b = header(g, best))) return FALSE;
        if (E(b, E_PARENT) != l->node->key) { *at = 0; continue; }
        if (take) *at = E(b, E_CHAIN);
        break;
    }
    entry(g, b, e);
    return linked(g, b, e);
}

static LONG examine(struct G *g, ULONG key, struct Lock *l, BPTR fib)
{
    struct Entry e; struct Held *n = held(g, key); ULONG *b;
    if (n && n->changed && !sync(g, n) || !(b = header(g, key))) return 0;
    if (l) endlist(g, l);
    entry(g, b, &e); fillfib(g, fib, &e);
    return DOSTRUE;
}
static LONG exnext(struct G *g, BPTR lock, BPTR f)
{
    struct Lock *l = BADDR(lock); struct FileInfoBlock *fib = BADDR(f); struct Entry e; ULONG *b;
    if (!l) FAIL(ERROR_INVALID_LOCK);
    if (!l->listing || !fib->fib_DiskKey) {
        if (!(b = header(g, l->node->key))) return 0;
        if ((LONG)E(b, E_SEC) < 0) FAIL(ERROR_NO_MORE_ENTRIES);
        if (!startlist(g, l, b)) return 0;
        /* another lock than the one before, as programs of 1.3 do: go on behind the entry in the FileInfoBlock */
        if (fib->fib_DiskKey && fib->fib_DiskKey != l->node->key) {
            do if (!nextentry(g, l, &e, TRUE)) { if (g->err != ERROR_NO_MORE_ENTRIES || !startlist(g, l, header(g, l->node->key))) return 0; break; }
            while (e.key != fib->fib_DiskKey);
        }
    }
    if (!nextentry(g, l, &e, TRUE)) return 0;
    fillfib(g, f, &e);
    return DOSTRUE;
}
static LONG exall(struct G *g, struct DosPacket *k)
{
    struct Lock *l = BADDR(k->dp_Arg1); struct ExAllControl *c = (struct ExAllControl *)k->dp_Arg5; struct ExAllData *d = (struct ExAllData *)k->dp_Arg2, *last = 0; LONG left = k->dp_Arg3, type = k->dp_Arg4; struct Entry e; ULONG *b;
    static const UBYTE fixed[] = { 8, 12, 16, 20, 32, 36, 40, 44 };   /* 3.1 takes 8 as well */
    c->eac_Entries = 0;
    if (type < ED_NAME || type > ED_OWNER + 1) FAIL(ERROR_BAD_NUMBER);
    if (!l) FAIL(ERROR_INVALID_LOCK);
    if (!c->eac_LastKey || !l->listing) {
        if (!(b = header(g, l->node->key))) return 0;
        if ((LONG)E(b, E_SEC) < 0) FAIL(ERROR_NO_MORE_ENTRIES);
        if (!startlist(g, l, b)) return 0;
    }
    while (nextentry(g, l, &e, FALSE)) {
        ULONG n = fixed[type - 1], cl = type >= ED_COMMENT ? *e.comment : 0, nl = *e.name, need = (((ULONG)d + n + nl + 4) & ~3) + (cl ? (cl + 2) & ~1 : 0) - (ULONG)d; UBYTE *p = (UBYTE *)d + n;
        if ((LONG)need > left) { if (!last) FAIL(303); return DOSTRUE; }       /* not even one fits: 3.1 says "go on" for ever */
        d->ed_Next = 0; d->ed_Name = p; copy(p, e.name + 1, nl); p[nl] = 0; p = (UBYTE *)(((ULONG)p + nl + 4) & ~3);
        if (type >= ED_TYPE) d->ed_Type = e.type;
        if (type >= ED_SIZE) d->ed_Size = e.size;
        if (type >= ED_PROTECTION) d->ed_Prot = e.prot;
        if (type >= ED_DATE) copy(&d->ed_Days, e.date, 12);
        if (type >= ED_COMMENT) { d->ed_Comment = 0; if (cl) { d->ed_Comment = p; copy(p, e.comment + 1, cl); p[cl] = 0; } }
        if (type >= ED_OWNER) copy(&d->ed_OwnerUID, &e.owner, 4);
        nextentry(g, l, &e, TRUE); c->eac_LastKey = e.key;
        if (c->eac_MatchString && !MatchPatternNoCase(c->eac_MatchString, d->ed_Name)) continue;
        if (c->eac_MatchFunc) { LONG t = type; if (!k_hook(c->eac_MatchFunc, &t, d)) continue; }
        if (last) last->ed_Next = d;
        last = d; c->eac_Entries++; left -= need; d = (struct ExAllData *)((UBYTE *)d + need);
    }
    return 0;
}

/* ---- files ---- */

static LONG openkey(struct G *g, struct FileHandle *fh, struct Held *n, ULONG *b, LONG type)
{
    struct File *f = AllocMem(sizeof(*f), MEMF_PUBLIC | MEMF_CLEAR);
    if (!f) FAIL(ERROR_NO_FREE_STORE);
    f->l.node = n; if (!n->changed) n->size = E(b, E_SIZE); f->gen = n->gen; f->type = type; f->hidden = (E(b, E_PROT) & FIBF_READ) != 0; f->list = n->key; f->stride = 1; f->known = 1; f->exts[0] = n->key; f->l.file = TRUE; f->l.fl.fl_Key = n->key; f->l.fl.fl_Access = SHARED_LOCK; join(g, &f->l, g->vol);
    fh->fh_Arg1 = (LONG)f;
    return DOSTRUE;
}
static LONG openfile(struct G *g, LONG type, BPTR fh, BPTR lock, BPTR name)
{
    ULONG *b = walk(g, lockkey(g, lock), name, 0); struct Held *n; LONG r;
    if (!b) return 0;
    if ((LONG)E(b, E_SEC) > 0) FAIL(ERROR_OBJECT_WRONG_TYPE);
    if (!(n = hold(g, b[B_KEY], FALSE))) return 0;
    if (!(r = openkey(g, BADDR(fh), n, b, type))) release(g, n);
    return r;
}
static LONG closefile(struct G *g, struct File *f)
{
    if (!f) return 0;
    if (f->l.magic == MAGIC && f->l.fl.fl_Volume == MKBADDR(g->vol) && f->l.node->changed) sync(g, f->l.node);
    if (f->wrote && f->l.fl.fl_Volume == MKBADDR(g->vol)) changed(g, f->l.node->key, 0);
    if (!leave(g, &f->l)) return 0;
    unlockall(g, f);
    release(g, f->l.node); FreeMem(f, sizeof(*f));
    return DOSTRUE;
}

/* ---- parts of a file that are locked ---- */
/* One that was opened never stands in its own way. 3.1 forgets the locks of a file that is closed with them, grants one that waits at a time, and calculates with a sign, so that a length of -1 keeps nobody out */

static BOOL taken(struct Rec *r)
{
    struct Rec *o;
    for (o = r->node->recs; o; o = o->next) if (o->f != r->f && (o->alone || r->alone) && r->from < o->to && o->from < r->to) return TRUE;
    return FALSE;
}
static void grant(struct G *g, struct Held *n)
{
    struct Rec **p, *r;
    for (p = &g->waits; (r = *p); ) {
        if (r->node != n || taken(r)) { p = &r->next; continue; }
        *p = r->next; r->next = n->recs; n->recs = r;
        AbortIO(&r->t.tr_node); WaitIO(&r->t.tr_node);
        answer(g, r->k, DOSTRUE, 0);
    }
}
static LONG lockrecord(struct G *g, struct File *f, struct DosPacket *k)
{
    struct Rec *r = AllocMem(sizeof(*r), MEMF_PUBLIC | MEMF_CLEAR), **p;
    if (!r) FAIL(ERROR_NO_FREE_STORE);
    r->node = f->l.node; r->f = f; r->from = k->dp_Arg2; r->to = r->from + k->dp_Arg3; if (r->to < r->from) r->to = ~0; r->alone = !(k->dp_Arg4 & 2);
    if (!taken(r)) { r->next = r->node->recs; r->node->recs = r; return DOSTRUE; }
    if (k->dp_Arg4 & 1 || !k->dp_Arg5 || !g->timer) { FreeMem(r, sizeof(*r)); FAIL(ERROR_LOCK_COLLISION); }
    r->k = k; r->t = *g->timer; r->t.tr_node.io_Command = TR_ADDREQUEST; r->t.tr_time.tv_secs = (ULONG)k->dp_Arg5 / TICKS_PER_SECOND; r->t.tr_time.tv_micro = (ULONG)k->dp_Arg5 % TICKS_PER_SECOND * (1000000 / TICKS_PER_SECOND);
    for (p = &g->waits; *p; p = &(*p)->next);
    *p = r; g->waiting = TRUE;
    SendIO(&r->t.tr_node);
    return 0;
}
static LONG freerecord(struct G *g, struct File *f, ULONG from, ULONG len)
{
    struct Rec **p, *r; ULONG to = from + len; if (to < from) to = ~0;
    for (p = &f->l.node->recs; (r = *p); p = &r->next) if (r->f == f && r->from == from && r->to == to) { *p = r->next; FreeMem(r, sizeof(*r)); grant(g, f->l.node); return DOSTRUE; }
    FAIL(ERROR_RECORD_NOT_LOCKED);
}
static void givenup(struct G *g, struct Rec *r, LONG err)       /* its timer has rung, or was stopped */
{
    struct Rec **p;
    for (p = &g->waits; *p && *p != r; p = &(*p)->next);
    if (*p) *p = r->next;
    answer(g, r->k, 0, err); FreeMem(r, sizeof(*r));
}
static void unlockall(struct G *g, struct File *f)              /* the file is closed */
{
    struct Rec **p, *r, *next;
    for (r = g->waits; r; r = next) { next = r->next; if (r->f == f) { AbortIO(&r->t.tr_node); WaitIO(&r->t.tr_node); givenup(g, r, ERROR_LOCK_TIMEOUT); } }
    for (p = &f->l.node->recs; (r = *p); ) if (r->f == f) { *p = r->next; FreeMem(r, sizeof(*r)); } else p = &r->next;
    grant(g, f->l.node);
}

/* ---- telling others ---- */
/* Each request knows the block that its name stands for; after a change of names it is looked up again. Who is told of what: as 3.2.3 (3.1: not when something is made or gets another date or comment) */

static void lookup(struct G *g, struct Watch *w)
{
    const UBYTE *s = (UBYTE *)w->rq->nr_FullName, *q; ULONG *b; LONG n;
    w->key = 0;
    if (((ULONG *)&g->vol->dl_VolumeDate)[0] != w->date[0] || ((ULONG *)&g->vol->dl_VolumeDate)[1] != w->date[1] || ((ULONG *)&g->vol->dl_VolumeDate)[2] != w->date[2]) return;
    for (q = s; *q; q++) if (*q == ':') { s = q + 1; break; }
    for (n = 0; s[n]; n++);
    if ((b = walkto(g, g->root, s, n, 0))) w->key = keyof_(g, b);
}
static void send(struct G *g, struct Watch *w)
{
    struct NotifyRequest *q = w->rq; struct Note *m;
    if (q->nr_Flags & NRF_SEND_MESSAGE) {
        if (w->out && q->nr_Flags & NRF_WAIT_REPLY) { w->again = TRUE; q->nr_Flags |= NRF_MAGIC; return; }
        if (!(m = AllocMem(sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR))) return;
        m->m.nm_ExecMessage.mn_ReplyPort = g->nport; m->m.nm_ExecMessage.mn_Length = sizeof(m->m); m->m.nm_Class = NOTIFY_CLASS; m->m.nm_Code = NOTIFY_CODE; m->m.nm_NReq = q;
        m->w = w; m->next = g->notes; g->notes = m; w->out++; q->nr_MsgCount++;
        PutMsg(q->nr_stuff.nr_Msg.nr_Port, &m->m.nm_ExecMessage);
    } else if (q->nr_Flags & NRF_SEND_SIGNAL) Signal(q->nr_stuff.nr_Signal.nr_Task, 1UL << q->nr_stuff.nr_Signal.nr_SignalNum);
}
static void replies(struct G *g)
{
    struct Note *m, **p; struct Watch *w;
    while (g->nport && (m = (struct Note *)GetMsg(g->nport))) {
        for (p = &g->notes; *p && *p != m; p = &(*p)->next);
        if (*p) *p = m->next;
        w = m->w; FreeMem(m, sizeof(*m));
        if (!w) continue;
        w->out--; if (w->rq->nr_MsgCount) w->rq->nr_MsgCount--;
        if (w->again && !w->out) { w->again = FALSE; w->rq->nr_Flags &= ~NRF_MAGIC; send(g, w); }
    }
}
static void tell(struct G *g)                                   /* at the end of a packet */
{
    struct Watch *w; UWORD i; ULONG *b, old; BOOL told; LONG e = g->err;
    if (g->watches && g->ok) {
        for (i = 0; i < g->nev; i++) if (!g->ev[i][1] && (b = header(g, g->ev[i][0]))) g->ev[i][1] = E(b, E_PARENT);
        for (w = g->watches; w; w = w->next) {
            for (told = FALSE, i = 0; i < g->nev && w->key; i++) if (w->key == g->ev[i][0] || w->key == g->ev[i][1]) told = TRUE;
            if (g->names > 1 || g->names && !w->key) { old = w->key; lookup(g, w); if (g->names > 1 && w->key != old) told = TRUE; }
            if (told) send(g, w);
        }
    }
    g->nev = g->names = 0; g->err = e;
}
static LONG addnotify(struct G *g, struct NotifyRequest *q)
{
    struct Watch *w;
    if (!g->ok) FAIL(ERROR_DEVICE_NOT_MOUNTED);
    if (!g->nport && !(g->nport = CreateMsgPort()) || !(w = AllocMem(sizeof(*w), MEMF_PUBLIC | MEMF_CLEAR))) FAIL(ERROR_NO_FREE_STORE);
    w->rq = q; copy(w->date, &g->vol->dl_VolumeDate, 12); lookup(g, w);
    w->next = g->watches; g->watches = w; q->nr_MsgCount = 0; g->err = 0;
    if (q->nr_Flags & NRF_NOTIFY_INITIAL && w->key) send(g, w);
    return DOSTRUE;
}
static LONG endnotify(struct G *g, struct NotifyRequest *q)     /* its messages may be under way still: they come back and are thrown away */
{
    struct Watch **p, *w; struct Note *m;
    replies(g);
    for (p = &g->watches; (w = *p) && w->rq != q; p = &w->next);
    if (!w) FAIL(ERROR_OBJECT_NOT_FOUND);
    *p = w->next; for (m = g->notes; m; m = m->next) if (m->w == w) m->w = 0;
    FreeMem(w, sizeof(*w));
    return DOSTRUE;
}
/* the list block number no of a file; stays the file's own until another one is wanted */
static ULONG *listblock(struct G *g, struct File *f, ULONG no)
{
    ULONG i, at, key, *b;
    if (f->gen != f->l.node->gen) { f->gen = f->l.node->gen; f->listno = 0; f->list = f->exts[0]; f->stride = f->known = 1; }
    if (no != f->listno) {
        i = no / f->stride; if (i >= f->known) i = f->known - 1;
        at = i * f->stride; key = f->exts[i];
        if (f->listno < no && f->listno > at) { at = f->listno; key = f->list; }
        while (at < no) {
            if (!(b = good(g, key, at ? T_LIST : T_HEADER))) return 0;
            key = E(b, E_EXT); at++;
            if (!key) NONE(ERROR_NOT_A_DOS_DISK);
            if (at == f->known * f->stride) {
                if (f->known == EXTS) { for (i = 0; i < EXTS / 2; i++) f->exts[i] = f->exts[2 * i]; f->known = EXTS / 2; f->stride *= 2; }
                if (at == f->known * f->stride) f->exts[f->known++] = key;
            }
        }
        f->listno = no; f->list = key;
    }
    return good(g, f->list, no ? T_LIST : T_HEADER);
}
/* these blocks are read past the buffers: is one of them there and not written yet? */
static BOOL settled(struct G *g, ULONG key, ULONG n)
{
    struct Buf *b;
    if (g->ndirty) for (; n--; key++) if ((b = look(g, key)) && b->dirty) return flushed(g);
    return TRUE;
}
static LONG readfile(struct G *g, struct File *f, UBYTE *to, LONG len)
{
    ULONG left, done = 0; LONG all = len;
    if (f->hidden) { g->err = ERROR_READ_PROTECTED; return -1; }
    if (len < 0) len = all = 0;
    left = f->l.node->size - f->pos; if (left > (ULONG)len) left = len;
    while (left) {
        ULONG blk, in, slot, *b, *t, key, n;
        if (g->ffs) { blk = f->pos >> g->shift; in = f->pos & (g->size - 1); } else { blk = f->pos / g->payload; in = f->pos - blk * g->payload; }
        slot = blk / g->table;
        if (!(b = listblock(g, f, slot))) return -1;
        slot = blk - slot * g->table; t = b + B_TABLE + g->table - 1 - slot; key = *t;
        if (g->ffs && !in && left >= g->size && key - g->aheadat >= g->aheadn && (left >> g->shift >= AHEAD / 2 || !blk || f->last != f->pos) && !((ULONG)to & ~g->mask) && !((ULONG)to & 1)) {          /* whole blocks: straight to where they are wanted */
            ULONG k = 1, most = left >> g->shift;
            if (most > g->table - slot) most = g->table - slot;
            while (k < most && t[-(LONG)k] == key + k) k++;
            if (!settled(g, key, k) || !rdblocks(g, key, k, to)) return -1;
            n = k << g->shift;
        } else {
            if (key - g->aheadat < g->aheadn) b = g->ahead + ((key - g->aheadat) << (g->shift - 2));
            else {
                ULONG k = 1, most = (f->l.node->size - f->pos + in + g->payload - 1) / g->payload;
                if (!in && blk && f->last == f->pos && !look(g, key)) {
                    if (most > ROWLEFT(key)) most = ROWLEFT(key);
                    if (most > g->table - slot) most = g->table - slot;
                    while (k < most && t[-(LONG)k] == key + k) k++;
                }
                if (k > 1 && (g->ahead || (g->ahead = AllocMem(g->row << g->shift, bufmem(g))))) {
                    if (!settled(g, key, k)) return -1;
                    g->aheadn = 0; if (!rdblocks(g, key, k, g->ahead)) return -1;
                    g->aheadat = key; g->aheadn = k; b = g->ahead;
                } else if (!(b = get(g, key))) return -1;
            }
            if (!g->ffs) { if (b[B_TYPE] != 8 || b[B_KEY] != f->l.node->key) { g->err = ERROR_NOT_A_DOS_DISK; return -1; } b += 6; }
            n = g->payload - in; if (n > left) n = left;
            if (!(((ULONG)to | in) & 1)) CopyMem((UBYTE *)b + in, to, n); else copy(to, (UBYTE *)b + in, n);
        }
        to += n; f->pos += n; f->last = f->pos; left -= n; done += n;
    }
    g->err = (LONG)done == all ? -1 : 0;        /* as 3.1 */
    return done;
}
static LONG seek(struct G *g, struct File *f, LONG off, LONG mode)
{
    ULONG old = f->pos, from = mode == OFFSET_BEGINNING ? 0 : mode == OFFSET_CURRENT ? f->pos : f->l.node->size, to = from + off;
    if (off < 0 ? to > from : to < from || to > f->l.node->size) { g->err = ERROR_SEEK_ERROR; return -1; }
    f->pos = to;
    return old;
}

/* ---- the volume ---- */

static void nobitmap(struct G *g) { if (g->bmkey) { FreeMem(g->bmkey, g->pages * 6); g->bmkey = 0; } g->used = -1; }
static LONG countused(struct G *g)
{
    ULONG *b, i, key, ext = 0, n = g->total - g->reserved, free = 0, per = (g->longs - 1) * 32, idx = 0, slots = 25, p = 0;
    if (g->used >= 0) return g->used;
    if (!g->bmkey) { g->pages = (n + per - 1) / per; if (!(g->bmkey = AllocMem(g->pages * 6, MEMF_PUBLIC))) FAIL(ERROR_NO_FREE_STORE); g->bmfree = (UWORD *)(g->bmkey + g->pages); }
    while (n) {                                 /* the root has 25 bitmap blocks, further ones stand in extension blocks */
        ULONG bits = n < per ? n : per, f = 0;
        if (!(b = ext ? get(g, ext) : header(g, g->root))) return 0;
        if (idx == slots) { ext = ext ? b[g->longs - 1] : E(b, E_BMEXT); idx = 0; slots = g->longs - 1; if (!ext) FAIL(ERROR_NOT_A_DOS_DISK); continue; }
        key = ext ? b[idx] : (&E(b, E_BMPAGES))[idx]; idx++;
        if (key < g->reserved || key >= g->total) FAIL(ERROR_NOT_A_DOS_DISK);
        if (!(b = get(g, key))) return 0;
        for (i = 0; i < bits; i += 32) {
            ULONG v = b[1 + (i >> 5)];
            if (bits - i < 32) v &= (1UL << (bits - i)) - 1;
            if (v == ~0UL) { f += 32; continue; }
            while (v) { v &= v - 1; f++; }
        }
        g->bmkey[p] = key; g->bmfree[p++] = f; free += f; n -= bits;
    }
    n = g->total - g->reserved;
    return g->used = free > n ? 0 : n - free;
}
static LONG info(struct G *g, BPTR to)
{
    struct InfoData *i = BADDR(to);
    i->id_NumSoftErrors = 0; i->id_UnitNumber = g->fssm->fssm_Unit; i->id_DiskState = g->foreign ? ID_VALIDATING : g->prot || g->soft ? ID_WRITE_PROTECTED : g->map || g->bad ? ID_VALIDATING : ID_VALIDATED; i->id_NumBlocks = g->total - g->reserved; i->id_NumBlocksUsed = g->ok ? countused(g) : g->used >= 0 ? g->used : g->foreign ? g->total - g->reserved - 1 : 0;     /* without a disk: that of the last one, as 3.1 */
    i->id_BytesPerBlock = g->type & 1 ? g->size : g->size - 24; i->id_DiskType = g->type; i->id_VolumeNode = MKBADDR(g->vol); i->id_InUse = g->nodes ? DOSTRUE : 0;
    return DOSTRUE;
}
/* into or out of the list of dos.library. Somebody may hold it while waiting for us: then later */
static void list(struct G *g)
{
    if (!g->vol || g->listed || !AttemptLockDosList(LDF_VOLUMES | LDF_WRITE)) return;
    g->listed = AddDosEntry((struct DosList *)g->vol) != 0;             /* no: a copy of this disk, same name and date, is in another drive. Asked again at the next packet */
    UnLockDosList(LDF_VOLUMES | LDF_WRITE);
}
static void nomap(struct G *g);
static BOOL startcheck(struct G *g);
static void unmount(struct G *g)
{
    struct DeviceList *v = g->vol;
    struct Held *n;
    for (n = g->nodes; n; n = n->next) n->changed = FALSE;
    g->ok = FALSE; forget(g); g->nodes = 0; nomap(g); if (g->bmkey) { LONG u = g->used; nobitmap(g); g->used = u; }
    g->changing = g->lost = g->bad = g->soft = FALSE;
    if (!v) return;
    g->vol = 0;
    if (g->locks) { Forbid(); v->dl_Task = 0; v->dl_LockList = g->locks; g->locks = 0; Permit(); if (!g->listed) AddDosEntry((struct DosList *)v); }
    else if (g->listed) remove_(g, v); else FreeDosEntry((struct DosList *)v);
    g->listed = FALSE;
}
/* the volume of this disk may be in the list still, with locks that somebody has: from this drive or another one of ours */
static struct DeviceList *known(struct G *g, UBYTE *name, ULONG *date)
{
    struct DeviceList *v; BPTR p; struct Lock *l; struct Held *n;
    Forbid();
    for (v = BADDR(((struct DosInfo *)BADDR(DOSBase->dl_Root->rn_Info))->di_DevInfo); v; v = BADDR(v->dl_Next))
        if (v->dl_Type == DLT_VOLUME && !v->dl_Task && v->dl_LockList && ((struct Lock *)BADDR(v->dl_LockList))->magic == MAGIC
            && v->dl_VolumeDate.ds_Days == date[0] && v->dl_VolumeDate.ds_Minute == date[1] && v->dl_VolumeDate.ds_Tick == date[2] && equal(g, BADDR(v->dl_Name), name + 1, name[0])) break;
    if (v) {
        g->locks = v->dl_LockList; v->dl_LockList = 0; v->dl_Task = g->port;
        for (p = g->locks; p; p = l->fl.fl_Link) {
            l = BADDR(p); l->fl.fl_Task = g->port;
            for (n = g->nodes; n && n != l->node; n = n->next);
            if (!n) { l->node->next = g->nodes; g->nodes = l->node; }
        }
    }
    Permit();
    return v;
}
/* how many blocks there are, and where */
static void sizes(struct G *g)
{
    struct DosEnvec *e = g->env; ULONG cyl, sig;
    ULONG spb = e->de_SectorPerBlock ? e->de_SectorPerBlock : 1; cyl = e->de_Surfaces * e->de_BlocksPerTrack;
    /* a cylinder need not be a whole number of blocks (1008 sectors, blocks of 16 KB): the partition begins at its sector all the same, and what is left over at its end is not used */
    g->first = e->de_LowCyl * cyl / spb; g->odd = e->de_LowCyl * cyl % spb * e->de_SizeBlock * 4;
    g->total = (e->de_HighCyl - e->de_LowCyl + 1) * cyl / spb; g->reserved = e->de_Reserved; cyl /= spb;
    sig = cyl / (e->de_Surfaces ? e->de_Surfaces : 1); g->row = g->total <= 3600 && sig > AHEAD && sig <= 22 ? sig : AHEAD;
    g->root = (g->reserved + g->total - 1) / 2;
}
static BOOL driver(const UBYTE *n, const char *s) { for (n++; *s && *n == (UBYTE)*s; n++, s++); return !*s && !*n; }     /* n: a BSTR that ends with a 0. Its length does not count: MakeDosNode() has the 0 in it, others not, one board's ROM is wrong */
/* a floppy or a memory card may have another size than the one before: the drive's values follow it, and with them Format and everybody else who reads them */
static void geometry(struct G *g)
{
    struct DosEnvec *e = g->env; struct DriveGeometry d; UBYTE *n = BADDR(g->fssm->fssm_Device);
    if (e->de_LowCyl || !driver(n, "trackdisk.device") && !driver(n, "carddisk.device")) return;
    d.dg_SectorSize = 0;
    if (doio(g, TD_GETGEOMETRY, &d, sizeof(d), 0) || d.dg_SectorSize != e->de_SizeBlock * 4 || !d.dg_Cylinders || d.dg_Cylinders * d.dg_CylSectors < 10) return;
    if (e->de_Surfaces == d.dg_Heads && e->de_BlocksPerTrack == d.dg_TrackSectors && e->de_HighCyl == d.dg_Cylinders - 1) return;
    e->de_Surfaces = d.dg_Heads; e->de_BlocksPerTrack = d.dg_TrackSectors; e->de_HighCyl = d.dg_Cylinders - 1; sizes(g);
}
/* tells input.device that a disk is gone (0) or there (1): intuition passes that on to the windows, Workbench's too. Not waited for: whoever handles it may want something from us.
 * Only for real changes, as 3.1: not after Inhibit(), Format() or when a drive is mounted */
static void say(struct G *g, UWORD k)
{
    struct IOStdReq *io = &g->said[k]; struct InputEvent *e = &g->event[k];
    if (!io->io_Device) { io->io_Message.mn_Node.ln_Type = NT_REPLYMSG; io->io_Message.mn_Length = sizeof(*io); io->io_Message.mn_ReplyPort = g->iport; if (OpenDevice("input.device", 0, (struct IORequest *)io, 0)) { io->io_Device = 0; return; } }
    else if (io->io_Command) { if (!CheckIO((struct IORequest *)io)) return; WaitIO((struct IORequest *)io); }
    e->ie_NextEvent = 0; e->ie_Class = k ? IECLASS_DISKINSERTED : IECLASS_DISKREMOVED; e->ie_SubClass = 0; e->ie_Code = e->ie_Qualifier = 0; e->ie_EventAddress = 0;
    io->io_Command = IND_WRITEEVENT; io->io_Flags = 0; io->io_Data = e; io->io_Length = sizeof(*e); SendIO((struct IORequest *)io);
}
static void kind(struct G *g, ULONG t) { g->ffs = t & 1; g->payload = g->ffs ? g->size : g->size - 24; t &= 7; g->intl = t >= 2; g->cached = t == 4 || t == 5; g->lng = t >= 6; g->most = g->lng ? LONGLEN : NAMELEN; }
static void mount(struct G *g)
{
    ULONG *b, t; UBYTE name[34]; struct DeviceList *v;
    g->foreign = FALSE;
    if (g->inhibit) { g->type = 0x42555359; return; }                       /* BUSY */
    g->type = ID_NO_DISK_PRESENT;
    if (!doio(g, TD_CHANGESTATE, 0, 0, 0) && g->io->iotd_Req.io_Actual) return;
    geometry(g);
    g->prot = !doio(g, TD_PROTSTATUS, 0, 0, 0) && g->io->iotd_Req.io_Actual || narrow(g);
    if (blockio(g, CMD_READ, g->tail->data, 1, 0)) { if (g->io->iotd_Req.io_Error != TDERR_DiskChanged) { g->type = ID_UNREADABLE_DISK; g->foreign = TRUE; g->payload = g->size - 24; } goto done; }
    unhash(g, g->tail); t = g->tail->data[0];
    if (!t || t == (ULONG)ID_NO_DISK_PRESENT) t = ID_NOT_REALLY_DOS;       /* empty; ~0 is flash memory nobody has written to: 3.1 takes it for "no disk" and cannot format the card */
    g->type = t; g->foreign = TRUE; g->ffs = t & 1; g->payload = g->ffs ? g->size : g->size - 24;
    if ((t & ~7) != ID_DOS_DISK) goto done;
    g->type = ID_NOT_REALLY_DOS; kind(g, t);
    g->ok = TRUE;
    /* games have a boot block and nothing more: not a DOS disk, and no question about it */
    g->quiet = TRUE; b = header(g, g->root); g->quiet = FALSE; if (!b || E(b, E_SEC) != ST_ROOT) { g->ok = FALSE; goto done; }
    bstring(name, (UBYTE *)&E(b, E_NAME), NAMELEN);
    if ((v = known(g, name, &E(b, E_CREATED)))) g->listed = TRUE;
    else {
        if (!(v = (struct DeviceList *)MakeDosEntry(name + 1, DLT_VOLUME))) { g->ok = FALSE; goto done; }
        v->dl_Task = g->port; copy(&v->dl_VolumeDate, &E(b, E_CREATED), 12);
    }
    g->type = t; g->foreign = FALSE; g->vol = v; g->used = -1; g->roll = g->root; g->rootsum = b[5]; list(g);
    { struct Watch *w; for (w = g->watches; w; w = w->next) lookup(g, w); }
    if (!g->prot && (b = header(g, g->root)) && !E(b, E_VALID) && !startcheck(g)) { nomap(g); g->bad = TRUE; }
done:
    doio(g, TD_MOTOR, 0, 0, 0); g->motor = FALSE;
}

/* ---- the bitmap ---- */
/* Bit 0 of the first long word behind the sum is the first block after the reserved ones; 1 = free */

#define PER ((g->longs - 1) * 32)
static BOOL finish(struct G *g);
static BOOL step(struct G *g);

/* before anything is changed. Pointers into buffers are out of date after it */
static BOOL begin(struct G *g)
{
    ULONG *b;
    while (g->map) if (!step(g)) return FALSE;          /* the repair first, then the change */
    if (g->bad) FAIL(ERROR_DISK_NOT_VALIDATED);
    if (g->changing) return TRUE;
    if (countused(g), g->used < 0 || !(b = header(g, g->root))) return FALSE;
    E(b, E_VALID) = 0; touch(g, b, SUM); g->changing = TRUE;
    return flushed(g);
}
/* everything to the disk, and the word that it is complete */
static BOOL finish(struct G *g)
{
    struct Held *n; ULONG *b;
    if (!g->changing) return TRUE;
    for (n = g->nodes; n; n = n->next) if (n->changed && !sync(g, n)) return FALSE;
    if (!flushed(g)) return FALSE;
    if (!g->lost) {
        if (!(b = header(g, g->root))) return FALSE;
        E(b, E_VALID) = ~0; DateStamp((struct DateStamp *)&E(b, E_ALTERED)); touch(g, b, SUM);
        if (!flushed(g)) return FALSE;
    }
    doio(g, CMD_UPDATE, 0, 0, 0);
    g->changing = FALSE;
    return TRUE;
}
/* up to want free blocks in a row; the first one, or 0 */
static ULONG take(struct G *g, ULONG want, ULONG *got)
{
    ULONG n = g->total - g->reserved, bit = g->roll - g->reserved, p = bit / PER, i = bit - p * PER, tries, k, at, limit, *b;
    for (tries = 0; tries <= g->pages; tries++, i = 0, p = p + 1 == g->pages ? 0 : p + 1) {
        if (!g->bmfree[p]) continue;
        if (!(b = get(g, g->bmkey[p]))) return 0;
        limit = n - p * PER; if (limit > PER) limit = PER;
        while (i < limit) {
            ULONG v = b[1 + (i >> 5)] >> (i & 31);
            if (!v) { i = (i | 31) + 1; continue; }
            while (!(v & 1)) { v >>= 1; i++; }
            break;
        }
        if (i >= limit) continue;
        at = g->reserved + p * PER + i;
        /* no block gets something new while the disk still has an old use for it: the power may fail in between */
        for (k = 0; k < g->ngone; k++) if (at <= g->gone[k][1] && at + want > g->gone[k][0]) { if (!flushed(g) || !(b = get(g, g->bmkey[p]))) return 0; break; }
        for (k = 0; k < want && i < limit && b[1 + (i >> 5)] & 1UL << (i & 31); k++, i++) b[1 + (i >> 5)] &= ~(1UL << (i & 31));
        touch(g, b, MAP);
        g->bmfree[p] -= k; g->used += k; g->roll = at + k < g->total ? at + k : g->reserved; *got = k;
        return at;
    }
    FAIL(ERROR_DISK_FULL);
}
static BOOL give(struct G *g, ULONG key)
{
    ULONG bit = key - g->reserved, p, m, *b, *w; struct Buf *f;
    if (key < g->reserved || key >= g->total) FAIL(ERROR_NOT_A_DOS_DISK);
    if ((f = look(g, key))) unhash(g, f);               /* what was in it need not be written any more */
    p = bit / PER; bit -= p * PER;
    if (!(b = get(g, g->bmkey[p]))) return FALSE;
    w = b + 1 + (bit >> 5); m = 1UL << (bit & 31);
    if (!(*w & m)) {
        *w |= m; touch(g, b, MAP); g->bmfree[p]++; g->used--;
        for (p = 0; p < g->ngone && (key + 8 < g->gone[p][0] || key > g->gone[p][1] + 8); p++);
        if (p == GONE) p--;
        else if (p == g->ngone) { g->ngone++; g->gone[p][0] = g->gone[p][1] = key; }
        if (key < g->gone[p][0]) g->gone[p][0] = key;
        if (key > g->gone[p][1]) g->gone[p][1] = key;
    }
    return TRUE;
}

/* ---- the directory cache: DOS\4 and DOS\5 have a copy of all entries of a drawer in one place ---- */

#define RECS(b) ((UBYTE *)((b) + 6))
#define MOST (g->size - 24)
static ULONG reclen(const UBYTE *r) { return (25 + r[23] + r[24 + r[23]] + 1) & ~1; }
static ULONG lenof(ULONG name, ULONG comment) { return (25 + name + comment + 1) & ~1; }
static ULONG record(struct G *g, ULONG *b, UBYTE *r)
{
    struct Entry e; UWORD *w = (UWORD *)r; ULONG nl, cl;
    entry(g, b, &e); nl = *e.name; cl = *e.comment;
    copy(r, &e.key, 12); copy(r + 12, &e.owner, 4); w[8] = e.date[0]; w[9] = e.date[1]; w[10] = e.date[2]; r[22] = e.type;
    copy(r + 23, e.name, nl + 1); copy(r + 24 + nl, e.comment, cl + 1); if (!(nl + cl & 1)) r[25 + nl + cl] = 0;
    return lenof(nl, cl);
}
/* a block of the drawer's cache with room for so many bytes; makes one if there is none */
static ULONG space(struct G *g, ULONG dir, ULONG len)
{
    ULONG *b, k, last = 0, i, at, n;
    if (!(b = header(g, dir))) return 0;
    for (k = E(b, E_EXT); k; last = k, k = b[4]) {
        if (!(b = good(g, k, T_DIRCACHE))) return 0;
        for (at = i = 0; i < b[3] && at < MOST; i++) at += reclen(RECS(b) + at);
        if (at + len <= MOST) return k;
    }
    if (!(k = take(g, 1, &n)) || !(b = fresh(g, k, T_DIRCACHE))) return 0;
    b[2] = dir; touch(g, b, SUM);
    if (last) { if (!(b = good(g, last, T_DIRCACHE))) return 0; b[4] = k; } else { if (!(b = header(g, dir))) return 0; E(b, E_EXT) = k; }
    touch(g, b, SUM);
    return k;
}
/* somebody lists the drawer: its place in the cache moves along. len bytes have gone from (or, less than 0, come to) block k at that place */
static void moved(struct G *g, ULONG k, ULONG at, LONG len, LONG count)
{
    BPTR p; struct Lock *l;
    for (p = g->locks; p; p = l->fl.fl_Link) { l = BADDR(p); if (l->heads && l->listing && l->heads[0] == k && (UWORD)l->heads[1] > at) l->heads[1] -= ((ULONG)count << 16) + len; }
}
static BOOL cacheout(struct G *g, ULONG dir, ULONG key)
{
    ULONG *b, k, last = 0, i, at, len, next; UBYTE *r; BPTR p; struct Lock *l;
    if (!g->cached) return TRUE;
    if (!(b = header(g, dir))) return FALSE;
    for (k = E(b, E_EXT); k; last = k, k = b[4]) {
        if (!(b = good(g, k, T_DIRCACHE))) return FALSE;
        for (at = i = 0; i < b[3] && at < MOST; i++, at += len) {
            r = RECS(b) + at; len = reclen(r);
            if (*(ULONG *)r != key) continue;
            for (i = at + len; i < MOST; i++, r++) *r = r[len];
            moved(g, k, at, len, 1); b[3]--; next = b[4]; touch(g, b, SUM);
            if (b[3] || !last) return TRUE;
            if (!(b = good(g, last, T_DIRCACHE))) return FALSE;         /* an empty one is given back, but for the first */
            b[4] = next; touch(g, b, SUM);
            for (p = g->locks; p; p = l->fl.fl_Link) { l = BADDR(p); if (l->heads && l->listing && l->heads[0] == k) { l->heads[0] = next; l->heads[1] = 0; } }
            return give(g, k);
        }
    }
    return TRUE;
}
static BOOL cachein(struct G *g, ULONG dir, ULONG *b)
{
    UBYTE r[136] __attribute__((aligned(4))); ULONG len, k, i, at;
    if (!g->cached) return TRUE;
    len = record(g, b, r);
    if (!(k = space(g, dir, len)) || !(b = good(g, k, T_DIRCACHE))) return FALSE;
    for (at = i = 0; i < b[3]; i++) at += reclen(RECS(b) + at);
    copy(RECS(b) + at, r, len); b[3]++; touch(g, b, SUM);
    return TRUE;
}
/* the entry has changed */
static BOOL cached(struct G *g, ULONG key)
{
    UBYTE r[136] __attribute__((aligned(4))); ULONG *b, dir, k, i, at, len, n; UBYTE *o;
    if (!g->cached || key == g->root) return TRUE;
    if (!(b = header(g, key))) return FALSE;
    dir = E(b, E_PARENT); n = record(g, b, r);
    if (!(b = header(g, dir))) return FALSE;
    for (k = E(b, E_EXT); k; k = b[4]) {
        if (!(b = good(g, k, T_DIRCACHE))) return FALSE;
        for (at = i = 0; i < b[3] && at < MOST; i++, at += len) {
            o = RECS(b) + at; len = reclen(o);
            if (*(ULONG *)o != key) continue;
            if (len == n) { copy(o, r, n); touch(g, b, SUM); return TRUE; }
            return space(g, dir, n) && cacheout(g, dir, key) && (b = header(g, key)) && cachein(g, dir, b);
        }
    }
    return (b = header(g, key)) && cachein(g, dir, b);
}

/* ---- drawers ---- */

static BOOL dated(struct G *g, ULONG key)
{
    ULONG *b = header(g, key);
    if (!b) return FALSE;
    DateStamp((struct DateStamp *)dateof(g, b)); touch(g, b, SUM);
    return cached(g, key);
}
static BOOL sync(struct G *g, struct Held *n)
{
    ULONG *b = header(g, n->key);
    if (!b) return FALSE;
    E(b, E_SIZE) = n->size; E(b, E_PROT) &= ~FIBF_ARCHIVE; DateStamp((struct DateStamp *)dateof(g, b)); touch(g, b, SUM); n->changed = FALSE;
    return cached(g, n->key);
}
/* a header that has its name comes into a drawer: the chains go by block numbers */
static BOOL chainin(struct G *g, ULONG dir, ULONG key)
{
    ULONG *b, h, next, prev = 0;
    if (!(b = header(g, key))) return FALSE;
    h = B_TABLE + hashof(g, nameof(g, b) + 1, *nameof(g, b));
    if (!(b = header(g, dir))) return FALSE;
    for (next = b[h]; next && next < key; prev = next, next = E(b, E_CHAIN)) if (!(b = header(g, next))) return FALSE;
    if (!(b = header(g, key))) return FALSE;
    E(b, E_PARENT) = dir; E(b, E_CHAIN) = next; touch(g, b, SUM);
    if (!cachein(g, dir, b)) return FALSE;
    if (!(b = header(g, prev ? prev : dir))) return FALSE;
    if (prev) E(b, E_CHAIN) = key; else b[h] = key;
    touch(g, b, SUM);
    return dated(g, dir);
}
static BOOL chainout(struct G *g, ULONG key)
{
    ULONG *b, h, at, next, dir, prev = 0; BPTR p; struct Lock *l;
    if (!(b = header(g, key))) return FALSE;
    h = hashof(g, nameof(g, b) + 1, *nameof(g, b)); next = E(b, E_CHAIN); dir = E(b, E_PARENT);
    if (!(b = header(g, dir))) return FALSE;
    for (at = b[B_TABLE + h]; at != key; prev = at, at = E(b, E_CHAIN)) { if (!at) FAIL(ERROR_NOT_A_DOS_DISK); if (!(b = header(g, at))) return FALSE; }
    if (prev) E(b, E_CHAIN) = next; else b[B_TABLE + h] = next;
    touch(g, b, SUM);
    if (!g->cached) for (p = g->locks; p; p = l->fl.fl_Link) { l = BADDR(p); if (l->heads && l->listing && l->heads[h] == key) l->heads[h] = next; }
    return cacheout(g, dir, key) && dated(g, dir);
}

struct Leaf { ULONG dir; const UBYTE *s; LONG n; };             /* the last part of a name, and the drawer that it belongs in */
static BOOL split(struct G *g, BPTR lock, BPTR name, struct Leaf *l)
{
    LONG n, m; const UBYTE *s = plain(name, &n); ULONG *b;
    for (m = n; m && s[m - 1] != '/'; m--);
    if (!(b = walkto(g, lockkey(g, lock), s, m, 0))) return FALSE;
    if ((LONG)E(b, E_SEC) < 0) FAIL(ERROR_OBJECT_WRONG_TYPE);
    l->dir = keyof_(g, b); l->s = s + m; l->n = n - m > g->most ? g->most : n - m;
    return TRUE;
}
static BOOL badname(const UBYTE *s, LONG n) { while (n--) if (*s == ':' || *s++ == '/') return TRUE; return FALSE; }
static BOOL vacant(struct G *g, BPTR lock, BPTR name, struct Leaf *l)
{
    struct Path p; p.left = 0;
    if (walk(g, lockkey(g, lock), name, &p)) FAIL(p.left ? ERROR_IS_SOFT_LINK : ERROR_OBJECT_EXISTS);
    if (g->err != ERROR_OBJECT_NOT_FOUND || !split(g, lock, name, l)) return FALSE;
    if (!l->n) FAIL(ERROR_OBJECT_NOT_FOUND);
    if (badname(l->s, l->n)) FAIL(ERROR_INVALID_COMPONENT_NAME);
    return TRUE;
}
/* long names: the comment stays behind the new name if it fits there; if not it must have its block already (note()) */
static void setname(struct G *g, ULONG *b, const UBYTE *s, LONG n)
{
    UBYTE *d = nameof(g, b), c[82]; LONG i, max = 32; c[0] = 0;
    if (g->lng && E(b, E_SEC) != ST_ROOT) { max = L_BYTES; if (!E(b, L_NOTE)) bstring(c, d + 1 + *d, 79); if (n + c[0] + 2 > max) c[0] = 0; }
    for (i = 0; i < max; i++) d[i] = 0;
    d[0] = n; copy(d + 1, s, n); if (max > 32) copy(d + 1 + n, c, c[0] + 1);
}
/* long names: a comment for an entry with a name of n characters, in the block that it needs then, or in none. The name stays */
static BOOL note(struct G *g, ULONG key, LONG n, const UBYTE *s)
{
    ULONG *b, k, got; UBYTE *d; LONG i, cl = *s; UBYTE c[80];
    copy(c, s, cl + 1);
    if (!(b = header(g, key))) return FALSE;
    k = E(b, L_NOTE);
    if (n + cl + 2 > L_BYTES) {
        if (k) { if (!(b = good(g, k, T_COMMENT))) return FALSE; for (i = 0; i < 80; i++) ((UBYTE *)(b + 6))[i] = 0; }
        else if (!(k = take(g, 1, &got)) || !(b = fresh(g, k, T_COMMENT))) return FALSE;
        b[2] = key; copy(b + 6, c, cl + 1); touch(g, b, SUM);
        cl = 0; got = k; k = 0;
    } else got = 0;
    if (!(b = header(g, key))) return FALSE;
    d = nameof(g, b); d += 1 + *d; for (i = *nameof(g, b) + 1; i < L_BYTES; i++) *d++ = 0;
    E(b, L_NOTE) = got; if (cl) copy(nameof(g, b) + 1 + *nameof(g, b), c, cl + 1);
    touch(g, b, SUM);
    return !k || give(g, k);
}
/* a new entry; its block, or 0 */
static ULONG make(struct G *g, struct Leaf *l, LONG sec)
{
    ULONG key, *b, cache = 0, n; LONG e;
    if (!begin(g) || g->cached && !space(g, l->dir, lenof(l->n, 0)) || !(key = take(g, 1, &n))) return 0;
    if (sec == ST_USERDIR && g->cached) {
        if (!(cache = take(g, 1, &n))) { e = g->err; give(g, key); FAIL(e); }
        if (!(b = fresh(g, cache, T_DIRCACHE))) return 0;
        b[2] = key; touch(g, b, SUM | NEW);
    }
    if (!(b = fresh(g, key, T_HEADER))) return 0;
    E(b, E_SEC) = sec; E(b, E_EXT) = cache; DateStamp((struct DateStamp *)dateof(g, b)); setname(g, b, l->s, l->n); touch(g, b, SUM);
    if (!chainin(g, l->dir, key)) return 0;
    if (sec == ST_FILE) g->names = 1; else { g->names = 2; changed(g, key, l->dir); }           /* a new file is told of when it is closed */
    return key;
}
static LONG makedir(struct G *g, BPTR lock, BPTR name)
{
    struct Leaf l; ULONG k;
    if (!vacant(g, lock, name, &l)) { ULONG *b; if (g->err != ERROR_OBJECT_EXISTS) return 0; if ( (b = walk(g, lockkey(g, lock), name, 0)) && held(g, keyof_(g, b))) FAIL(ERROR_OBJECT_IN_USE); if (g->err == ERROR_IS_SOFT_LINK) g->err = ERROR_OBJECT_EXISTS; return 0; }
    if (!(k = make(g, &l, ST_USERDIR))) return 0;
    return newlock(g, k, EXCLUSIVE_LOCK);
}
static LONG makelink(struct G *g, BPTR lock, BPTR name, LONG to, LONG soft)
{
    struct Leaf l; ULONG k, *b, first, real; LONG n = 0, sec = ST_SOFTLINK; const UBYTE *s = (UBYTE *)to;
    if (!vacant(g, lock, name, &l)) return 0;
    if (soft) { while (s[n]) n++; if (n >= (LONG)g->table * 4) FAIL(ERROR_LINE_TOO_LONG); if (!(k = make(g, &l, sec)) || !(b = header(g, k))) return 0; copy(b + B_TABLE, s, n); touch(g, b, SUM); return DOSTRUE; }
    if (!here(g, to) || !(b = header(g, real = lockkey(g, to)))) return 0;
    if (E(b, E_SEC) == ST_ROOT) FAIL(ERROR_OBJECT_WRONG_TYPE);
    first = E(b, E_LINK); sec = (LONG)E(b, E_SEC) < 0 ? ST_LINKFILE : ST_LINKDIR;
    if (!(k = make(g, &l, sec)) || !(b = header(g, k))) return 0;
    E(b, E_REAL) = real; E(b, E_LINK) = first; touch(g, b, SUM);
    if (!(b = header(g, real))) return 0;
    E(b, E_LINK) = k; touch(g, b, SUM);
    return DOSTRUE;
}

/* ---- files get shorter and longer ---- */

/* the size in the header goes along at once, date and cache follow when the file is closed: if the power fails the blocks fit */
static BOOL sized(struct G *g, struct Held *h)
{
    ULONG *b = header(g, h->key);
    if (!b) return FALSE;
    if (E(b, E_SIZE) != h->size) { E(b, E_SIZE) = h->size; touch(g, b, SUM); }
    return TRUE;
}
static BOOL cut(struct G *g, struct File *f, ULONG to)
{
    struct Held *n = f->l.node; ULONG keep = (to + g->payload - 1) / g->payload, no = keep ? (keep - 1) / g->table : 0, *b = listblock(g, f, no), at = f->list, i, k, next, type = no ? T_LIST : T_HEADER;
    if (!b) return FALSE;
    next = E(b, E_EXT); keep -= no * g->table;
    E(b, E_EXT) = 0; b[B_COUNT] = keep; if (!no && !keep) b[B_NEXTDATA] = 0;
    touch(g, b, SUM); n->size = to; n->changed = TRUE; n->gen++; g->aheadn = 0;
    if (!sized(g, n) || !(b = good(g, at, type))) return FALSE;
    if (keep && !g->ffs) { if (!(b = get(g, b[B_TABLE + g->table - keep]))) return FALSE; b[3] = to - (to - 1) / g->payload * g->payload; b[B_NEXTDATA] = 0; touch(g, b, SUM); }
    for (i = keep;; i = 0) {
        for (; i < g->table; i++) {
            if (!(b = good(g, at, type))) return FALSE;
            if (!(k = b[B_TABLE + g->table - 1 - i])) break;
            b[B_TABLE + g->table - 1 - i] = 0; touch(g, b, SUM);
            if (!give(g, k)) return FALSE;
        }
        if (type == T_LIST && at != f->list && !give(g, at)) return FALSE;
        if (!next) return TRUE;
        at = next; type = T_LIST; if (!(b = good(g, at, type))) return FALSE;
        next = E(b, E_EXT);
    }
}
/* from = 0: only longer; what is in the new blocks does not matter */
/* a block that will be wanted again soon */
static void stay(struct G *g, ULONG block) { struct Buf *b = look(g, block); if (b && b != g->head) { unlink_(g, b); tofront(g, b); } }
/* whole blocks straight from where they are. Their list block lies in front of them on the disk; if it is new too, it goes first: then the drive need not come back for it */
static BOOL onemore(struct G *g, ULONG file, ULONG list, ULONG type, ULONG x)
{
    ULONG *b;
    if (!(b = fresh(g, x, T_LIST))) return FALSE;
    E(b, E_PARENT) = file; E(b, E_SEC) = ST_FILE; touch(g, b, SUM);
    if (!(b = good(g, list, type))) return FALSE;
    E(b, E_EXT) = x; touch(g, b, SUM);
    return TRUE;
}
struct Direct { ULONG key, n, list, size; BOOL bad; const UBYTE *from; };       /* size: of the file without them */
static BOOL direct(struct G *g, struct Direct *d)
{
    struct Buf *b; ULONG i, n = d->n;
    d->n = 0;
    if (!n) return TRUE;
    if (stagein(g, d->key, n, d->list, d->from)) { for (i = 0; i < n; i++) if ((b = look(g, d->key + i))) unhash(g, b); return TRUE; }
    if (!stageout(g)) { d->bad = TRUE; return FALSE; }         /* before the look at the list block: it may be among them */
    if ((b = look(g, d->list)) && b->dirty == (SUM | NEW) && b->data[B_TYPE] == T_LIST) {      /* the header changes once more when the file is closed */
        summed(g, b); if (!transfer(g, CMD_WRITE, d->list, 1, b->data)) { d->bad = TRUE; return FALSE; }
        b->dirty = 0; g->ndirty--;
    }
    for (i = 0; i < n; i++) if ((b = look(g, d->key + i))) unhash(g, b);
    if (transfer(g, CMD_WRITE, d->key, n, (void *)d->from)) return TRUE;
    d->bad = TRUE; return FALSE;
}
static LONG writefile(struct G *g, struct File *f, const UBYTE *from, LONG len)
{
    struct Held *h = f->l.node; ULONG left = len, start = f->pos, *b, *d; LONG e; struct Direct wait;
    wait.n = 0; wait.bad = FALSE;
    if (!(b = header(g, h->key))) return -1;
    if (from && E(b, E_PROT) & FIBF_WRITE) { g->err = ERROR_WRITE_PROTECTED; return -1; }
    f->wrote = TRUE;
    if (len <= 0) { g->err = len; return 0; }
    if (!begin(g)) return -1;
    g->aheadn = 0; h->changed = TRUE;
    while (left) {
        ULONG blk, in, slot, no, key, k = 1, m, n, have = (h->size + g->payload - 1) / g->payload; BOOL new = FALSE;
        if (g->ffs) { blk = f->pos >> g->shift; in = f->pos & (g->size - 1); } else { blk = f->pos / g->payload; in = f->pos - blk * g->payload; }
        no = blk / g->table; slot = blk - no * g->table;
        if (blk < have) {
            ULONG *t;
            if (!(b = listblock(g, f, no))) goto bad;
            t = b + B_TABLE + g->table - 1 - slot; key = *t;
            if (g->ffs && !in) { m = left >> g->shift; if (m > g->table - slot) m = g->table - slot; if (m > have - blk) m = have - blk; while (k < m && t[-(LONG)k] == key + k) k++; }
            if (key < g->reserved || key >= g->total) { g->err = ERROR_NOT_A_DOS_DISK; goto bad; }
        } else {
            ULONG want = (left + g->payload - 1) / g->payload, last = 0, list, more = 0, next;
            new = TRUE;
            if (want > g->table - slot) want = g->table - slot;
            if (blk) { if (!(b = listblock(g, f, (blk - 1) / g->table))) goto bad; last = b[B_TABLE + g->table - 1 - (blk - 1) % g->table]; }
            list = f->list;
            if (!slot && no && !E(b, E_EXT)) more = 1;
            next = slot + want == g->table && left > want * g->payload;     /* it goes on after this table: the next list block is taken now, so that this one is complete before it is written */
            if (!(key = take(g, want + more + next, &k))) goto bad;
            if (more) {
                ULONG x = key++;
                if (!--k && !(key = take(g, want, &k))) { e = g->err; give(g, x); g->err = e; goto bad; }
                if (!onemore(g, h->key, list, no == 1 ? T_HEADER : T_LIST, x)) goto bad;
            }
            if (!(b = listblock(g, f, no))) goto bad;
            if (k > want) {
                k = want;
                if (!onemore(g, h->key, f->list, no ? T_LIST : T_HEADER, key + k) || !(b = listblock(g, f, no))) goto bad;
            }
            for (m = 0; m < k; m++) b[B_TABLE + g->table - 1 - slot - m] = key + m;
            b[B_COUNT] = slot + k; if (!blk) b[B_NEXTDATA] = key;
            touch(g, b, SUM);
            if (!g->ffs && blk) { if (!(b = get(g, last))) goto bad; b[B_NEXTDATA] = key; touch(g, b, SUM); }
        }
        m = left >> g->shift; if (m > k) m = k;
        if (g->ffs && !from) { n = (k << g->shift) - in; if (n > left) n = left; f->pos += n; left -= n; k = 0; }
        else if (g->ffs && !in && m >= (g->row > AHEAD ? 2 * g->row : AHEAD / 2) && !(((ULONG)from | (ULONG)from + (m << g->shift) - 1) & ~g->mask & ~1UL) && !((ULONG)from & 1)) {      /* whole blocks: straight from where they are */
            if (!direct(g, &wait)) goto bad;            /* one piece waits until the next has its place: then its list block is complete */
            wait.key = key; wait.n = m; wait.list = f->list; wait.from = from; wait.size = h->size;
            n = m << g->shift; f->pos += n; from += n; left -= n; key += m; k -= m;
        }
        for (; k && left; k--, key++, blk++, in = 0) {
            if (new && !(k & 7)) { stay(g, h->key); stay(g, f->list); }
            n = g->payload - in; if (n > left) n = left;
            if (!(d = new || g->ffs && n == g->size ? fresh(g, key, !g->ffs ? T_DATA : n == g->size ? WHOLE : 0) : get(g, key))) goto bad;
            if (g->ffs) b = d;
            else { if (new) { d[1] = h->key; d[2] = blk + 1; d[4] = k > 1 ? key + 1 : 0; } if (d[3] < in + n) d[3] = in + n; b = d + 6; }
            if (from) { if (!(((ULONG)from | in) & 1)) CopyMem((void *)from, (UBYTE *)b + in, n); else copy((UBYTE *)b + in, from, n); from += n; }
            touch(g, d, g->ffs ? RAW : SUM); f->pos += n; left -= n;
            if (f->pos > h->size) h->size = f->pos;
        }
        if (f->pos > h->size) h->size = f->pos;
    }
    if (!direct(g, &wait)) goto bad;
    if (!sized(g, h)) return -1;
    g->err = 0;
    return len;
bad:
    e = g->err; direct(g, &wait); if (wait.bad) h->size = wait.size;
    cut(g, f, h->size); g->err = e; f->pos = start;                 /* blocks that were taken and hold nothing yet */
    return -1;
}
static LONG setsize(struct G *g, struct File *f, LONG off, LONG mode)
{
    ULONG from = mode == OFFSET_BEGINNING ? 0 : mode == OFFSET_CURRENT ? f->pos : f->l.node->size, to = from + off, old = f->l.node->size; BPTR p; struct File *o; LONG r;
    if (off < 0 ? to > from : (LONG)to < 0) { g->err = ERROR_SEEK_ERROR; return -1; }
    for (p = g->locks; p; p = o->l.fl.fl_Link) { o = BADDR(p); if (o != f && o->l.file && o->l.node == f->l.node && o->pos > to) to = o->pos; }      /* others are further on */
    if (!begin(g)) return -1;
    if (to <= old) { if (!cut(g, f, to)) return -1; f->pos = to; f->wrote = TRUE; return to; }
    from = f->pos; f->pos = old; r = writefile(g, f, 0, to - old); f->pos = from;
    if (r < 0) { r = g->err; cut(g, f, old); g->err = r; return -1; }
    return to;
}
static LONG openwrite(struct G *g, LONG type, BPTR fh, BPTR lock, BPTR name)
{
    struct Path p; ULONG *b, key; struct Leaf l; struct Held *n; struct File *f; LONG r;
    p.left = 0;
    if ((b = walk(g, lockkey(g, lock), name, &p))) {
        if (E(b, E_SEC) == ST_SOFTLINK) FAIL(ERROR_IS_SOFT_LINK);         /* 3.1 has 203 for a new file on an FFS disk, so that nothing can be saved there */
        if (type == ACTION_FINDUPDATE) return openfile(g, type, fh, lock, name);
        if ((LONG)E(b, E_SEC) > 0) FAIL(ERROR_OBJECT_EXISTS);
        if (E(b, E_PROT) & FIBF_WRITE) FAIL(ERROR_WRITE_PROTECTED);
        if (E(b, E_PROT) & FIBF_DELETE) FAIL(ERROR_DELETE_PROTECTED);
        key = b[B_KEY];
        if (held(g, key)) FAIL(ERROR_OBJECT_IN_USE);
        l.dir = E(b, E_PARENT);
        if (!begin(g) || !dated(g, l.dir)) return 0;
    } else if (!vacant(g, lock, name, &l) || !(key = make(g, &l, ST_FILE))) return 0;
    if (!(n = hold(g, key, type == ACTION_FINDOUTPUT))) return 0;
    if (!(b = header(g, key)) || !(r = openkey(g, BADDR(fh), n, b, type))) { release(g, n); return 0; }
    f = (struct File *)((struct FileHandle *)BADDR(fh))->fh_Arg1;
    if (n->size && !cut(g, f, 0)) { r = g->err; closefile(g, f); FAIL(r); }
    n->changed = f->wrote = TRUE;
    return r;
}

/* ---- entries go and move ---- */

static LONG discard(struct G *g, BPTR lock, BPTR name)
{
    struct Leaf l; struct File f; struct Held h; ULONG *b, key, k, i, link, real, text; LONG sec;
    if (!split(g, lock, name, &l)) return 0;
    if (!l.n) FAIL(ERROR_OBJECT_NOT_FOUND);
    if (!(b = header(g, l.dir)) || !(b = find(g, b, l.s, l.n))) return 0;
    key = b[B_KEY]; sec = E(b, E_SEC); link = sec == ST_FILE || sec == ST_USERDIR ? E(b, E_LINK) : 0; text = g->lng ? E(b, L_NOTE) : 0;
    if (sec == ST_USERDIR) for (i = 0; i < g->table; i++) if (b[B_TABLE + i]) FAIL(ERROR_DIRECTORY_NOT_EMPTY);
    if (held(g, key)) FAIL(ERROR_OBJECT_IN_USE);
    if (E(b, E_PROT) & FIBF_DELETE) FAIL(ERROR_DELETE_PROTECTED);
    if (!begin(g)) return 0;
    changed(g, key, l.dir); g->names = 2;
    if (text && !give(g, text)) return 0;
    if (link) {                 /* there are links to it: it takes the place of the first one, so its blocks can stay as they are */
        ULONG keep[E_OWNER], next, dir;
        if (!(b = header(g, link))) return 0;
        copy(keep, &E(b, E_OWNER), sizeof(keep)); next = E(b, E_LINK); dir = E(b, E_PARENT);
        if (!chainout(g, link) || !give(g, link) || !chainout(g, key) || !(b = header(g, key))) return 0;
#define KEEP(n) keep[E_OWNER - (n)]
        E(b, E_OWNER) = KEEP(E_OWNER); E(b, E_PROT) = KEEP(E_PROT); E(b, E_LINK) = next;
        if (g->lng) { copy(&E(b, L_BOTH), &KEEP(L_BOTH), L_BYTES); text = E(b, L_NOTE) = KEEP(L_NOTE); } else { text = 0; copy(&E(b, E_COMMENT), &KEEP(E_COMMENT), 80); copy(&E(b, E_NAME), &KEEP(E_NAME), 32); }
        touch(g, b, SUM);
        if (text) { if (!(b = good(g, text, T_COMMENT))) return 0; b[2] = key; touch(g, b, SUM); }
        return chainin(g, dir, key) ? DOSTRUE : 0;
    }
    if (sec == ST_LINKFILE || sec == ST_LINKDIR) {
        real = E(b, E_REAL); link = E(b, E_LINK);
        if (!(b = header(g, real))) return 0;
        while (E(b, E_LINK) && E(b, E_LINK) != key) if (!(b = header(g, E(b, E_LINK)))) return 0;
        if (E(b, E_LINK)) { E(b, E_LINK) = link; touch(g, b, SUM); }
    }
    if (!chainout(g, key)) return 0;
    if (sec == ST_FILE) {
        for (i = 0; i < sizeof(f) / 4; i++) ((ULONG *)&f)[i] = 0;
        h.key = key; h.gen = 0; h.size = 0; f.l.node = &h; f.list = f.exts[0] = key; f.stride = f.known = 1;
        if (!cut(g, &f, 0)) return 0;
    }
    if (sec == ST_USERDIR && g->cached) {
        if (!(b = header(g, key))) return 0;
        for (k = E(b, E_EXT); k; k = i) { if (!(b = good(g, k, T_DIRCACHE))) return 0; i = b[4]; if (!give(g, k)) return 0; }
    }
    return give(g, key) ? DOSTRUE : 0;
}
static LONG move(struct G *g, BPTR lock, BPTR name, BPTR lock2, BPTR name2)
{
    struct Leaf l, m; ULONG *b, key, k; LONG sec, cl; struct Held *n; UBYTE c[82];
    if (!split(g, lock, name, &l)) return 0;
    if (!l.n) FAIL(ERROR_OBJECT_NOT_FOUND);
    if (!(b = header(g, l.dir)) || !(b = find(g, b, l.s, l.n))) return 0;
    key = b[B_KEY]; sec = E(b, E_SEC); { struct Entry e; entry(g, b, &e); bstring(c, e.comment, 79); cl = c[0]; }
    if (!split(g, lock2, name2, &m)) return 0;
    if (!m.n || badname(m.s, m.n)) FAIL(ERROR_INVALID_COMPONENT_NAME);
    if (!(b = header(g, m.dir))) return 0;
    if ((b = find(g, b, m.s, m.n))) { if (b[B_KEY] != key) FAIL(ERROR_OBJECT_EXISTS); }
    else if (g->err != ERROR_OBJECT_NOT_FOUND) return 0;
    if ((n = held(g, key)) && n->users < 0) FAIL(ERROR_OBJECT_IN_USE);
    if (sec == ST_USERDIR) for (k = m.dir; k != g->root; k = E(b, E_PARENT)) { if (k == key) FAIL(ERROR_OBJECT_IN_USE); if (!(b = header(g, k))) return 0; }
    if (!begin(g) || g->cached && !space(g, m.dir, lenof(m.n, cl)) || g->lng && m.n + cl + 2 > L_BYTES && !note(g, key, m.n, c) || !chainout(g, key) || !(b = header(g, key))) return 0;
    setname(g, b, m.s, m.n); touch(g, b, SUM); if (g->lng && E(b, L_NOTE) && !note(g, key, m.n, c)) return 0;
    changed(g, key, l.dir); changed(g, key, m.dir); g->names = 2;
    return chainin(g, m.dir, key) ? DOSTRUE : 0;
}
static LONG attribute(struct G *g, LONG t, BPTR lock, BPTR name, LONG v)
{
    ULONG *b, key; UBYTE *s = BADDR(v), *c; struct Held *n; LONG i; struct Leaf l;
    if (g->lng && t == ACTION_SET_COMMENT && split(g, lock, name, &l) && l.n) { if (!(b = header(g, l.dir)) || !(b = find(g, b, l.s, l.n))) return 0; }    /* as 3.2: a link has its own */
    else if (!(b = walk(g, lockkey(g, lock), name, 0))) return 0;
    if (E(b, E_SEC) == ST_ROOT) FAIL(ERROR_OBJECT_WRONG_TYPE);
    if (t == ACTION_SET_COMMENT && s[0] > 79) FAIL(ERROR_COMMENT_TOO_BIG);
    key = b[B_KEY];
    if ((n = held(g, key)) && n->users < 0) FAIL(ERROR_OBJECT_IN_USE);
    if (!begin(g) || !(b = header(g, key)) || g->cached && t == ACTION_SET_COMMENT && !space(g, E(b, E_PARENT), lenof(*nameof(g, b), s[0])) || !(b = header(g, key))) return 0;
    switch (t) {
    case ACTION_SET_PROTECT: E(b, E_PROT) = v; break;
    case ACTION_SET_OWNER: E(b, E_OWNER) = v; break;
    case ACTION_SET_DATE: copy(dateof(g, b), (void *)v, 12); break;
    case ACTION_SET_COMMENT: if (g->lng) { if (!note(g, key, *nameof(g, b), s) || !(b = header(g, key))) return 0; break; } c = (UBYTE *)&E(b, E_COMMENT); for (i = 0; i < 80; i++) c[i] = i <= s[0] ? s[i] : 0; break;
    }
    touch(g, b, SUM); changed(g, key, 0);
    if (!cached(g, key)) return 0;
    if (t == ACTION_SET_PROTECT || t == ACTION_SET_OWNER) while ((b = header(g, key)) && (key = E(b, E_LINK))) {       /* the links to it have them, too */
        if (!(b = header(g, key))) return 0;
        if (t == ACTION_SET_PROTECT) E(b, E_PROT) = v; else E(b, E_OWNER) = v;
        touch(g, b, SUM); if (!cached(g, key)) return 0;
    }
    return DOSTRUE;
}
static LONG changemode(struct G *g, LONG what, BPTR o, LONG mode)
{
    struct Lock *l; BOOL alone = mode == EXCLUSIVE_LOCK;             /* not for MODE_NEWFILE: as 3.1 */
    struct Held *n;
    if (what == CHANGE_LOCK) l = BADDR(o); else if (what == CHANGE_FH) l = (struct Lock *)((struct FileHandle *)BADDR(o))->fh_Arg1; else FAIL(ERROR_OBJECT_WRONG_TYPE);
    if (!l) FAIL(ERROR_OBJECT_WRONG_TYPE);
    if (l->magic != MAGIC) FAIL(ERROR_INVALID_LOCK);
    n = l->node;
    if (alone && n->users > 1) FAIL(ERROR_OBJECT_IN_USE);
    if (alone) n->users = -1; else if (n->users < 0) n->users = 1;
    l->fl.fl_Access = mode;
    return DOSTRUE;
}

/* ---- the whole disk ---- */

static LONG relabel(struct G *g, UBYTE *s)
{
    ULONG *b; struct DosList *n; BPTR old; UBYTE name[34];
    if (!s[0] || s[0] > NAMELEN || badname(s + 1, s[0])) FAIL(ERROR_INVALID_COMPONENT_NAME);
    bstring(name, s, NAMELEN);
    if (!begin(g) || !(b = header(g, g->root))) return 0;
    if (!(n = MakeDosEntry(name + 1, DLT_VOLUME))) FAIL(ERROR_NO_FREE_STORE);
    setname(g, b, s + 1, s[0]); touch(g, b, SUM);
    old = g->vol->dl_Name; g->vol->dl_Name = n->dol_Name; n->dol_Name = old;            /* the old name goes with the new node; if somebody reads the list just now it stays */
    if (AttemptLockDosList(LDF_VOLUMES | LDF_WRITE)) { FreeDosEntry(n); UnLockDosList(LDF_VOLUMES | LDF_WRITE); }
    return dated(g, g->root) ? DOSTRUE : 0;
}
static LONG format(struct G *g, UBYTE *s, ULONG type)
{
    ULONG n = g->total - g->reserved, pages = (n + PER - 1) / PER, *b, key = g->root + 1, first, ext = 0, last, p, i, at, used; BOOL ok;
    if (!g->inhibit) FAIL(ERROR_OBJECT_IN_USE);
    if (narrow(g)) FAIL(ERROR_DISK_WRITE_PROTECTED);
    if (!s[0] || s[0] > NAMELEN || badname(s + 1, s[0]) || (type & ~7) != ID_DOS_DISK) FAIL(ERROR_INVALID_COMPONENT_NAME);
    forget(g); kind(g, type); g->lost = FALSE;
    if (!(b = fresh(g, 0, 0))) return 0;
    b[0] = type;
    if (!(b = fresh(g, g->root, T_HEADER))) return 0;
    b[B_KEY] = 0; b[3] = g->table; E(b, E_SEC) = ST_ROOT; E(b, E_VALID) = ~0; setname(g, b, s + 1, s[0]); DateStamp((struct DateStamp *)&E(b, E_CREATED));
    if (g->cached) { E(b, E_EXT) = key; touch(g, b, SUM); if (!(b = fresh(g, key++, T_DIRCACHE))) return 0; b[2] = g->root; touch(g, b, SUM); }
    first = key; last = pages > 25 ? (pages - 25 + g->longs - 2) / (g->longs - 1) : 0; used = key - g->root + pages + last; ext = first + pages;
    if (g->root + used > g->total) FAIL(ERROR_DISK_FULL);
    for (p = 0; p < pages; p++, key++) {                /* the pages in a row, then the blocks that hold the numbers of the 26th and later ones */
        if (!(b = p < 25 ? header(g, g->root) : (p - 25) % (g->longs - 1) ? get(g, ext) : fresh(g, p == 25 ? ext : ++ext, 0))) return 0;
        if (p < 25) (&E(b, E_BMPAGES))[p] = key; else { b[(p - 25) % (g->longs - 1)] = key; if (ext + 1 < first + pages + last) b[g->longs - 1] = ext + 1; }
        if (p == 24 && last) E(b, E_BMEXT) = ext;
        touch(g, b, p < 25 ? SUM : RAW);
        if (!(b = fresh(g, key, 0))) return 0;
        for (i = 1; i < g->longs; i++) b[i] = ~0;
        if (p * PER > g->root - g->reserved + used || p * PER + PER <= g->root - g->reserved) { if (n - p * PER >= PER) { touch(g, b, MAP); continue; } }
        for (at = p * PER, i = 0; i < PER; i++, at++) if (at >= n || at - (g->root - g->reserved) < used) b[1 + (i >> 5)] &= ~(1UL << (i & 31));
        touch(g, b, MAP);
    }
    ok = flushed(g) && !g->lost; g->lost = FALSE;
    if (doio(g, CMD_UPDATE, 0, 0, 0)) ok = FALSE;
    doio(g, TD_MOTOR, 0, 0, 0); forget(g);
    return ok ? DOSTRUE : 0;
}

/* ---- a disk that was not finished ---- */
/* Goes through all drawers, a block at a time between the packets, and marks what is in use; then the bitmap is written anew. Without a stack: a header knows its drawer and its follower */

static BOOL mark(struct G *g, ULONG key)
{
    ULONG bit = key - g->reserved;
    if (key < g->reserved || key >= g->total || g->map[bit >> 5] & 1UL << (bit & 31)) FAIL(ERROR_NOT_A_DOS_DISK);
    g->map[bit >> 5] |= 1UL << (bit & 31);
    return TRUE;
}
#define MAPSIZE (((g->total - g->reserved + 31) >> 5) * 4)
static void nomap(struct G *g) { if (g->map) { FreeMem(g->map, MAPSIZE); g->map = 0; } }
static BOOL marktable(struct G *g, ULONG *b) { ULONG i; for (i = g->table; i-- && b[B_TABLE + i]; g->cblocks++) if (!mark(g, g->clast = b[B_TABLE + i])) return FALSE; return TRUE; }
static ULONG isfree(struct G *g, ULONG key) { ULONG bit = key - g->reserved; return key >= g->reserved && key < g->total && !(g->map[bit >> 5] & 1UL << (bit & 31)); }
/* the cache of a drawer: as far as it is one. It is filled again later (recache) */
static BOOL markcache(struct G *g, ULONG dir)
{
    ULONG *b, k, last = 0;
    if (!g->cached) return TRUE;
    if (!(b = header(g, dir))) return FALSE;
    for (k = E(b, E_EXT); k; last = k, k = b[4]) {
        g->quiet = TRUE; b = isfree(g, k) ? good(g, k, T_DIRCACHE) : 0; g->quiet = FALSE;
        if (b && b[2] == dir) { mark(g, k); continue; }
        if (!(b = last ? good(g, last, T_DIRCACHE) : header(g, dir))) return FALSE;
        if (last) b[4] = 0; else E(b, E_EXT) = 0;
        touch(g, b, SUM); break;
    }
    return TRUE;
}
/* a file that was being written: as long as its blocks */
static BOOL fits(struct G *g)
{
    ULONG *b = header(g, g->cfile), s, n = g->cblocks * g->payload;
    if (!b) return FALSE;
    s = E(b, E_SIZE);
    if ((s + g->payload - 1) / g->payload == g->cblocks) return TRUE;
    if (!g->ffs && n) { if (!(b = get(g, g->clast))) return FALSE; if (b[B_TYPE] == T_DATA && b[B_KEY] == g->cfile && b[3] <= g->payload) n -= g->payload - b[3]; if (!(b = header(g, g->cfile))) return FALSE; }
    E(b, E_SIZE) = n; touch(g, b, SUM);
    return TRUE;
}
static BOOL startcheck(struct G *g)
{
    ULONG *b, i, k;
    if (countused(g), g->used < 0) return FALSE;                /* where the bitmap is */
    if (!(g->map = AllocMem(MAPSIZE, MEMF_PUBLIC | MEMF_CLEAR))) return FALSE;
    if (!(b = header(g, g->root)) || !mark(g, g->root)) return FALSE;
    k = E(b, E_BMEXT);
    for (i = 0; i < g->pages; i++) if (!mark(g, g->bmkey[i])) return FALSE;
    if (g->pages > 25) while (k) { if (!mark(g, k) || !(b = get(g, k))) return FALSE; k = b[g->longs - 1]; }
    if (!markcache(g, g->root)) return FALSE;
    g->cdir = g->root; g->cslot = g->ckey = g->clist = 0;
    return TRUE;
}
static BOOL nocache(struct G *g, ULONG dir)
{
    ULONG *b = header(g, dir), k;
    if (!b) return FALSE;
    for (k = E(b, E_EXT); k; k = b[4]) { if (!(b = good(g, k, T_DIRCACHE))) return FALSE; b[3] = 0; touch(g, b, SUM); }
    return TRUE;
}
static BOOL steps(struct G *g)
{
    ULONG *b, i, p; LONG sec;
    if (g->clist) {
        if (!mark(g, g->clist) || !(b = good(g, g->clist, T_LIST)) || !marktable(g, b)) return FALSE;
        g->clist = E(b, E_EXT); return g->clist || fits(g);
    }
    if (!g->ckey) {
        if (!(b = header(g, g->cdir))) return FALSE;
        while (g->cslot < g->table && !b[B_TABLE + g->cslot]) g->cslot++;
        if (g->cslot < g->table) g->ckey = b[B_TABLE + g->cslot];
        else if (g->cdir != g->root) {
            g->cslot = hashof(g, nameof(g, b) + 1, *nameof(g, b)); g->ckey = E(b, E_CHAIN); g->cdir = E(b, E_PARENT);
            if (!g->ckey) g->cslot++;
            return TRUE;
        } else if (g->recache) { g->recache = FALSE; return finish(g); }
        else {                                                  /* that was all */
            for (g->used = -1, p = 0; p < g->pages; p++) {
                if (!(b = fresh(g, g->bmkey[p], 0))) return FALSE;
                g->bmfree[p] = 0;
                for (i = 0; i < g->longs - 1 && p * (g->longs - 1) + i < MAPSIZE / 4; i++) b[1 + i] = ~g->map[p * (g->longs - 1) + i];
                i = g->total - g->reserved - p * PER;
                if (i < PER && i & 31) b[1 + (i >> 5)] &= (1UL << (i & 31)) - 1;
                touch(g, b, MAP);
            }
            nomap(g);
            if (!flushed(g)) return FALSE;
            g->changing = TRUE; countused(g);
            if (!g->cached) return finish(g);
            g->recache = TRUE; g->cdir = g->root; g->cslot = g->ckey = 0;          /* once more, for the directory caches: now that there is a bitmap to take blocks from */
            if (!nocache(g, g->root)) return FALSE;
            while (g->recache) if (!steps(g)) return FALSE;
            return TRUE;
        }
    }
    if (!g->recache && !mark(g, g->ckey) || !(b = header(g, g->ckey))) return FALSE;
    sec = E(b, E_SEC);
    if (g->recache) {
        if (!cachein(g, g->cdir, b)) return FALSE;
        if (sec == ST_USERDIR) { g->cdir = g->ckey; g->cslot = g->ckey = 0; return nocache(g, g->cdir); }
        if (!(b = header(g, g->ckey))) return FALSE;
        g->ckey = E(b, E_CHAIN); if (!g->ckey) g->cslot++;
        return TRUE;
    }
    if (E(b, E_PARENT) != g->cdir) FAIL(ERROR_NOT_A_DOS_DISK);
    if (g->lng && E(b, L_NOTE) && (!mark(g, E(b, L_NOTE)) || !(b = header(g, g->ckey)))) return FALSE;
    if (sec == ST_USERDIR) { g->cdir = g->ckey; g->cslot = g->ckey = 0; return markcache(g, g->cdir); }
    g->cfile = g->ckey; g->cblocks = 0;
    if (sec == ST_FILE) { if (!marktable(g, b)) return FALSE; g->clist = E(b, E_EXT); }
    g->ckey = E(b, E_CHAIN); if (!g->ckey) g->cslot++;
    return sec != ST_FILE || g->clist || fits(g);
}
static BOOL step(struct G *g)
{
    if (steps(g)) return TRUE;
    nomap(g); g->bad = TRUE; g->recache = FALSE;                                  /* stays as it is, for reading only */
    FAIL(ERROR_DISK_NOT_VALIDATED);
}

/* ---- packets ---- */

static LONG readlink(struct G *g, ULONG key, const UBYTE *name, UBYTE *to, LONG size)
{
    UBYTE n[258] __attribute__((aligned(4))); struct Path p; ULONG *b; LONG i, l; const UBYTE *s;
    for (i = 0; name[i] && i < 255; i++) n[i + 1] = name[i];
    n[0] = i; p.dir = 0;
    if (!(b = walk(g, key, MKBADDR(n), &p))) return 0;
    if (!p.dir) FAIL(ERROR_OBJECT_NOT_FOUND);
    s = (UBYTE *)(b + B_TABLE); for (l = 0; l < (LONG)g->table * 4 && s[l]; l++);
    if (l + p.left >= size) { g->err = ERROR_IS_SOFT_LINK; return -2; }
    copy(to, s, l); copy(to + l, p.rest, p.left); to[l + p.left] = 0;
    g->err = ERROR_IS_SOFT_LINK;
    return l + p.left;
}
static LONG done(struct G *g, LONG r) { if (r) g->err = 0; return r; }
static LONG packet(struct G *g, struct DosPacket *k)
{
    LONG a = k->dp_Arg1, b = k->dp_Arg2, c = k->dp_Arg3, t = k->dp_Type; ULONG *h; struct File *f = (struct File *)a;
    switch (t) {                                /* those that need no disk */
    case ACTION_IS_FILESYSTEM: case ACTION_NIL: return DOSTRUE;
    case ACTION_DISK_INFO: return info(g, a);
    case ACTION_CURRENT_VOLUME: if (f) FAIL(0); return MKBADDR(g->vol);
    case ACTION_FREE_LOCK: return freelock(g, a);
    case ACTION_END: return closefile(g, f);
    case ACTION_COPY_DIR: if (!a && !g->ok) break; return duplock(g, a);
    case ACTION_MORE_CACHE: return morebufs(g, a);            /* the number itself, as 3.1 */
    case ACTION_FLUSH: finish(g); return DOSTRUE;
    case ACTION_ADD_NOTIFY: return addnotify(g, (struct NotifyRequest *)a);
    case ACTION_REMOVE_NOTIFY: return endnotify(g, (struct NotifyRequest *)a);
    case ACTION_FORMAT: return format(g, BADDR(a), b);
    case ACTION_INHIBIT:
        if (a) { if (!g->inhibit) { finish(g); g->inhibit = 1; unmount(g); mount(g); } else g->inhibit++; } else if (g->inhibit && !--g->inhibit) mount(g);
        return DOSTRUE;
    }
    switch (t) {
    case ACTION_LOCATE_OBJECT: case ACTION_COPY_DIR: case ACTION_PARENT: case ACTION_SAME_LOCK: case ACTION_EXAMINE_OBJECT: case ACTION_EXAMINE_NEXT: case ACTION_EXAMINE_ALL: case ACTION_EXAMINE_ALL_END: case ACTION_INFO:
    case ACTION_FINDINPUT: case ACTION_FINDUPDATE: case ACTION_FINDOUTPUT: case ACTION_READ: case ACTION_SEEK: case ACTION_EXAMINE_FH: case ACTION_COPY_DIR_FH: case ACTION_PARENT_FH: case ACTION_FH_FROM_LOCK: case ACTION_READ_LINK:
    case ACTION_WRITE_PROTECT: case ACTION_CHANGE_MODE: case ACTION_LOCK_RECORD: case ACTION_FREE_RECORD:
        break;
    case ACTION_WRITE: case ACTION_SET_FILE_SIZE: case ACTION_DELETE_OBJECT: case ACTION_RENAME_OBJECT: case ACTION_CREATE_DIR: case ACTION_SET_PROTECT: case ACTION_SET_COMMENT: case ACTION_SET_DATE: case ACTION_SET_OWNER: case ACTION_MAKE_LINK: case ACTION_RENAME_DISK:
        if (g->ok && (g->prot || g->soft)) { g->err = ERROR_DISK_WRITE_PROTECTED; return t == ACTION_WRITE || t == ACTION_SET_FILE_SIZE ? -1 : 0; }
        break;
    default: FAIL(ERROR_ACTION_NOT_KNOWN);
    }
    if (t == ACTION_READ || t == ACTION_SEEK || t == ACTION_WRITE || t == ACTION_SET_FILE_SIZE) { if (!f || !here(g, MKBADDR(f))) return -1; }
    else if (t == ACTION_EXAMINE_FH || t == ACTION_COPY_DIR_FH || t == ACTION_PARENT_FH || t == ACTION_LOCK_RECORD || t == ACTION_FREE_RECORD) { if (!f || !here(g, MKBADDR(f))) FAIL(ERROR_DEVICE_NOT_MOUNTED); }
    else if (t == ACTION_RENAME_DISK || t == ACTION_WRITE_PROTECT) ;
    else if (t == ACTION_CHANGE_MODE) { if (a == CHANGE_LOCK && !here(g, b)) return 0; }
    else if (t == ACTION_RENAME_OBJECT && !here(g, c)) return 0;
    else if (!here(g, t == ACTION_FINDINPUT || t == ACTION_FINDUPDATE || t == ACTION_FINDOUTPUT || t == ACTION_SET_PROTECT || t == ACTION_SET_COMMENT || t == ACTION_SET_DATE || t == ACTION_SET_OWNER || t == ACTION_FH_FROM_LOCK || t == ACTION_SAME_LOCK ? b : a)) return 0;
    if (!g->ok && t == ACTION_WRITE_PROTECT) return DOSTRUE;            /* 3.1 has nothing against it: Lock DF0: before a disk is in */
    if (!g->ok) FAIL(g->type == ID_NO_DISK_PRESENT ? ERROR_NO_DISK : ERROR_NOT_A_DOS_DISK);
    switch (t) {
    case ACTION_LOCATE_OBJECT: if (!(h = walk(g, lockkey(g, a), b, 0))) return 0; return newlock(g, keyof_(g, h), c);
    case ACTION_PARENT:
        if (!a) return 0;
        if (!(h = header(g, lockkey(g, a))) || E(h, E_SEC) == ST_ROOT) return 0;
        return newlock(g, E(h, E_PARENT), SHARED_LOCK);
    case ACTION_SAME_LOCK: return lockkey(g, a) == lockkey(g, b) ? DOSTRUE : 0;
    case ACTION_EXAMINE_OBJECT: return examine(g, lockkey(g, a), BADDR(a), b);
    case ACTION_EXAMINE_NEXT: return exnext(g, a, b);
    case ACTION_EXAMINE_ALL: return exall(g, k);
    case ACTION_EXAMINE_ALL_END: if (a) endlist(g, BADDR(a)); return DOSTRUE;
    case ACTION_INFO: return info(g, b);
    case ACTION_FINDOUTPUT: if (g->prot || g->soft) FAIL(ERROR_DISK_WRITE_PROTECTED); return done(g, openwrite(g, t, a, b, c));
    case ACTION_FINDUPDATE: { LONG r = openfile(g, t, a, b, c); return r || g->err != ERROR_OBJECT_NOT_FOUND || g->prot || g->soft ? r : done(g, openwrite(g, t, a, b, c)); }
    case ACTION_FINDINPUT: return openfile(g, t, a, b, c);
    case ACTION_WRITE: return writefile(g, f, (UBYTE *)b, c);
    case ACTION_SET_FILE_SIZE: return setsize(g, f, b, c);
    case ACTION_CREATE_DIR: return done(g, makedir(g, a, b));
    case ACTION_MAKE_LINK: return done(g, makelink(g, a, b, c, k->dp_Arg4));
    case ACTION_DELETE_OBJECT: return done(g, discard(g, a, b));
    case ACTION_RENAME_OBJECT: return done(g, move(g, a, b, c, k->dp_Arg4));
    case ACTION_SET_PROTECT: case ACTION_SET_COMMENT: case ACTION_SET_DATE: case ACTION_SET_OWNER: return done(g, attribute(g, t, b, c, k->dp_Arg4));
    case ACTION_CHANGE_MODE: return changemode(g, a, b, c);
    case ACTION_RENAME_DISK: return done(g, relabel(g, BADDR(a)));
    case ACTION_WRITE_PROTECT:
        if (a) { if (g->soft || g->prot) FAIL(ERROR_DISK_WRITE_PROTECTED); finish(g); g->soft = TRUE; g->softkey = b; }
        else { if (g->soft && b != g->softkey) FAIL(ERROR_INVALID_COMPONENT_NAME); g->soft = FALSE; }
        return DOSTRUE;
    case ACTION_READ: return readfile(g, f, (UBYTE *)b, c);
    case ACTION_SEEK: return seek(g, f, b, c);
    case ACTION_LOCK_RECORD: return lockrecord(g, f, k);
    case ACTION_FREE_RECORD: return freerecord(g, f, b, c);
    case ACTION_EXAMINE_FH: return examine(g, f->l.node->key, 0, b);
    case ACTION_COPY_DIR_FH: return newlock(g, f->l.node->key, SHARED_LOCK);
    case ACTION_PARENT_FH: if (!(h = header(g, f->l.node->key))) return 0; return newlock(g, E(h, E_PARENT), SHARED_LOCK);
    case ACTION_FH_FROM_LOCK: {
        struct Lock *l = BADDR(b);
        if (!l) FAIL(ERROR_INVALID_LOCK);
        if (!(h = header(g, l->node->key))) return 0;
        if ((LONG)E(h, E_SEC) > 0) FAIL(ERROR_OBJECT_WRONG_TYPE);
        if (!openkey(g, BADDR(a), l->node, h, t)) return 0;
        leave(g, l);                                            /* the file has the lock's hold now */
        endlist(g, l); FreeMem(l, sizeof(*l));
        return DOSTRUE; }
    case ACTION_READ_LINK: return readlink(g, lockkey(g, a), (UBYTE *)b, (UBYTE *)c, k->dp_Arg4);
    }
    return 0;
}

static BOOL setup(struct G *g, BPTR startup)
{
    struct DosEnvec *e; ULONG sig; UBYTE name[64]; UBYTE *s; LONG i;
    if (!(g->dos = (struct DosLibrary *)OpenLibrary(k_dosname, 37))) return FALSE;
    g->err = ERROR_OBJECT_WRONG_TYPE;
    if ((ULONG)startup < 64) return FALSE;
    g->fssm = BADDR(startup); g->env = e = BADDR(g->fssm->fssm_Environ);
    if (!e || e->de_TableSize < DE_NUMBUFFERS) return FALSE;
    g->longs = e->de_SizeBlock * (e->de_SectorPerBlock ? e->de_SectorPerBlock : 1); g->size = g->longs * 4;
    for (g->shift = 9; g->shift < 16 && 1UL << g->shift != g->size; g->shift++);
    if (g->shift == 16) return FALSE;
    g->table = g->longs - 56; sizes(g);
    if (g->total < 10) return FALSE;
    g->mask = e->de_TableSize >= DE_MASK ? e->de_Mask : ~0; g->maxt = e->de_TableSize >= DE_MAXTRANSFER && e->de_MaxTransfer ? e->de_MaxTransfer : 0x7fffffff;
    if (g->maxt > 0x1000000) g->maxt = 0x1000000;
    g->used = -1; g->err = ERROR_NO_FREE_STORE; g->payload = g->size;
    if (!(g->iport = CreateMsgPort()) || !(g->io = (struct IOExtTD *)CreateIORequest(g->iport, sizeof(struct IOExtTD))) || !(g->chg = (struct IOExtTD *)CreateIORequest(g->iport, sizeof(struct IOExtTD)))) return FALSE;
    if (morebufs(g, e->de_NumBuffers < 8 ? 8 : e->de_NumBuffers) < 8) return FALSE;
    s = BADDR(g->fssm->fssm_Device); for (i = 0; i < 63 && s[i + 1]; i++) name[i] = s[i + 1]; name[i] = 0;       /* up to the 0, as in 3.1: the ROM of the Blizzard 1230-II's SCSI kit counts wrong */
    g->err = ERROR_DEVICE_NOT_MOUNTED;
    if (OpenDevice(name, g->fssm->fssm_Unit, (struct IORequest *)g->io, g->fssm->fssm_Flags)) return FALSE;
    sig = AllocSignal(-1);
    if ((g->tport = CreateMsgPort()) && (g->timer = (struct timerequest *)CreateIORequest(g->tport, sizeof(struct timerequest))) && OpenDevice("timer.device", UNIT_VBLANK, &g->timer->tr_node, 0)) { DeleteIORequest(&g->timer->tr_node); g->timer = 0; }
    copy(g->chg, g->io, sizeof(*g->io)); g->chg->iotd_Req.io_Message.mn_ReplyPort = 0;
    g->change.task = FindTask(0); g->change.sig = 1UL << sig;
    g->is.is_Data = &g->change; g->is.is_Code = (void (*)())k_changed; g->is.is_Node.ln_Type = NT_INTERRUPT; g->is.is_Node.ln_Name = g->dn ? (char *)BADDR(g->dn->dn_Name) + 1 : 0;
    g->chg->iotd_Req.io_Command = TD_ADDCHANGEINT; g->chg->iotd_Req.io_Data = &g->is; g->chg->iotd_Req.io_Length = sizeof(g->is); g->chg->iotd_Req.io_Flags = 0; g->chg->iotd_Req.io_Message.mn_ReplyPort = g->iport;
    g->chg->iotd_Req.io_Message.mn_Node.ln_Type = NT_MESSAGE;           /* or CheckIO takes the one that the device keeps for answered */
    SendIO((struct IORequest *)g->chg);         /* a hard disk says no at once: the answer is taken out of the port */
    if (CheckIO((struct IORequest *)g->chg)) WaitIO((struct IORequest *)g->chg);
    return TRUE;
}

void k_main(BPTR given)
{
    struct ExecBase *sys = *(struct ExecBase **)4; struct G *g; struct DosPacket *k; struct Message *m; struct Process *me;
#undef SysBase
#define SysBase sys
    me = (struct Process *)FindTask(0);
    if (given) k = BADDR(given);
    else { WaitPort(&me->pr_MsgPort); m = GetMsg(&me->pr_MsgPort); k = (struct DosPacket *)m->mn_Node.ln_Name; }
    if (!(g = AllocMem(sizeof(*g), MEMF_PUBLIC | MEMF_CLEAR))) { struct MsgPort *to = k->dp_Port; k->dp_Res1 = 0; k->dp_Res2 = ERROR_NO_FREE_STORE; k->dp_Port = &me->pr_MsgPort; k->dp_Link->mn_Node.ln_Name = (char *)k; PutMsg(to, k->dp_Link); return; }
#undef SysBase
#define SysBase (g->sys)
    g->sys = sys; g->port = &me->pr_MsgPort; g->dn = BADDR(k->dp_Arg3);
    if (!setup(g, k->dp_Arg2)) { answer(g, k, 0, g->err); return; }
    g->dn->dn_Task = g->port;
    answer(g, k, DOSTRUE, 0);
    mount(g);
    for (;;) {
        BOOL tick = g->ticking;
        ULONG all = 1UL << g->port->mp_SigBit | g->change.sig | (g->tport ? 1UL << g->tport->mp_SigBit : 0) | (g->nport ? 1UL << g->nport->mp_SigBit : 0), s = g->map ? SetSignal(0, all) & all : Wait(all);
        replies(g);
        if (g->tport) while ((m = GetMsg(g->tport))) if (m == &g->timer->tr_node.io_Message) g->ticking = FALSE; else givenup(g, (struct Rec *)((UBYTE *)m - offsetof(struct Rec, t)), ERROR_LOCK_TIMEOUT);
        if (tick && !g->ticking) {
            if (g->busy && ++g->late < (g->row > AHEAD ? 15 : 5)) g->busy = 0;         /* on a floppy the way to the root and back is two seconds */
            else { g->late = 0; if (g->busy) flushed(g); else { finish(g); g->motor = FALSE; noahead(g); if (g->stage && !g->stagen) { FreeMem(g->stage, STAGE << g->shift); g->stage = 0; } doio(g, TD_MOTOR, 0, 0, 0); } g->busy = 0; }
        }
        if (s & g->change.sig && !g->inhibit) {
            BOOL had = g->type != ID_NO_DISK_PRESENT;
            if (g->changing && bringback(g)) finish(g);         /* what was not on the disk yet */
            unmount(g); mount(g); if (had) say(g, 0); if (g->type != ID_NO_DISK_PRESENT) say(g, 1);
        }
        while ((m = GetMsg(g->port))) { LONG r; list(g); g->busy++; k = (struct DosPacket *)m->mn_Node.ln_Name; g->err = 0; r = packet(g, k); if (g->nev || g->names) tell(g); if (g->waiting) g->waiting = FALSE; else answer(g, k, r, g->err); }
        if (g->map) { step(g); g->busy++; }
        if (!g->timer) finish(g);
        else if ((g->motor || g->changing) && !g->ticking) { g->timer->tr_node.io_Command = TR_ADDREQUEST; g->timer->tr_time.tv_secs = 1; g->timer->tr_time.tv_micro = 0; SendIO(&g->timer->tr_node); g->ticking = TRUE; }
    }
}
