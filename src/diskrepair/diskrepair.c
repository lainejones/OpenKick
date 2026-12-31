/* SPDX-License-Identifier: MPL-2.0 */
/* DiskRepair - checks and repairs disks with OFS and FFS (DOS\0 to DOS\5), PFS3 and SFS; docs/diskrepair.md. This file has the disk, OFS and FFS and the program itself; other.c the rest.
 *
 * Every change is made in memory first (put()). The disk that comes out of it is checked again; only if that finds nothing more is anything written, after the
 * old blocks have been saved to the undo file. Checking is the same work with the writing left out.
 * Written from the published disk format, apart from src/filesystem.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <devices/trackdisk.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifndef PART
const char version[] = "$VER: DiskRepair 0.5 (31.12.2026)";
#endif

/* The size of a block: 512 bytes, up to 32 KB for OFS and FFS. PFS3 and SFS are always looked at in sectors of 512 bytes. Block numbers, total and root count in these blocks, start in sectors */
static int bsh = 9, lsh = 4, W = 128, TAB = 72;         /* 1 << bsh bytes; 1 << lsh blocks are read at once; long words in a block; places in a table */
#define BS (1UL << bsh)
#define SPB (1UL << (bsh - 9))
enum { TYPE = 0, OWN = 1, NUM = 2, FIRST = 4, SUM = 5, TABLE = 6 };
/* these count from the end of the block */
#define VALID (W - 50)
#define PAGES (W - 49)
#define PAGEX (W - 24)
#define OWNER (W - 49)
#define PROT (W - 48)
#define SIZE (W - 47)
#define COMMENT (W - 46)
#define DATE (W - 23)
#define NAME (W - 20)
#define REAL (W - 11)
#define LINKS (W - 10)          /* in the root a date: of the disk */
#define MADE (W - 7)            /* in the root: when the disk was made */
#define CHAIN (W - 4)
#define PARENT (W - 3)
#define EXT (W - 2)
#define SEC (W - 1)
enum { T_HEAD = 2, T_DATA = 8, T_LIST = 16, T_CACHE = 33 };
enum { IS_ROOT = 1, IS_DIR = 2, IS_SOFT = 3, IS_LDIR = 4, IS_FILE = -3, IS_LFILE = -4 };
typedef ULONG Block[128];       /* a sector: PFS3 and SFS */

/* ---- the disk ---- */
static struct IOStdReq *io; static struct MsgPort *port; static BPTR image; static char *drive;
static ULONG total, reserved = 2, root, start, memtype = MEMF_PUBLIC, kind; static BOOL fast, intl, cached, inhibited, written;
static UBYTE *used, *hdr, *seen, *orphan, *unread, *mapfree, *mapknown, *dead, *keep; static ULONG bytes;     /* a bit for each block */
#define BIT(m, k) ((m)[(k) >> 3] >> ((k) & 7) & 1)
#define SET(m, k) ((m)[(k) >> 3] |= 1 << ((k) & 7))
#define CLR(m, k) ((m)[(k) >> 3] &= ~(1 << ((k) & 7)))
/* Eight blocks at a time: a drive of 30 GB has 60 million, one by one took a minute (A4000, 68060). eight(): k in the lowest bit; the drives' own maps have it in the highest (rev) */
static UBYTE rev[256], ones[256];
static void tables8(void) { int i, j; for (i = 1; i < 256; i++) for (rev[i] = ones[i] = j = 0; j < 8; j++) if (i >> j & 1) { rev[i] |= 0x80 >> j; ones[i]++; } }
static UBYTE eight(const UBYTE *m, ULONG k) { int s = k & 7; m += k >> 3; return s ? m[0] >> s | m[1] << (8 - s) : m[0]; }
static void set8(UBYTE *m, ULONG k, UBYTE v) { int s = k & 7; m += k >> 3; m[0] |= v << s; if (s) m[1] |= v >> (8 - s); }
static BOOL inside(ULONG k) { return k >= reserved && k < total; }

/* ---- messages and the way out ---- */
#define SHOWN 0x4f4b4755        /* OKGU: the window (gui.c) has started us and looks at this now and then */
static struct Show { ULONG magic; struct Task *task; volatile ULONG blocks, percent; LONG rc; BOOL ended, said; } alone, *show = &alone;      /* percent: and 1 */
static ULONG faults, nunread; static BOOL quiet, stopped, nomem, full;
static void fault(const char *f, ...) { va_list a; faults++; if (quiet) return; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
void __chkabort(void) {}        /* the C library's own look at Ctrl-C ends the program on the spot, with the drive still stopped: only stop() looks */
static BOOL stop(void) { if (!stopped && SetSignal(0, 0) & SIGBREAKF_CTRL_C) { stopped = TRUE; printf("*** Break\n"); } return stopped || nomem || full; }
static BOOL freekept(void);
static void *mem(ULONG n) { void *p; while (!(p = AllocVec(n, MEMF_ANY | MEMF_CLEAR))) if (!freekept()) { nomem = TRUE; break; } return p; }
/* Blocks of any size for as long as a function needs them: BLOCK(b) instead of ULONG b[W], which with 32 KB would be too much for the stack. A stack of their own, given back at the end of the { } */
#define ROOMS 16               /* at most 8 are in use at once */
static ULONG *rooms, *place_;
static void leave(ULONG **b) { place_ = *b; }
static ULONG *enter(void) { ULONG *b = place_; place_ += W; return b; }
#define BLOCK(b) __attribute__((cleanup(leave))) ULONG *b = enter()

/* ---- blocks ---- */
#define LINES 128               /* a whole DD floppy, if at least half of the memory stays free */
#define LINE (1UL << lsh)       /* blocks read at once: 16, but not more than 32 KB */
static struct Line { ULONG at, age; UBYTE *data; } line[LINES]; static int nlines; static ULONG age;
struct Ov { struct Ov *next; ULONG block; ULONG data[0]; };
static struct Ov *ov[1024]; static ULONG nov;

/* Headers and lists larger than 512 bytes, for as long as there is room (an eighth of the free memory): every one is wanted about six times, and always all of them in turn, so that lines do not help.
   Most of such a block is empty: the longest run of zeros is left out. What is written goes out of here in raw() */
#define KEPT 1024
#define CHUNK 32768
static struct Kept { struct Kept *next; ULONG block; UWORD head, tail; ULONG data[0]; } *kept[KEPT];
static struct Chunk { struct Chunk *next; } *chunks; static ULONG chunkat, mayget;    /* mayget: chunks that may still be taken */
static BOOL freekept(void) { BOOL some = chunks != 0; struct Chunk *c; while ((c = chunks)) { chunks = c->next; FreeVec(c); } memset(kept, 0, sizeof(kept)); chunkat = CHUNK; return some; }
static void unkeep(ULONG k) { struct Kept **p = &kept[k % KEPT], *c; for (; (c = *p); p = &c->next) if (c->block == k) { *p = c->next; return; } }
static BOOL recall(ULONG k, ULONG *to)
{
    struct Kept *c; for (c = kept[k % KEPT]; c && c->block != k; c = c->next); if (!c) return FALSE;
    CopyMem(c->data, to, c->head * 4UL); memset(to + c->head, 0, (W - c->head - c->tail) * 4UL); CopyMem(c->data + c->head, to + (W - c->tail), c->tail * 4UL); return TRUE;
}
static void keepit(ULONG k, const ULONG *b)      /* one that is not here yet */
{
    ULONG i, from = 0, best = 0, at = 0, n; struct Kept *c;
    if (b[0] != 2 && b[0] != 16) return;        /* a header, a list */
    for (i = 0; i < W; i++) if (b[i]) from = i + 1; else if (i + 1 - from > best) { best = i + 1 - from; at = from; }
    n = sizeof(*c) + (W - best) * 4; if (best < W / 2 || n > CHUNK / 2) return;
    if (chunkat + n > CHUNK) { struct Chunk *x; if (!mayget || !(x = AllocVec(CHUNK, MEMF_ANY))) { mayget = 0; return; } mayget--; x->next = chunks; chunks = x; chunkat = sizeof(*x); }
    c = (struct Kept *)((UBYTE *)chunks + chunkat); chunkat += n;
    c->block = k; c->head = at; c->tail = W - at - best; CopyMem((APTR)b, c->data, at * 4); CopyMem((APTR)(b + at + best), c->data + at, c->tail * 4UL);
    c->next = kept[k % KEPT]; kept[k % KEPT] = c;
}

/* Beyond 4 GB (block 1 << 23 of the drive) CMD_READ and CMD_WRITE would start again at the front of the disk. There the commands of a new style device (NSD) or those of TD64 are needed;
   io_Actual has the upper half of the offset. wide: the one that reads, the next one writes; 0: the driver has neither, and nothing beyond is ever sent to it */
#define BORDER (1UL << 23)
static UWORD wide;
static UWORD askwide(void)      /* only for partitions that end beyond 4 GB: other drivers may not know the question */
{
    struct { ULONG kind, size; UWORD type, sub; UWORD *cmds; } q; UWORD *c, have = 0; static ULONG none;
    q.kind = q.size = 0; q.cmds = 0;
    io->io_Command = 0x4000; io->io_Data = &q; io->io_Length = sizeof(q); io->io_Offset = 0; io->io_Flags = 0; io->io_Actual = 0;     /* NSCMD_DEVICEQUERY */
    if (!DoIO((struct IORequest *)io) && q.size >= sizeof(q) && q.size == io->io_Actual && q.cmds)
        for (c = q.cmds; *c; c++) { if (*c == 0xC000) have |= 1; if (*c == 0xC001) have |= 2; }    /* NSCMD_TD_READ64, _WRITE64 */
    if (have == 3) return 0xC000;
    io->io_Command = 24; io->io_Data = &none; io->io_Length = 0; io->io_Offset = 0; io->io_Flags = 0; io->io_Actual = 0;       /* TD_READ64 of TD64; TD_WRITE64 is 25: nothing to read, but known */
    return DoIO((struct IORequest *)io) ? 0 : 24;
}
static BOOL raw(BOOL write, ULONG at, ULONG n, void *p)
{
    UWORD cmd = write ? CMD_WRITE : CMD_READ; ULONG i;
    if (write && chunks) for (i = 0; i < n; i++) unkeep(at + i);
    if (image) { if (Seek(image, at << bsh, OFFSET_BEGINNING) < 0) return FALSE; return (write ? Write(image, p, n << bsh) : Read(image, p, n << bsh)) == (LONG)(n << bsh); }
    at = start + (at << (bsh - 9)); n <<= bsh - 9;           /* in sectors from here on */
    if (at + n > BORDER) { if (!wide) return FALSE; cmd = write ? wide + 1 : wide; io->io_Actual = at >> 23; }
    if (write) written = TRUE; else show->blocks += n;
    io->io_Command = cmd; io->io_Data = p; io->io_Length = n * 512; io->io_Offset = at << 9; io->io_Flags = 0;
    return !DoIO((struct IORequest *)io);
}
static BOOL disk(ULONG k, ULONG *to)            /* as it is on the disk */
{
    struct Line *l, *old = &line[0]; int i; ULONG at = k >> lsh << lsh, n = total - at < LINE ? total - at : LINE;
    if (k >= total) { memset(to, 0, BS); return FALSE; }
    if (BIT(unread, k)) goto bad;
    for (i = (k >> lsh) % nlines, l = &line[i]; l->at == at;) { l->age = ++age; goto have; }        /* mostly there, when all of a floppy fits */
    for (i = 0; i < nlines; i++) { l = &line[i]; if (l->at == at) { l->age = ++age; goto have; } if (l->age < old->age) old = l; }
    if (total > LINES * LINE) {                 /* a hard disk: more than one block only when they are wanted one after the other */
        static UBYTE *one; static ULONG prev; BOOL next = k == prev + 1; prev = k;
        if (!one) one = line[--nlines].data;    /* a line for single blocks; there are at least two */
        if (bsh > 9 && recall(k, to)) return TRUE;
        if (!next && raw(FALSE, k, 1, one)) { CopyMem(one, to, BS); if (bsh > 9) keepit(k, to); return TRUE; }
    }
    l = &line[(k >> lsh) % nlines]; if (l->at != ~0UL) l = old;
    l->at = ~0;
    if (!raw(FALSE, at, n, l->data)) {          /* one by one: which is it? */
        if (raw(FALSE, k, 1, l->data)) { CopyMem(l->data, to, BS); return TRUE; }
        SET(unread, k); nunread++; printf("block %lu cannot be read\n", k);
bad:    memset(to, 0, BS); return FALSE;
    }
    l->at = at; l->age = ++age;
have:
    CopyMem(l->data + ((k - at) << bsh), to, BS); return TRUE;
}
static struct Ov *changed(ULONG k) { struct Ov *o; for (o = ov[k & 1023]; o && o->block != k; o = o->next); return o; }
static BOOL get(ULONG k, ULONG *to) { struct Ov *o = changed(k); if (o) { CopyMem(o->data, to, BS); return TRUE; } return disk(k, to); }
static ULONG sum(const ULONG *b) { ULONG s = 0; int i; for (i = W; i; i--) s += *b++; return s; }
static void put(ULONG k, ULONG *b, int at)      /* at: where the checksum is, or -1 */
{
    struct Ov *o = changed(k);
    if (at >= 0) { b[at] = 0; b[at] = -sum(b); }
    if (!o) { if (!(o = mem(sizeof(*o) + BS))) return; o->block = k; o->next = ov[k & 1023]; ov[k & 1023] = o; nov++; }
    CopyMem(b, o->data, BS);
}
static void setlong(ULONG k, int i, ULONG v) { BLOCK(b); get(k, b); b[i] = v; put(k, b, SUM); }

/* ---- names ---- */
static UBYTE up(UBYTE c) { return (c >= 'a' && c <= 'z') || (intl && c >= 224 && c <= 254 && c != 247) ? c - 32 : c; }
static ULONG hash(const UBYTE *n) { ULONG h = *n; int i; for (i = 1; i <= *n; i++) h = (h * 13 + up(n[i])) & 0x7ff; return h % TAB; }
static BOOL equal(const UBYTE *a, const UBYTE *b) { int i; if (*a != *b) return FALSE; for (i = 1; i <= *a; i++) if (up(a[i]) != up(b[i])) return FALSE; return TRUE; }
static BOOL nameok(const UBYTE *n) { int i; if (!*n || *n > 30) return FALSE; for (i = 1; i <= *n; i++) if (!n[i] || n[i] == '/' || n[i] == ':') return FALSE; return TRUE; }
#define BNAME(b) ((UBYTE *)&(b)[NAME])
static void setname(ULONG *b, const char *s) { UBYTE *n = BNAME(b); int l = strlen(s); if (l > 30) l = 30; memset(n, 0, 32); *n = l; CopyMem((APTR)s, n + 1, l); }
/* is this the header of something? */
static BOOL core(ULONG k, ULONG *b) { LONG t = b[SEC]; return b[TYPE] == T_HEAD && b[OWN] == k && (t == IS_DIR || t == IS_FILE || t == IS_SOFT || t == IS_LDIR || t == IS_LFILE); }
static BOOL isdir(ULONG k) { BLOCK(b); return k == root || inside(k) && BIT(hdr, k) && get(k, b) && (LONG)b[SEC] == IS_DIR; }

static char *path(ULONG k)
{
    static char p[2][400]; static int which; char *s = p[which ^= 1] + 399; int deep = 0; BLOCK(b);
    *s = 0;
    while (k != root && inside(k) && deep++ < 30 && get(k, b) && b[TYPE] == T_HEAD) {
        int l = BNAME(b)[0]; if (l > 30) l = 30;
        if (s - p[which] < l + 2) break;
        if (*s) *--s = '/';
        s -= l; CopyMem(BNAME(b) + 1, s, l); k = b[PARENT];
    }
    return *s ? s : "(root)";
}

/* ---- what is on the disk ---- */
struct Obj { ULONG key, parent; LONG type; };
static struct Obj *obj; static ULONG nobj, mobj;
static void add(ULONG k, ULONG parent, LONG type)
{
    if (nobj == mobj) { ULONG m = mobj ? mobj * 2 : 512; struct Obj *n = mem(m * sizeof(*n)); if (!n) return; if (obj) { CopyMem(obj, n, nobj * sizeof(*n)); FreeVec(obj); } obj = n; mobj = m; }
    obj[nobj].key = k; obj[nobj].parent = parent; obj[nobj++].type = type;
}
static struct { ULONG dir; UWORD slot; } cuts[256]; static int ncuts; static BOOL newroot, doubt, deleted;     /* chains that were cut in this run: what hung there goes back to its place */
static void cut(ULONG dir, ULONG slot) { if (ncuts < 256) { cuts[ncuts].dir = dir; cuts[ncuts++].slot = slot; } }
static BOOL wascut(ULONG dir, ULONG slot) { int i; if (newroot && dir == root) return TRUE; for (i = 0; i < ncuts; i++) if (cuts[i].dir == dir && cuts[i].slot == slot) return TRUE; return FALSE; }

static ULONG roll;
static ULONG allocate(void)     /* a block that nothing uses; as long as there are some, one that the disk's own map calls free */
{
    int pass; ULONG i, k; BLOCK(b);
    for (pass = 0; pass < 2; pass++) for (i = 0, k = roll; i < total; i++) {
        if (++k >= total) k = reserved;
        if (!inside(k) || BIT(used, k) || BIT(seen, k) || BIT(keep, k) || BIT(unread, k) || !pass && !(BIT(mapknown, k) && BIT(mapfree, k))) continue;
        if (pass && get(k, b) && core(k, b) && !sum(b)) continue;
        SET(used, k); roll = k; return k;
    }
    if (!full) printf("The disk is full: no room for the repair. COPY can still save the files.\n");
    full = TRUE; return 0;
}

static void rename_(ULONG k, ULONG *b)
{
    char s[40]; int l = nameok(BNAME(b)) ? BNAME(b)[0] : 0;
    if (l > 19) l = 19;
    if (l) CopyMem(BNAME(b) + 1, s, l); else { strcpy(s, "unnamed"); l = 7; }
    sprintf(s + l, "~%lu", k); setname(b, s);
}
/* into its place in a drawer whose chains are in order */
static void attach(ULONG dir, ULONG k)
{
    BLOCK(b); BLOCK(c); ULONG at, q, n, pk = dir, last; int pi, turn;
    get(k, b); if (!nameok(BNAME(b))) rename_(k, b);
    for (turn = 0; turn < 3; turn++) {
        at = dir; pi = TABLE + hash(BNAME(b)); pk = dir; last = pi; get(at, c); q = c[pi];
        for (n = 0; q && q != k && inside(q) && n < 65536; n++) { if (!get(q, c)) break; if (equal(BNAME(b), BNAME(c))) break; if (q < k) { pk = q; last = CHAIN; } q = c[CHAIN]; }
        if (!(q && q != k && equal(BNAME(b), BNAME(c)))) break;
        rename_(k, b);
    }
    get(pk, c); b[CHAIN] = c[last]; b[PARENT] = dir; put(k, b, SUM); setlong(pk, last, k);
}
static ULONG lookup(ULONG dir, const char *name)
{
    BLOCK(b); BLOCK(c); ULONG q; int n = 0;
    memset(c, 0, BS); setname(c, name); get(dir, b);
    for (q = b[TABLE + hash(BNAME(c))]; q && inside(q) && n++ < 65536; q = b[CHAIN]) { if (!get(q, b)) break; if (equal(BNAME(b), BNAME(c))) return q; }
    return 0;
}
static ULONG drawer(ULONG dir, const char *name)
{
    char s[40]; ULONG k = lookup(dir, name); BLOCK(b); struct DateStamp d;
    if (k && isdir(k)) return k;
    strcpy(s, name);
    if (!(k = allocate())) return 0;
    memset(b, 0, BS); b[TYPE] = T_HEAD; b[OWN] = k; b[SEC] = IS_DIR; setname(b, s); DateStamp(&d); CopyMem(&d, &b[DATE], 12);
    put(k, b, SUM); SET(hdr, k); attach(dir, k); return k;
}

/* the blocks of a file as its tables have them. f is called for each: where the pointer is, and which one */
static BOOL eachlist(ULONG k, ULONG *b, ULONG *n) { ULONG x = b[EXT]; if (!inside(x) || !get(x, b) || b[TYPE] != T_LIST || b[PARENT] != k || b[OWN] != x || ++*n > total / TAB + 2) return FALSE; return TRUE; }
static ULONG places(const ULONG *b) { ULONG n; if (b[EXT]) return TAB; for (n = TAB; n && !b[TABLE + TAB - n]; n--); return n; }     /* up to the last one that is taken */
static BOOL marked(ULONG k, UBYTE *map)         /* the blocks of a file into a map; 0: only look whether they are free */
{
    BLOCK(b); ULONG n = 0, i, p; BOOL test = !map;
    get(k, b);
    do { p = places(b); for (i = 0; i < p; i++) { ULONG q = b[TABLE + TAB - 1 - i]; if (!inside(q)) { if (test) return FALSE; continue; } if (!test) SET(map, q); else if (BIT(seen, q) || BIT(used, q)) return FALSE; }
         if (b[EXT] && inside(b[EXT])) { if (!test) SET(map, b[EXT]); else if (BIT(seen, b[EXT]) || BIT(used, b[EXT])) return FALSE; } } while (b[EXT] && eachlist(k, b, &n));
    return !(test && b[EXT]);
}

/* ---- first: the tree ---- */
static BOOL tree(void)          /* TRUE: something was changed, once more */
{
    static UBYTE name[256][32]; static ULONG move[512]; ULONG i; BLOCK(b); BLOCK(h); BLOCK(p); BOOL again = FALSE;
    memset(used, 0, bytes); memset(hdr, 0, bytes); SET(used, root); SET(hdr, root); nobj = 0; add(root, 0, IS_ROOT);
    for (i = 0; i < nobj && !stop(); i++) {
        ULONG dir = obj[i].key, slot; int nmove = 0;
        if (obj[i].type != IS_DIR && obj[i].type != IS_ROOT) continue;
        get(dir, b);
        for (slot = 0; slot < TAB; slot++) {
            ULONG pk = dir, q = b[TABLE + slot]; int pi = TABLE + slot, n = 0, j;
            while (q) {
                BOOL ok = FALSE, sumok, away = FALSE; const char *why = 0;
                if (!inside(q)) why = "is outside the disk";
                else if (BIT(used, q)) why = "belongs to another entry";
                else if (!get(q, h)) why = "cannot be read";
                else if (!core(q, h)) why = "is no header";
                else {
                    sumok = !sum(h); ok = TRUE;
                    if (!sumok && (!nameok(BNAME(h)) || hash(BNAME(h)) != slot || h[PARENT] != dir)) { ok = FALSE; why = "is damaged"; }
                    else if (h[PARENT] != dir && (h[PARENT] == root || inside(h[PARENT]) && get(h[PARENT], p) && core(h[PARENT], p) && (LONG)p[SEC] == IS_DIR)) { ok = FALSE; why = "belongs to another drawer"; }
                }
                if (!ok) { fault("%s: entry block %lu %s, taken out", path(dir), q, why); setlong(pk, pi, 0); cut(dir, slot); again = TRUE; break; }
                if (!sumok) { fault("%s: header with a wrong checksum", path(q)); put(q, h, SUM); }
                if (h[PARENT] != dir) { fault("%s: wrong drawer number %lu", path(q), h[PARENT]); h[PARENT] = dir; put(q, h, SUM); }
                if (h[DATE] > 65535 || h[DATE + 1] > 65535 || h[DATE + 2] > 65535) { fault("%s: impossible date, taken out", path(q)); h[DATE] = h[DATE + 1] = h[DATE + 2] = 0; put(q, h, SUM); }
                if (((UBYTE *)&h[COMMENT])[0] > 79) { fault("%s: damaged comment, taken out", path(q)); ((UBYTE *)&h[COMMENT])[0] = 0; put(q, h, SUM); }
                SET(used, q); SET(hdr, q);
                if (!nameok(BNAME(h))) { fault("%s: block %lu has no proper name", path(dir), q); away = TRUE; }
                else if (hash(BNAME(h)) != slot) { fault("%s: in the wrong chain, cannot be opened by name", path(q)); away = TRUE; }
                else { for (j = 0; j < n; j++) if (equal(name[j], BNAME(h))) { fault("%s: this name is there twice", path(q)); rename_(q, h); put(q, h, SUM); away = TRUE; break; } }
                if (away && nmove < 512) { move[nmove++] = q; setlong(pk, pi, h[CHAIN]); q = h[CHAIN]; again = TRUE; continue; }
                if (n < 256) CopyMem(BNAME(h), name[n++], 32);
                add(q, dir, h[SEC]); pk = q; pi = CHAIN; q = h[CHAIN];
            }
        }
        while (nmove) attach(dir, move[--nmove]);
    }
    return again;
}
/* headers that no drawer knows */
static BOOL lost(void)
{
    ULONG i, k, n = 0, m = 0, waiting = 0, first = 0, to; struct Obj *o = 0; BLOCK(b); BOOL any = FALSE; char s[40];
    memset(seen, 0, bytes); memset(orphan, 0, bytes); memset(keep, 0, bytes);
    for (i = 0; i < nobj && !stop(); i++) if (obj[i].type == IS_FILE) marked(obj[i].key, seen);
    for (k = reserved; k < total && !stop(); k++) {
        BOOL firm; if (!(k & 7) && k + 8 <= total) { ULONG i8 = k >> 3; if ((UBYTE)(used[i8] | seen[i8] | dead[i8] | (deleted ? 0 : mapknown[i8] & mapfree[i8])) == 255) { k += 7; continue; } }
        if (BIT(used, k) || BIT(seen, k) || BIT(dead, k) || BIT(mapknown, k) && BIT(mapfree, k) && !deleted) continue;
        if (!get(k, b) || !core(k, b) || sum(b) || !nameok(BNAME(b))) continue;
        firm = wascut(b[PARENT], hash(BNAME(b))) || BIT(mapknown, k) && !BIT(mapfree, k) && !doubt;
        if (n == m) { ULONG mm = m ? m * 2 : 128; struct Obj *x = mem(mm * sizeof(*x)); if (!x) break; if (o) { CopyMem(o, x, n * sizeof(*x)); FreeVec(o); } o = x; m = mm; }
        o[n].key = k; o[n].parent = b[PARENT]; o[n++].type = (LONG)b[SEC] * 2 + firm;
        SET(keep, k); if ((LONG)b[SEC] == IS_DIR) SET(orphan, k); else if ((LONG)b[SEC] == IS_FILE) marked(k, keep);         /* nothing new goes onto what may be brought back */
    }
    for (i = 0; i < n && !stop(); i++) {
        BOOL firm = o[i].type & 1, dir = o[i].type >> 1 == IS_DIR; ULONG p = o[i].parent, q; int deep;
        k = o[i].key;
        if (p != k && inside(p) && BIT(orphan, p)) { waiting++; if (dir && !first) first = k; continue; }        /* with its drawer */
        if (o[i].type >> 1 == IS_FILE) { if (!firm && !marked(k, 0)) continue; marked(k, seen); }
        if (o[i].type >> 1 == IS_LFILE || o[i].type >> 1 == IS_LDIR) if (!firm) continue;
        if (isdir(p)) {
            to = p;
            if (!firm) { for (q = p, deep = 0; q != root && deep++ < 30; q = b[PARENT]) { get(q, b); if (b[PARENT] == root && BNAME(b)[0] == 9 && !memcmp(BNAME(b) + 1, "Recovered", 9)) break; } if (q == root || deep > 30) to = drawer(root, "Recovered"); }
        }
        else { sprintf(s, "drawer-%lu", p); if ((to = drawer(root, "Recovered"))) to = drawer(to, s); }
        if (!to) break;
        SET(used, k); SET(hdr, k); attach(to, k); any = TRUE;
        fault("%s: %s, brought back", path(k), firm ? "lost, in no drawer" : "in no drawer, deleted or lost");
    }
    if (!any && waiting && first && !stop()) { get(first, b); if ((to = drawer(root, "Recovered"))) { SET(used, first); SET(hdr, first); attach(to, first); any = TRUE; fault("%s: lost, brought back", path(first)); } }
    if (o) FreeVec(o);
    return any;
}
/* ---- links ---- */
static void takeout(ULONG dir, ULONG k)
{
    BLOCK(b); BLOCK(c); ULONG pk = dir, q; int pi; get(k, b); pi = TABLE + hash(BNAME(b)); get(dir, c);
    for (q = c[pi]; q && q != k; q = c[CHAIN]) { pk = q; pi = CHAIN; get(q, c); }
    if (q == k) setlong(pk, pi, b[CHAIN]);
}
static BOOL links(void)
{
    ULONG i, j, n = 0, k, c; struct Obj *l = 0; BLOCK(b); BOOL again = FALSE;
    for (i = 0; i < nobj; i++) if (obj[i].type == IS_LFILE || obj[i].type == IS_LDIR) n++;
    if (n && !(l = mem(n * sizeof(*l)))) return FALSE;
    for (i = n = 0; i < nobj && !stop(); i++) if (obj[i].type == IS_LFILE || obj[i].type == IS_LDIR) {
        ULONG r; BLOCK(t); get(obj[i].key, b); r = b[REAL];
        if (!inside(r) || !BIT(hdr, r) || !get(r, t) || (LONG)t[SEC] != (obj[i].type == IS_LFILE ? IS_FILE : IS_DIR)) { fault("%s: link to something that is gone, taken out", path(obj[i].key)); takeout(obj[i].parent, obj[i].key); SET(dead, obj[i].key); again = TRUE; continue; }
        l[n].key = obj[i].key; l[n++].parent = r;
    }
    if (!again) for (i = 0; i < nobj && !stop(); i++) if (obj[i].type == IS_FILE || obj[i].type == IS_DIR) {
        ULONG r = obj[i].key, want = 0, first; BOOL bad = FALSE;
        for (j = 0; j < n; j++) if (l[j].parent == r) want++;
        get(r, b); first = b[LINKS];
        for (k = first, c = 0; k; k = b[LINKS]) if (!inside(k) || !BIT(hdr, k) || !get(k, b) || (LONG)b[SEC] != IS_LFILE && (LONG)b[SEC] != IS_LDIR || b[REAL] != r || ++c > want) { bad = TRUE; break; }
        if (!bad && c == want) continue;
        fault("%s: the chain of its links is wrong", path(r));
        for (k = 0, j = 0; j < n; j++) if (l[j].parent == r) { setlong(l[j].key, LINKS, k); k = l[j].key; }
        setlong(r, LINKS, k);
    }
    if (l) FreeVec(l);
    return again;
}

/* ---- files ---- */
#define PER (fast ? BS : BS - 24)
#define BLOCKS(size) ((size) / PER + ((size) % PER != 0))
static BOOL claim(ULONG k) { if (!inside(k) || BIT(used, k)) return FALSE; SET(used, k); return TRUE; }
static void lists(ULONG k)      /* the list blocks of a file */
{
    BLOCK(b); ULONG at = k, x, n = 0;
    get(k, b);
    while ((x = b[EXT])) {
        BLOCK(c); BOOL ok = inside(x) && !BIT(used, x) && get(x, c) && c[TYPE] == T_LIST && c[OWN] == x && c[PARENT] == k;
        if (!ok) { fault("%s: list block %lu is damaged, the file ends before it", path(k), x); setlong(at, EXT, 0); break; }
        SET(used, x);
        if (sum(c) || (LONG)c[SEC] != IS_FILE) { fault("%s: list block %lu has a wrong checksum", path(k), x); c[SEC] = IS_FILE; put(x, c, SUM); }
        at = x; CopyMem(c, b, BS); n++;
    }
}
struct Job { struct Job *next; ULONG at, from; int i; }; static struct Job *jobs;
static void tables(ULONG k)     /* counts, size, and which data blocks are its own */
{
    BLOCK(b); ULONG at = k, n, i, have = 0, size, need, wrong = 0, last = 0;
    get(k, b); size = b[SIZE];
    for (;;) {
        ULONG next = b[EXT]; BOOL ch = FALSE;
        n = places(b);
        if (!next && b[NUM] < n && b[NUM] <= TAB && have + b[NUM] == BLOCKS(size)) { for (i = b[NUM]; i < TAB; i++) b[TABLE + TAB - 1 - i] = 0; n = b[NUM]; fault("%s: numbers behind the end of its table", path(k)); ch = TRUE; }
        if (b[NUM] != n) { fault("%s: wrong number of blocks in its table", path(k)); b[NUM] = n; ch = TRUE; }
        if (ch) put(at, b, SUM);
        for (i = 0; i < n; i++) {
            ULONG q = b[TABLE + TAB - 1 - i]; last = q;
            if (claim(q)) continue;
            wrong++;
            { struct Job *j = mem(sizeof(*j)); if (!j) return; j->at = at; j->i = TABLE + TAB - 1 - i; j->from = inside(q) ? q : 0; j->next = jobs; jobs = j; }
        }
        have += n;
        if (!next || stop()) break;
        at = next; get(at, b);
    }
    if (wrong) fault("%s: %lu of its blocks also belong to something else or are outside: look at its contents", path(k), wrong);
    need = BLOCKS(size);
    if (need != have) {
        ULONG now = have * PER;
        if (!fast && have && inside(last) && get(last, b) && b[TYPE] == T_DATA && b[OWN] == k && b[3] && b[3] <= PER) now = (have - 1) * PER + b[3];
        fault("%s: %lu bytes, but blocks for %lu: length changed", path(k), size, now); setlong(k, SIZE, now);
    }
    get(k, b); if (!fast && b[FIRST] != (b[NUM] ? b[TABLE + TAB - 1] : 0)) { fault("%s: wrong first block", path(k)); setlong(k, FIRST, b[NUM] ? b[TABLE + TAB - 1] : 0); }
}
static void separate(void)      /* a block that two have: the second one gets a copy */
{
    struct Job *j; BLOCK(b); BLOCK(h); ULONG q;
    while ((j = jobs)) {
        jobs = j->next;
        if (!stop() && (q = allocate())) { memset(b, 0, BS); if (j->from) get(j->from, b); put(q, b, -1); get(j->at, h); h[j->i] = q; if (!fast && j->i == TABLE + TAB - 1 && (LONG)h[TYPE] == T_HEAD) h[FIRST] = q; put(j->at, h, SUM); }
        FreeVec(j);
    }
}
static BOOL alldata;
static void data(ULONG k)       /* OFS: the heads of the data blocks */
{
    BLOCK(b); BLOCK(d); ULONG n, i, seq = 0, size, other = 0, number = 0, sums = 0, un = 0; get(k, b); size = b[SIZE];
    for (;;) {
        ULONG next = b[EXT], after = 0; BLOCK(c); if (next) get(next, c);
        n = b[NUM];
        for (i = 0; i < n && !stop(); i++) {
            ULONG q = b[TABLE + TAB - 1 - i], want; 
            after = i + 1 < n ? b[TABLE + TAB - 2 - i] : next ? c[TABLE + TAB - 1] : 0; want = size - seq * PER; if (want > PER) want = PER; seq++;
            if (!get(q, d)) { un++; continue; }
            if (fast) continue;
            if (d[0] != T_DATA || d[1] != k) other++; else if (sum(d)) sums++; else if (d[2] != seq || d[3] != want || d[4] != after) number++; else continue;
            d[0] = T_DATA; d[1] = k; d[2] = seq; d[3] = want; d[4] = after; put(q, d, SUM);
        }
        if (!next || stop()) break;
        CopyMem(c, b, BS);
    }
    if (other) fault("%s: %lu blocks hold something else: look at its contents", path(k), other);
    if (sums) fault("%s: %lu blocks with a wrong checksum: look at its contents", path(k), sums);
    if (number) fault("%s: %lu blocks numbered wrongly, contents right", path(k), number);
    if (un && !quiet) printf("%s: %lu blocks cannot be read\n", path(k), un);
}

/* ---- directory cache ---- */
static BOOL cachechain(ULONG dir)       /* are its blocks its own? */
{
    BLOCK(b); ULONG q, n = 0; get(dir, b);
    for (q = b[EXT]; q; q = b[4]) { if (!inside(q) || BIT(used, q) || !get(q, b) || b[TYPE] != T_CACHE || b[OWN] != q || b[2] != dir) return FALSE; SET(used, q); n++; }
    return n > 0;
}
static ULONG record(const ULONG *h, UBYTE *r)
{
    const UBYTE *n = (UBYTE *)&h[NAME], *c = (UBYTE *)&h[COMMENT]; UBYTE nl = *n, cl = *c > 79 ? 79 : *c; ULONG len = 25 + nl + cl, v; UWORD *w = (UWORD *)r;
    v = h[OWN]; w[0] = v >> 16; w[1] = v; v = (LONG)h[SEC] < 0 ? h[SIZE] : 0; w[2] = v >> 16; w[3] = v; v = h[PROT]; w[4] = v >> 16; w[5] = v; v = h[OWNER]; w[6] = v >> 16; w[7] = v;
    w[8] = h[DATE]; w[9] = h[DATE + 1]; w[10] = h[DATE + 2]; r[22] = h[SEC]; r[23] = nl; CopyMem((APTR)(n + 1), r + 24, nl); r[24 + nl] = cl; CopyMem((APTR)(c + 1), r + 25 + nl, cl);
    if (len & 1) r[len++] = 0;
    return len;
}
static void cache(ULONG dir)
{
    static UWORD rec[80], old[80]; BLOCK(b); BLOCK(h); BLOCK(c); ULONG q, i, n = 0, want = 0, at, slot, len; BOOL bad = FALSE;
    get(dir, b);
    for (slot = 0; slot < TAB; slot++) for (q = b[TABLE + slot]; q && !stop(); q = h[CHAIN]) { if (!get(q, h)) break; want++; }
    if (!b[EXT]) bad = TRUE;
    for (q = b[EXT]; q && !bad; q = c[4]) {
        get(q, c); if (sum(c)) bad = TRUE;
        for (i = 0, at = 24; i < c[3] && !bad; i++) {
            UBYTE *r = (UBYTE *)c + at; ULONG k;
            if (at > BS - 26 || at + 25 + r[23] > BS || at + 25 + r[23] + r[24 + r[23]] > BS) { bad = TRUE; break; }
            k = *(ULONG *)r; if (!inside(k) || !BIT(hdr, k) || !get(k, h) || h[PARENT] != dir) { bad = TRUE; break; }
            len = record(h, (UBYTE *)rec); if (at + len > BS) len = BS - at;
            CopyMem(r, old, len); if ((25 + r[23] + r[24 + r[23]]) & 1) ((UBYTE *)old)[len - 1] = 0;
            if (memcmp(old, rec, len)) bad = TRUE;
            at += len; n++;
        }
    }
    if (!bad && n == want) return;
    fault("%s: its directory cache does not agree with its files", path(dir));
    for (q = b[EXT], i = 0; q && inside(q) && get(q, c) && c[TYPE] == T_CACHE && c[2] == dir && i++ < 10000; q = c[4]) CLR(used, q);
    {
        ULONG me = allocate(), next; if (!me) return;
        setlong(dir, EXT, me); memset(c, 0, BS); at = 24; n = 0;
        get(dir, b);
        for (slot = 0; slot < TAB; slot++) for (q = b[TABLE + slot]; q && !stop(); q = h[CHAIN]) {
            get(q, h); len = record(h, (UBYTE *)rec);
            if (at + len > BS) { if (!(next = allocate())) return; c[0] = T_CACHE; c[1] = me; c[2] = dir; c[3] = n; c[4] = next; put(me, c, SUM); memset(c, 0, BS); at = 24; n = 0; me = next; }
            CopyMem(rec, (UBYTE *)c + at, len); at += len; n++;
        }
        c[0] = T_CACHE; c[1] = me; c[2] = dir; c[3] = n; c[4] = 0; put(me, c, SUM);
    }
}

/* ---- the map of free blocks ---- */
static ULONG *page, npages, need;       /* npages: what the disk has. 3.1 makes one more than it needs with blocks of 16 KB, three more with 32 KB, and lists them in the root: they stay */
static void findpages(BOOL first)       /* where the map is; first: what it says */
{
    BLOCK(b); BLOCK(r); ULONG i = 0, j, k, x; get(root, r); npages = need; memset(page, 0, (need + 25) * 4);
    for (; i < 25 && i < npages; i++) page[i] = r[PAGES + i];
    for (x = r[PAGEX], k = 0; i < npages && x && inside(x) && k++ < npages && get(x, b); x = b[W - 1]) for (j = 0; j < W - 1 && i < npages; j++) page[i++] = b[j];
    if (bsh > 9) for (i = need; i < 25 && (x = r[PAGES + i]) && inside(x) && get(x, b) && !sum(b) && !core(x, b); i++) page[npages++] = x;
    if (first) for (i = 0; i < need; i++) if (inside(page[i]) && get(page[i], b) && !sum(b) && !core(page[i], b))
        for (j = 0; j < (W - 1) * 32 && (k = reserved + i * (W - 1) * 32 + j) < total; j++) { if (!(j & 7) && k + 8 <= total) { set8(mapknown, k, 255); set8(mapfree, k, ((UBYTE *)b)[4 + (j >> 3 ^ 3)]); j += 7; continue; } SET(mapknown, k); if (b[1 + (j >> 5)] >> (j & 31) & 1) SET(mapfree, k); }
}
static BOOL claimpages(void)            /* FALSE: they need new places */
{
    BLOCK(b); ULONG i, x, k = 0; BOOL ok = TRUE; get(root, b); npages = need; findpages(FALSE);
    if (npages > 25) for (x = b[PAGEX], i = 25; i < npages; i += W - 1, x = b[W - 1]) if (!claim(x) || !get(x, b)) { ok = FALSE; break; } else k++;
    for (i = 0; i < npages; i++) if (!claim(page[i])) { page[i] = 0; ok = FALSE; }
    if (bsh > 9 && npages < 25 && get(root, b) && b[PAGES + npages]) ok = FALSE;        /* it lists something else, too */
    return ok;
}
static void map(BOOL placed)
{
    BLOCK(b); BLOCK(w); BLOCK(r); ULONG i, j, k, isfree = 0, isused = 0, sums = 0;
    if (!placed) {
        ULONG x = 0, at = 0;
        fault("The map of free blocks is damaged, made anew");
        for (i = 0; i < npages; i++) if (!page[i] && !(page[i] = allocate())) return;
        get(root, r); for (i = 0; i < 25; i++) r[PAGES + i] = i < npages ? page[i] : 0;
        r[PAGEX] = 0; put(root, r, SUM);
        for (i = 25; i < npages; i += W - 1) { if (!(x = allocate())) return; if (!at) setlong(root, PAGEX, x); else { get(at, b); b[W - 1] = x; put(at, b, -1); } memset(b, 0, BS); for (j = 0; j < W - 1 && i + j < npages; j++) b[j] = page[i + j]; put(x, b, -1); at = x; }
    }
    for (i = 0; i < npages && !stop(); i++) {
        ULONG before = isfree + isused; BOOL s;
        get(page[i], b); s = sum(b) != 0; if (s && placed) sums++;
        memset(w, 0, BS);
        for (j = 0; j < (W - 1) * 32 && (k = reserved + i * (W - 1) * 32 + j) < total; j++) {
            BOOL f, m; if (!(j & 7) && k + 8 <= total) { UBYTE x = ~eight(used, k), y = ((UBYTE *)b)[4 + (j >> 3 ^ 3)]; ((UBYTE *)w)[4 + (j >> 3 ^ 3)] = x; isused += ones[x & ~y & 255]; isfree += ones[y & ~x & 255]; j += 7; continue; }
            f = !BIT(used, k); m = b[1 + (j >> 5)] >> (j & 31) & 1;
            if (f) w[1 + (j >> 5)] |= 1UL << (j & 31);
            if (f && !m) isused++; if (!f && m) isfree++;
        }
        if (isfree + isused != before || s) put(page[i], w, 0);
    }
    if (placed) {
        if (sums) fault("The map of free blocks has a wrong checksum");
        if (isfree) fault("%lu blocks in use are marked as free", isfree);
        if (isused) fault("%lu free blocks are marked as in use", isused);
    }
    get(root, r); if (r[VALID] != ~0UL) { fault("The disk was not finished: marked as \"validating\""); r[VALID] = ~0; put(root, r, SUM); }
}

/* ---- all of it ---- */
static void rootblock(void)
{
    BLOCK(b); struct DateStamp d; BOOL ok = get(root, b);
    if (ok && b[TYPE] == T_HEAD && b[SEC] == IS_ROOT && nameok(BNAME(b))) {
        if (b[3] != TAB) { fault("The root says %lu instead of %d", b[3], TAB); b[3] = TAB; put(root, b, SUM); }
        else if (sum(b)) { fault("The root has a wrong checksum"); put(root, b, SUM); }
        return;
    }
    fault("The root block is gone: made anew, the name of the disk is \"Repaired\""); newroot = TRUE;
    memset(b, 0, BS); b[TYPE] = T_HEAD; b[3] = TAB; b[SEC] = IS_ROOT; setname(b, "Repaired"); DateStamp(&d); CopyMem(&d, &b[DATE], 12); CopyMem(&d, &b[LINKS], 12); CopyMem(&d, &b[MADE], 12);
    put(root, b, SUM);
}
static void run(void)
{
    ULONG i; BOOL placed; int turn = 0; BLOCK(b);
    get(0, b); if (b[0] != (0x444f5300 | kind)) { fault("The boot block does not say what kind of disk this is"); b[0] = 0x444f5300 | kind; put(0, b, -1); }
    rootblock();
    do { while (tree() && !stop() && turn++ < 1000); } while (!stop() && turn++ < 1000 && (lost() || links()));
    if (stop()) return;
    memset(keep, 0, bytes);
    for (i = 0; i < nobj && !stop(); i++) if (obj[i].type == IS_FILE) lists(obj[i].key);
    placed = claimpages();
    if (cached) for (i = 0; i < nobj && !stop(); i++) if ((obj[i].type == IS_DIR || obj[i].type == IS_ROOT) && !cachechain(obj[i].key)) setlong(obj[i].key, EXT, 0);
    for (i = 0; i < nobj && !stop(); i++) if (obj[i].type == IS_FILE) tables(obj[i].key);
    memset(seen, 0, bytes); separate();
    if (!fast || alldata) for (i = 0; i < nobj && !stop(); i++) if (obj[i].type == IS_FILE) data(obj[i].key);
    if (cached) for (i = 0; i < nobj && !stop(); i++) if (obj[i].type == IS_DIR || obj[i].type == IS_ROOT) cache(obj[i].key);
    if (!stop()) map(placed);
}
#include "other.c"

#ifndef PART                    /* src/diskdefrag uses everything above, and opendrive() */
/* ---- writing, and back ---- */
struct Undo { ULONG magic, version, total, start, count, loose; };
/* version 2, for PFS3: when it gets its disk back it writes a new extension of the root at once, so the disk is never as the repair has left it. Everything else it writes to new places, up to the
 * pointers in the root: if these are the same, nothing has happened since. So the root and the extension as the repair left them come first, then "loose" blocks that may have changed: the root with
 * the map of the reserved area, the extension, and the places that the repair has made free, where the new one may be. */
#define MAGIC 0x4f4b5231        /* OKR1 */
static ULONG mix(const ULONG *b) { ULONG s = 5381; int i; for (i = 0; i < W; i++) s = s * 33 + b[i]; return s; }
static ULONG next(const UBYTE *m, ULONG k) { while (k < total) { if (!(k & 31) && !*(ULONG *)(m + (k >> 3)) && k + 32 <= total) k += 32; else if (BIT(m, k)) return k; else k++; } return total; }
static BOOL writeout(BPTR undo, BOOL noundo)
{
    ULONG k, n = 0, bad = 0; struct Ov *o; BLOCK(b); struct Undo u;
    memset(seen, 0, bytes); for (k = 0; k < 1024; k++) for (o = ov[k]; o; o = o->next) if (o->block < total) SET(seen, o->block);       /* the changed ones, in their order */
    for (k = 0; (k = next(seen, k)) < total; k++) if ((o = changed(k)) && !BIT(unread, k) && disk(k, b) && !memcmp(b, o->data, BS)) o->block = ~0; else if (o) n++;
    if (undo) {
        UBYTE *soft = 0; u.magic = MAGIC; u.version = 1 | (bsh - 9) << 8; u.total = total; u.start = start; u.count = n; u.loose = 0;
        if (other == &pfs) {
            if (!(soft = mem(bytes))) return FALSE; get(2, b); u.version = 2;
            for (k = 2; k < 2 + P.cluster; k++) SET(soft, k); for (k = R[22]; k < R[22] + P.rc && k < total; k++) SET(soft, k);
            for (k = P.first; k + P.rc <= P.last + 1; k += P.rc) { ULONG bit = 96 + (k - P.first) / P.rc, z = 3 + (bit >> 12); BLOCK(c); int i; if (get(z, b) && disk(z, c) && b[(bit & 4095) >> 5] & ~c[(bit & 4095) >> 5] & HEADBIT >> (bit & 31)) for (i = 0; i < P.rc; i++) SET(soft, k + i); }
            for (k = 0; (k = next(soft, k)) < total; k++) { u.loose++; if (!changed(k)) u.count++; }
        }
        if (Write(undo, &u, sizeof(u)) != sizeof(u)) goto fail;
        if (soft) {
            if (!get(2, b) || Write(undo, b, BS) != (LONG)BS || !get(b[22], b) || Write(undo, b, BS) != (LONG)BS) goto fail;
            for (k = 0; (k = next(soft, k)) < total; k++) { ULONG h[2]; disk(k, b); h[0] = k; h[1] = 0; if (Write(undo, h, 8) != 8 || Write(undo, b, BS) != (LONG)BS) goto fail; }
        }
        for (k = 0; (k = next(seen, k)) < total; k++) if ((o = changed(k)) && !(soft && BIT(soft, k))) { ULONG h[2]; disk(k, b); h[0] = k; h[1] = mix(o->data); if (Write(undo, h, 8) != 8 || Write(undo, b, BS) != (LONG)BS) goto fail; }
    } else if (!noundo) return FALSE;
    for (k = 0; (k = next(seen, k)) < total; k++) if ((o = changed(k))) {
        UBYTE *p = line[0].data; line[0].at = ~0;
        CopyMem(o->data, p, BS); if (!raw(TRUE, k, 1, p)) { bad++; printf("block %lu cannot be written\n", k); continue; }
    }
    if (io) { io->io_Command = CMD_UPDATE; DoIO((struct IORequest *)io); io->io_Command = CMD_CLEAR; DoIO((struct IORequest *)io); }
    for (k = 0; (k = next(seen, k)) < total; k++) if ((o = changed(k))) { UBYTE *p = line[0].data; if (!raw(FALSE, k, 1, p) || memcmp(p, o->data, BS)) { bad++; printf("block %lu is not on the disk as written\n", k); } }
    printf("%lu blocks written\n", n);
    return !bad;
fail:
    printf("The undo file cannot be written: error %ld. The disk was not changed.\n", (long)IoErr()); return FALSE;
}
static BOOL alike(const ULONG *a, const ULONG *b, BOOL root_)    /* but for what a mount changes: the stamp and the place of the extension; or in the extension the stamp, dates, where it goes on searching */
{
    int i; for (i = 0; i < W; i++) if (a[i] != b[i] && i != 2 && !(root_ ? i == 22 : i >= 4 && i <= 6 || i == 11 || i == 12)) return FALSE; return TRUE;
}
static BOOL remounted(BPTR f, ULONG loose)      /* PFS3: has nothing happened since but that? After a power failure in the repair each of the two may be the old one still */
{
    Block r, x, now, b, c; ULONG i, h[2]; BOOL root_, ext_ = FALSE; if (Read(f, r, 512) != 512 || Read(f, x, 512) != 512 || !disk(2, now)) return FALSE;
    if (Read(f, h, 8) != 8 || h[0] != 2 || Read(f, b, 512) != 512) return FALSE; root_ = alike(now, r, TRUE) || alike(now, b, TRUE); if (!memcmp(now, b, 512)) return TRUE;
    if (!root_ || now[22] >= total || !disk(now[22], c)) return FALSE; if (alike(c, x, FALSE)) return TRUE;
    for (i = 1; i < loose && !ext_ && Read(f, h, 8) == 8 && Read(f, x, 512) == 512; i++) if (h[0] == b[22] || h[0] == r[22]) ext_ = alike(c, x, FALSE);
    return ext_;
}
static int restore(char *name)
{
    BPTR f = Open(name, MODE_OLDFILE); struct Undo u; ULONG i, h[2], turn; BLOCK(b); BLOCK(c); int rc = 10;
    if (!f) { printf("%s: error %ld\n", name, (long)IoErr()); return 10; }
    if (Read(f, &u, sizeof(u)) != sizeof(u) || u.magic != MAGIC || (u.version & 255) != 1 && u.version != 2) { printf("%s is no undo file\n", name); goto out; }
    if (u.total != total || u.start != start || u.version >> 8 != (ULONG)bsh - 9) { printf("The undo file is from another disk\n"); goto out; }
    if (u.version == 2 && !remounted(f, u.loose)) { printf("The disk has been changed since the repair: not put back\n"); goto out; }
    for (turn = 0; turn < 2; turn++) {          /* first look whether everything is as the repair left it */
        Seek(f, sizeof(u) + (u.version == 2 ? 1024 : 0), OFFSET_BEGINNING);
        for (i = 0; i < u.count; i++) {
            if (Read(f, h, 8) != 8 || Read(f, b, BS) != (LONG)BS || h[0] >= total) { printf("The undo file is not complete\n"); goto out; }
            if (!turn) { if (i >= u.loose && disk(h[0], c) && mix(c) != h[1] && memcmp(b, c, BS)) { printf("The disk has been changed since the repair (block %lu): not put back\n", h[0]); goto out; } }
            else { line[0].at = ~0; CopyMem(b, line[0].data, BS); if (!raw(TRUE, h[0], 1, line[0].data)) { printf("block %lu cannot be written\n", h[0]); goto out; } }
        }
    }
    if (io) { io->io_Command = CMD_UPDATE; DoIO((struct IORequest *)io); }
    printf("%lu blocks put back: the disk is as it was before the repair\n", u.count); rc = 0;
out:
    Close(f); return rc;
}

/* ---- files to another disk ---- */
static ULONG ncopied, nbad;
static void copyfile(ULONG k, char *to, ULONG *h)
{
    BPTR f; BLOCK(b); BLOCK(d); ULONG left, i, n = 0; BOOL holes = FALSE;
    if (!(f = Open(to, MODE_NEWFILE))) { printf("%s: error %ld\n", to, (long)IoErr()); nbad++; return; }
    get(k, b); left = b[SIZE];
    for (;;) {
        for (i = 0; i < b[NUM] && left && !stop(); i++) {
            ULONG len = left < PER ? left : PER; UBYTE *p = (UBYTE *)d + (fast ? 0 : 24);
            if (!get(b[TABLE + TAB - 1 - i], d)) holes = TRUE;
            if (Write(f, p, len) != (LONG)len) { printf("%s: error %ld\n", to, (long)IoErr()); nbad++; Close(f); return; }
            left -= len;
        }
        if (!b[EXT] || !left || stop() || !eachlist(k, b, &n)) break;
    }
    Close(f); ncopied++;
    if (holes || left) { printf("%s: parts of it could not be read, they are empty in the copy\n", to); nbad++; }
}
static int copied(char *to) { printf("%lu files copied to %s", ncopied, to); if (nbad) printf(", %lu with faults", nbad); printf("\n"); return nbad ? 5 : 0; }
static int copyall(char *to)
{
    static char p[600]; ULONG i; BLOCK(b); BPTR l;
    if (!(l = Lock(to, ACCESS_READ)) && !(l = CreateDir(to))) { printf("%s: error %ld\n", to, (long)IoErr()); return 10; }
    UnLock(l);
    for (i = 1; i < nobj && !stop(); i++) {     /* a drawer is always in the list before what is in it */
        char *s = path(obj[i].key); LONG t = obj[i].type; ULONG k = obj[i].key;
        strncpy(p, to, 180); p[180] = 0; if (!AddPart(p, s, sizeof(p))) { printf("%s: name too long\n", s); nbad++; continue; }
        get(k, b);
        if (t == IS_DIR) { if ((l = CreateDir(p))) UnLock(l); else if (IoErr() != ERROR_OBJECT_EXISTS) { printf("%s: error %ld\n", p, (long)IoErr()); nbad++; } }
        else if (t == IS_FILE) copyfile(k, p, b);
        else if (t == IS_LFILE) copyfile(b[REAL], p, b);
        else if (t == IS_SOFT) { ((UBYTE *)b)[24 + TAB * 4] = 0; if (!MakeLink(p, (LONG)((UBYTE *)b + 24), TRUE)) printf("%s: soft link to %s, not made\n", p, (char *)b + 24); }
        else { printf("%s: link to a drawer, not copied\n", p); continue; }
        get(k, b);
    }
    for (i = nobj; i-- > 1 && !stop();) if (obj[i].type != IS_LDIR && obj[i].type != IS_SOFT) {        /* dates last, and from the bottom up */
        char c[80]; UBYTE *n; ULONG k = obj[i].key; int len;
        strncpy(p, to, 180); p[180] = 0; if (!AddPart(p, path(k), sizeof(p))) continue;
        get(k, b); n = (UBYTE *)&b[COMMENT]; len = *n > 79 ? 79 : *n; CopyMem(n + 1, c, len); c[len] = 0;
        if (len) SetComment(p, c); SetFileDate(p, (struct DateStamp *)&b[DATE]); if (b[PROT]) SetProtection(p, b[PROT]);
    }
    return copied(to);
}
/* the same for PFS3 and SFS */
static BPTR out; static ULONG left_; static BOOL holes_;
static BOOL piece(ULONG at, ULONG n)
{
    static ULONG b[16 * 128]; ULONG m, l;
    for (; n && left_; at += m, n -= m) { if (stop()) return FALSE; m = n < 16 ? n : 16; l = left_ < m * 512 ? left_ : m * 512; if (!getn(at, m, b)) holes_ = TRUE; if (Write(out, b, l) != (LONG)l) { left_ = ~0; return FALSE; } left_ -= l; }
    return left_ != 0;
}
static int copyothers(char *to)
{
    static char p[800], t[256]; static struct Info x; ULONG i; BPTR l;
    if (!(l = Lock(to, ACCESS_READ)) && !(l = CreateDir(to))) { printf("%s: error %ld\n", to, (long)IoErr()); return 10; }
    UnLock(l);
    for (i = 1; i < nnd && !stop(); i++) {
        LONG y = nd[i].type; strncpy(p, to, 180); p[180] = 0; if (!other->info(i, &x) || !AddPart(p, npath(i), sizeof(p))) { nbad++; continue; }
        if (y == P_DIR) { if ((l = CreateDir(p))) UnLock(l); else if (IoErr() != ERROR_OBJECT_EXISTS) { printf("%s: error %ld\n", p, (long)IoErr()); nbad++; } }
        else if (y == P_SOFT) { if (!other->soft(i, t) || !MakeLink(p, (LONG)t, TRUE)) printf("%s: soft link to %s, not made\n", p, t); }
        else if (y == P_LDIR) printf("%s: link to a drawer, not copied\n", p);
        else if (x.over || x.size > 0x7fffffff) { printf("%s: larger than 2 GB, not copied\n", p); nbad++; }
        else {
            if (!(out = Open(p, MODE_NEWFILE))) { printf("%s: error %ld\n", p, (long)IoErr()); nbad++; continue; }
            left_ = x.size; holes_ = FALSE; other->each(i, piece); if (left_ == ~0UL) printf("%s: error %ld\n", p, (long)IoErr()); else if (left_ || holes_) printf("%s: parts of it could not be read\n", p);
            Close(out); if (left_ || holes_) nbad++; if (left_ != ~0UL) ncopied++;
        }
    }
    for (i = nnd; i-- > 1 && !stop();) if (nd[i].type != P_LDIR && nd[i].type != P_SOFT && other->info(i, &x)) {
        strncpy(p, to, 180); p[180] = 0; if (!AddPart(p, npath(i), sizeof(p))) continue;
        other->info(i, &x); if (x.note[0]) SetComment(p, (char *)x.note); SetFileDate(p, &x.date); if (x.prot) SetProtection(p, x.prot);
    }
    return copied(to);
}

#endif
/* ---- which disk ---- */
/* Twice if the disk was changed: if a drive is taken while Workbench is still looking at the disk it got back a moment ago, 3.2.3's file system keeps its buffers and later uses old blocks.
   With time for Workbench in between: taken at once, 3.2.3 now and then asks about "a checksum error on disk block 0" */
/* pfs3aio forgets on Inhibit() that its timer request (up to 0.7 s) is under way, and sends it again after the release: volumes or programs that wait for a time then hang, or what was written last
   stays off the disk (3.2.3 too; docs/timer.md).  So only let go when that request has run out. */
static void wake(void) { if (envtype >> 8 != 0x444f53) Delay(60); Inhibit(drive, DOSFALSE); }
static void letgo(void)
{
    if (!inhibited) return;
    wake(); inhibited = FALSE;
    if (!written) return;
    Delay(total <= 3600 ? 250 : 100);
    if (Inhibit(drive, DOSTRUE)) wake();
}

static BOOL drivesays(UWORD c) { if (!io) return FALSE; io->io_Command = c; io->io_Flags = 0; io->io_Actual = 0; return !DoIO((struct IORequest *)io) && io->io_Actual; }      /* a drive that does not know the question has no objection */
static BOOL locked(void) { if (!drivesays(TD_PROTSTATUS)) return FALSE; printf("The disk is write protected. Nothing was changed.\n"); return TRUE; }
/* Is it the disk the system runs from, or that this program comes from? Looked at in the DOS list only, before the drive is stopped: with that disk away the machine restarted. A disk that is not
 * in the drive has no task, so with one floppy drive another disk can be checked. */
static const char *systemdisk(struct DeviceNode *d)
{
    static const char *const names[] = { "SYS", "C", "LIBS", "L", "DEVS", "S", "ENVARC", 0 }; static char t[12]; struct DosList *dl, *e, *v; struct FileLock *k = BADDR(GetProgramDir()); const char *found = 0; int i; struct AssignList *a;
    if (!d->dn_Task) return 0; dl = LockDosList(LDF_ALL | LDF_READ);
#define THERE(k) ((k) && ((k)->fl_Task == d->dn_Task) && (!(v = BADDR((k)->fl_Volume)) || v->dol_Task == d->dn_Task))
    if (THERE(k)) found = "this program";
    for (i = 0; names[i] && !found; i++) if ((e = FindDosEntry(dl, (STRPTR)names[i], LDF_ASSIGNS)) && e->dol_Type == DLT_DIRECTORY) {
        k = BADDR(e->dol_Lock); if (THERE(k)) found = names[i];
        for (a = e->dol_misc.dol_assign.dol_List; a && !found; a = a->al_Next) { k = BADDR(a->al_Lock); if (THERE(k)) found = names[i]; }
        if (found) { sprintf(t, "%s:", names[i]); found = t; }
    }
    UnLockDosList(LDF_ALL | LDF_READ); return found;
}
/* the driver's name out of a drive's values, up to its 0: the length in front of it is not always right (3.1 does not look at it; the Blizzard 1230-II's SCSI kit counts wrong) */
static BOOL drivername(const UBYTE *s, char *to)
{
    int i;
    for (i = 0; i < 63 && s[i + 1] >= ' ' && s[i + 1] < 127; i++) to[i] = s[i + 1];
    to[i] = 0; return i && !s[i + 1];
}
static BOOL opendrive(char *name)
{
    struct DosList *dl; struct DeviceNode *d; struct FileSysStartupMsg *m; struct DosEnvec *e; char n[64], dev[64]; UBYTE *s; int l = strlen(name), i; ULONG unit, flags; unsigned long long first, size;
    if (l > 60) return FALSE;
    strcpy(n, name); n[l - 1] = 0;
    dl = LockDosList(LDF_DEVICES | LDF_READ); d = (struct DeviceNode *)FindDosEntry(dl, n, LDF_DEVICES); UnLockDosList(LDF_DEVICES | LDF_READ);
    if (!d) { printf("%s is not a drive. Give the drive (DF0:), not the name of the disk\n", name); return FALSE; }
    { const char *w = systemdisk(d); if (w) { printf("%s is in use by the running system (%s). Start from another disk to do this\n", name, w); return FALSE; } }
    m = BADDR(d->dn_Startup);
    if ((ULONG)d->dn_Startup < 64 || !TypeOfMem(m) || !(e = BADDR(m->fssm_Environ)) || !TypeOfMem(e) || !(s = BADDR(m->fssm_Device)) || !TypeOfMem(s) || !drivername(s, dev) || e->de_TableSize < DE_UPPERCYL) { printf("%s is not a disk drive\n", name); return FALSE; }
    if (e->de_SizeBlock != 128) { printf("%s has sectors larger than 512 bytes: not yet\n", name); return FALSE; }
    if (e->de_SectorPerBlock) envblock = e->de_SectorPerBlock; if (e->de_TableSize >= DE_DOSTYPE) envtype = e->de_DosType;
    unit = m->fssm_Unit; flags = m->fssm_Flags;
    size = (unsigned long long)e->de_Surfaces * e->de_BlocksPerTrack; first = size * e->de_LowCyl; size *= e->de_HighCyl - e->de_LowCyl + 1; reserved = e->de_Reserved;
    if (e->de_Surfaces > 65535 || e->de_BlocksPerTrack > 65535 || first >> 32 || size >> 32 || (first + size) >> 32) { printf("%s ends beyond 2 TB: not yet\n", name); return FALSE; }
    start = first; total = size;
    if (e->de_TableSize >= DE_BUFMEMTYPE) memtype = e->de_BufMemType | MEMF_PUBLIC;
    port = CreateMsgPort(); if (!port || !(io = (struct IOStdReq *)CreateIORequest(port, sizeof(struct IOExtTD)))) return FALSE;
    for (i = 0; !Inhibit(name, DOSTRUE); i++) {      /* 3.2.3 says "in use" (202) until what was written last is on the disk */
        LONG e = IoErr();
        if (e != ERROR_OBJECT_IN_USE || i == 16) { printf("%s cannot be stopped for the check: error %ld\n", name, (long)e); DeleteIORequest((struct IORequest *)io); io = 0; return FALSE; }     /* the device is not open yet: nothing may be sent to it */
        Delay(25);
    }
    inhibited = TRUE; drive = name;
    if (OpenDevice(dev, unit, (struct IORequest *)io, flags)) { printf("%s does not open\n", dev); DeleteIORequest((struct IORequest *)io); io = 0; return FALSE; }
    if (drivesays(TD_CHANGESTATE)) { printf("There is no disk in %s\n", name); return FALSE; }
    if (start + total > BORDER && !(wide = askwide())) { printf("%s ends beyond 4 GB, and %s has no commands for that (NSD or TD64). Nothing was changed\n", name, dev); return FALSE; }
    io->io_Command = CMD_CLEAR; DoIO((struct IORequest *)io);
    return TRUE;
}
static BOOL openimage(char *name)       /* a file with a disk image: AmigaDOS goes up to 2 GB in it */
{
    LONG n;
    if (!(image = Open(name, MODE_OLDFILE))) { printf("%s: error %ld\n", name, (long)IoErr()); return FALSE; }
    if (Seek(image, 0, OFFSET_END) < 0 || (n = Seek(image, 0, OFFSET_BEGINNING)) < 0) { printf("%s: larger than 2 GB, or it cannot be read\n", name); return FALSE; }
    total = (ULONG)n / 512; return TRUE;
}
/* ---- how large are the blocks? ---- */
static void setsize(int s) { bsh = s; W = 1 << (s - 2); TAB = W - 56; lsh = s > 11 ? 15 - s : 4; }
/* what the root says, 9 to 15, or 0: there is none. It is in the middle of the disk, whatever the size. An older root, from before the disk was formatted with other blocks, can still be there: first is
 * the size that is believed if it has one, otherwise the root that was changed last counts */
static BOOL hasroot(int s, ULONG *b)
{
    ULONG sectors = total; BOOL ok; setsize(s); total = sectors >> (s - 9);
    ok = total >= 16 && raw(FALSE, (reserved + total - 1) / 2, 1, b) && b[TYPE] == T_HEAD && b[3] == (ULONG)TAB && b[SEC] == IS_ROOT;
    if (!ok) setsize(9); total = sectors; return ok;
}
static int rootsize(ULONG *b, int first)
{
    int s, found = 0; ULONG day = 0, min = 0, tick = 0;
    if (first && hasroot(first, b)) found = first;
    else for (s = 9; s < 16; s++) if (hasroot(s, b)) {
        ULONG *d = b + LINKS; BOOL good = !sum(b);
        if (!found || good && (d[0] > day || d[0] == day && (d[1] > min || d[1] == min && d[2] > tick))) { found = s; if (good) { day = d[0]; min = d[1]; tick = d[2]; } }
    }
    setsize(9); return found;
}
#define MARK 0x4f4b4446         /* OKDF, in the boot block: DiskDefrag's; long word MARKSIZE says how large the blocks are (0: 512 bytes, 1: 1 KB ...) */
#define MARKSIZE 40
static BOOL rootless;           /* an image larger than a floppy without a root block: only that says how large the blocks are */
/* A drive says it in its environment; if the root says something else, one of them is wrong, and nothing may be changed. An image has only the root. asked: BLOCKSIZE, or 0 */
static BOOL blocksize(const char *name, ULONG asked, char type)
{
    ULONG *b = AllocMem(32768, memtype); int s = 9, have = 0; BOOL ok = FALSE, dos;
    if (!b) { printf("Not enough memory\n"); return FALSE; }
    if (!raw(FALSE, 0, 1, b)) b[0] = 0;
    dos = type != 'P' && type != 'S' && (b[0] >> 8 == 0x444f53 || b[0] == MARK || !pfsid(b[0]) && b[0] >> 8 != 0x534653 && (type || image || envtype >> 8 == 0x444f53));
    if (dos) {
        int mark = b[0] == MARK && b[MARKSIZE] < 7 ? 9 + b[MARKSIZE] : 0;
        if (asked) { for (s = 9; s < 16 && 1UL << s != asked; s++); if (s > 15) { printf("BLOCKSIZE is 512, 1024, 2048, 4096, 8192, 16384 or 32768\n"); goto done; } }
        if (!image) {
            int e; for (e = 9; e < 16 && 1UL << (e - 9) != envblock; e++);
            if (e > 15) { printf("%s: blocks of %lu sectors: not known\n", name, envblock); goto done; }
            if (asked && e != s) { printf("%s is set up for blocks of %lu bytes. Nothing was changed.\n", name, 1UL << e); goto done; }
            s = e;
        }
        have = mark ? mark : rootsize(b, asked || !image ? s : 0);
        if (!asked && image) { rootless = !have && total > 3600; s = have ? have : 9; }
        if (have && have != s) { printf("%s: these would be blocks of %lu bytes, but the disk has %lu. Nothing was changed.\n", name, 1UL << s, 1UL << have); goto done; }
    }
    setsize(s); total >>= s - 9; ok = TRUE;
done:
    FreeMem(b, 32768); return ok;
}
/* everything that has a size of its own: maps, buffers. The sizes are known by now */
static BOOL maps(void)
{
    root = (reserved + total - 1) / 2; bytes = total / 8 + 1; tables8(); npages = need = (total - reserved + (W - 1) * 32 - 1) / ((W - 1) * 32); roll = root;
    used = mem(bytes); hdr = mem(bytes); seen = mem(bytes); orphan = mem(bytes); unread = mem(bytes); mapfree = mem(bytes); mapknown = mem(bytes); dead = mem(bytes); keep = mem(bytes); page = mem((need + 25) * 4);
    place_ = rooms = mem(ROOMS << bsh);
    for (nlines = 0; nlines < LINES && nlines * LINE < total && (nlines < 8 || AvailMem(memtype) / 4 > (ULONG)nlines * LINE * W); nlines++) { if (!(line[nlines].data = AllocMem(LINE << bsh, memtype))) break; line[nlines].at = ~0; }
    if (nlines < 2) nomem = TRUE; chunkat = CHUNK; mayget = AvailMem(MEMF_ANY) / 8 / CHUNK; return !nomem;
}
static void unmaps(void)
{
    int i; freekept(); for (i = 0; i < LINES; i++) if (line[i].data) FreeMem(line[i].data, LINE << bsh);
    FreeVec(used); FreeVec(hdr); FreeVec(seen); FreeVec(orphan); FreeVec(unread); FreeVec(mapfree); FreeVec(mapknown); FreeVec(dead); FreeVec(keep); FreeVec(page); FreeVec(obj); FreeVec(rooms);
}
static void title(const char *name) { printf("%s%s DOS\\%lu, %lu blocks", name, io ? "" : ":", kind, total); printf(bsh > 9 ? " of %lu bytes\n" : "\n", BS); }
/* the maps, 9 bits for each block, and what else is needed for each: looked at before anything is taken or changed */
static BOOL enough(ULONG each)
{
    ULONG need = (total >> 13) * 9 + (total >> 10) * each + 64, have = AvailMem(MEMF_ANY) >> 10;
    if (have >= need) return TRUE;
    printf("Not enough memory for %lu blocks: at least %lu KB are needed, %lu KB are free. Nothing was changed.\n", total, need, have); return FALSE;
}
#ifndef PART
static BOOL guess(void)         /* no boot block: what kind is it? */
{
    ULONG k, n8 = 0, n2 = 0, n33 = 0, all = 0; LONG votes = 0; BLOCK(b);
    for (k = reserved; k < total && k < 20000 && !stop(); k++) { if (!get(k, b) || sum(b)) continue; if (b[0] == T_DATA && inside(b[1])) n8++; if (core(k, b)) { n2++; if ((LONG)b[SEC] == IS_FILE && b[SIZE]) all++; } if (b[0] == T_CACHE && b[1] == k) n33++; }
    if (!n2) return FALSE;
    for (k = reserved; k < total && k < 20000 && !stop(); k++) {        /* names with accents: in which chain are they? */
        BLOCK(p); ULONG plain, accent; if (!get(k, b) || sum(b) || !core(k, b) || !nameok(BNAME(b)) || !inside(b[PARENT]) || !get(b[PARENT], p) || p[TYPE] != T_HEAD) continue;
        intl = FALSE; plain = hash(BNAME(b)); intl = TRUE; accent = hash(BNAME(b)); if (plain != accent) { if (p[TABLE + plain] == k) votes--; if (p[TABLE + accent] == k) votes++; }
    }
    kind = (n33 ? 4 : votes > 0 ? 2 : 0) + (n8 ? 0 : all ? 1 : 0); return TRUE;
}

#include "gui.c"

static int work(void)
{
    LONG a[10] = { 0 }; struct RDArgs *r; int rc = 20, i; char *name; BPTR undo = 0; ULONG before, *b; int turn;
    if (!(r = ReadArgs("DRIVE/A,REPAIR/S,UNDO/K,NOUNDO/S,RESTORE/K,COPY/K,DELETED/S,DATA/S,TYPE/K,BLOCKSIZE/K/N", a, 0))) { PrintFault(IoErr(), "DiskRepair"); return 20; }
    name = (char *)a[0]; deleted = a[6]; alldata = a[7];
    if (a[1] && !a[2] && !a[3]) { printf("REPAIR needs UNDO=file, on another disk, so that it can be taken back; or NOUNDO\n"); goto out; }
    if (a[2] && a[1]) {
        BPTR l; struct MsgPort *p = 0; struct DevProc *v;      /* looked at before: nothing is written to a damaged disk, not even an empty file */
        if (name[strlen(name) - 1] == ':' && (v = GetDeviceProc(name, 0))) { p = v->dvp_Port; FreeDeviceProc(v); }
        if (p && (v = GetDeviceProc((char *)a[2], 0))) { BOOL same = v->dvp_Port == p; FreeDeviceProc(v); if (same) { printf("The undo file must be on another disk\n"); goto out; } }
        if ((l = Lock((char *)a[2], ACCESS_READ))) { UnLock(l); printf("%s is there already\n", (char *)a[2]); goto out; }
        if (!(undo = Open((char *)a[2], MODE_NEWFILE))) { printf("%s: error %ld\n", (char *)a[2], (long)IoErr()); goto out; }
        if (p && ((struct FileHandle *)BADDR(undo))->fh_Type == p) { Close(undo); undo = 0; DeleteFile((char *)a[2]); printf("The undo file must be on another disk\n"); goto out; }
    }
    if (!(name[strlen(name) - 1] == ':' ? opendrive(name) : openimage(name))) goto out;
    if (!blocksize(name, a[9] ? *(ULONG *)a[9] : 0, a[8] ? *(char *)a[8] & 0xdf : 0)) goto out;
    if (total < 16) { printf("too small\n"); goto out; }
    if (!enough(0)) goto out; if ((a[1] || a[4]) && locked()) { rc = 10; goto out; }
    if (!maps()) goto done; b = enter();
    if (a[4]) { rc = restore((char *)a[4]); goto done; }
    disk(2, b); before = bsh > 9 ? 0 : b[0]; disk(0, b);
    if (b[0] == MARK || before == MARK) { printf("This disk is in the middle of being defragmented. Nothing is lost: \"DiskDefrag %s START\" goes on with it\n", name); rc = 10; goto done; }
    { UBYTE t = a[8] ? *(char *)a[8] & 0xdf : 0; if (a[8] && t != 'P' && t != 'S' && (*(char *)a[8] < '0' || *(char *)a[8] > '5')) { printf("TYPE is 0 to 5 for DOS\\0 to DOS\\5, or PFS, or SFS\n"); goto done; }
      other = bsh > 9 || a[8] && t != 'P' && t != 'S' ? 0 : others(b, t); if (!other && !a[8] && (b[0] & ~7) != 0x444f5300 && !guess() && ptraces()) other = &pfs; }
    if (!other && rootless) { printf("%s: its root block is gone, and only that says how large the blocks are. Say it: BLOCKSIZE=512 for most disks, else 1024, 2048 ...\n", name); goto done; }
    if (other) {
        if (other == &pfs && envblock > 1 && !(get(2, b) && sane(b))) { printf("PFS with blocks larger than 512 bytes: not yet\n"); rc = 10; goto done; }
        if (other == &sfs && b[0] == 0x53465302) { printf("SFS\\2: only SFS\\0\n"); rc = 10; goto done; }
        printf("%s%s %s, %lu blocks\n", name, io ? "" : ":", other->what, total);
    } else {
        if (a[8]) kind = *(char *)a[8] - '0';
        else if ((b[0] & ~7) == 0x444f5300) kind = b[0] & 7;
        else if (!guess()) { printf("This is no disk with OFS, FFS, PFS3 or SFS, or nothing is left of it\n"); rc = 10; goto done; }
        if (kind > 5) { printf("DOS\\%lu: only DOS\\0 to DOS\\5\n", kind); rc = 10; goto done; }
        fast = kind & 1; intl = kind >= 2; cached = kind >= 4;
        if (get(root, b)) { doubt = b[VALID] != ~0UL; if (b[TYPE] == T_HEAD && b[SEC] == IS_ROOT) findpages(TRUE); }
        title(name);
    }
#define TURNS 20
    for (turn = 0; turn < TURNS && !stop(); turn++) { before = faults; if (other) other->run(); else run(); if (faults == before) break; }
    if (stopped) { printf("Stopped. The disk was not changed.\n"); rc = 10; goto done; }
    if (nomem) goto done;
    { ULONG n = other ? nnd : nobj; for (before = 0, i = 0; i < (int)n; i++) if ((other ? nd[i].type : obj[i].type) == IS_FILE) before++;
      if (n) printf("%lu files, %lu other entries. ", before, n - 1 - before); }
    if (!faults && !full) { printf(nunread ? "In order but for %lu blocks that cannot be read.\n" : "The disk is in order.\n", nunread); rc = nunread ? 5 : 0; }
    else if (full || turn == TURNS) { printf("%lu faults. It cannot be repaired. The disk was not changed.\n", faults); rc = 10; }
    else if (!a[1]) { printf("%lu faults, they can be repaired. Nothing was changed.\n", faults); rc = 5; }
    else { printf("%lu faults.\n", faults); rc = writeout(undo, a[3] != 0) ? 0 : 10; if (!rc) printf("The disk is repaired and in order.\n"); }
    if (a[5]) { int c = other ? copyothers((char *)a[5]) : copyall((char *)a[5]); if (c > rc) rc = c; }
done:
    if (nomem) { printf("Not enough memory. The disk was not changed.\n"); rc = 20; }
out:
    if (undo) { Close(undo); if (rc >= 10 || !faults) { struct Undo u; BPTR f = Open((char *)a[2], MODE_OLDFILE); BOOL empty = f && Read(f, &u, sizeof(u)) != sizeof(u); if (f) Close(f); if (empty) DeleteFile((char *)a[2]); } }
    if (image) Close(image);
    if (io) { io->io_Command = TD_MOTOR; io->io_Length = 0; DoIO((struct IORequest *)io); CloseDevice((struct IORequest *)io); DeleteIORequest((struct IORequest *)io); }
    if (port) DeleteMsgPort(port);
    letgo();
    for (i = 0; i < 1024; i++) while (ov[i]) { struct Ov *o = ov[i]; ov[i] = o->next; FreeVec(o); }
    unmaps(); others_free();
    FreeArgs(r); return rc;
}
#endif
