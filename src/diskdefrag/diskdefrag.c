/* SPDX-License-Identifier: MPL-2.0 */
/* DiskDefrag - puts the files of a disk in one piece: OFS and FFS (DOS\0 to DOS\5) here, PFS3 and SFS in others.c; docs/diskdefrag.md.
 *
 * Every block has an id: the place where it shall be. want[id] is where it is now, goal[] the other way round, hold[id] the id of the block that points to it.
 * The disk is changed in steps. A step moves blocks to places that are free, so what is there stays as it is; the blocks in use that change with it (pointers, the map) are written to free
 * blocks too, with a list of them: the journal. Then the boot block gets a mark that leads to the journal: from here on the step counts. Then the journal is carried out and the boot block put back.
 * A power failure before the mark: nothing has happened. After it: no file system touches the disk, and finish() can be done as often as necessary.
 */
#define PART
#include "../diskrepair/diskrepair.c"

const char version[] = "$VER: DiskDefrag 0.2 (26.12.2026)";
#define BEGIN (show == &alone ? "START" : "\"Defragment...\"")
#define MARK 0x4f4b4446         /* OKDF, in the boot block */
#define JOURNAL 0x4f4b444a      /* OKDJ: 1 checksum, 2 next, 3 pairs, 4 blocks on the disk; from 6 on pairs: where to, where from; or ADOPT, header */
#define ADOPT 0xffffffffUL      /* everything in the header gets its number as owner */
#define PAIRS 61
enum { HEAD = 1, LIST, DATA, CACHE, MAP, MAPEXT };
#define ID(x) ((x) & 0xfffffff)         /* 128 GB; with 24 bits it would go wrong from 8 GB on */
#define KIND(x) ((x) >> 28)
#define LARGEST 0xffffffeUL             /* blocks: ID(~0) is the root */

static ULONG *want, *goal, *hold, span, last, blocks, badplace, most; static BOOL broken, failed;
static UBYTE *buf; static ULONG nbuf, markat;  /* markat: the block with the mark, 0 or for PFS3 2 */
#ifdef TEST
static BPTR logfile; static ULONG scatter, badblock;
static void note(ULONG at, ULONG n, void *p) { ULONG h[2]; if (!logfile) return; h[0] = at; h[1] = n; Write(logfile, h, 8); if (n) Write(logfile, p, n * 512); }
#else
#define note(at, n, p)
#endif

/* ---- the disk ---- */
static BOOL store(ULONG at, ULONG n, void *p)
{
    int i; ULONG k;
#ifdef TEST
    if (badblock && at <= badblock && at + n > badblock) return FALSE;
#endif
    note(at, n, p);
    for (i = 0; i < nlines; i++) if (line[i].at != ~0UL && line[i].at < at + n && line[i].at + LINE > at)
        for (k = 0; k < n; k++) if (at + k >= line[i].at && at + k < line[i].at + LINE) CopyMem((UBYTE *)p + k * 512, line[i].data + (at + k - line[i].at) * 512, 512);
    return raw(TRUE, at, n, p);
}
static BOOL command(UWORD c) { if (c == CMD_UPDATE) note(0, 0, 0); if (!io) return TRUE; io->io_Command = c; io->io_Flags = 0; return !DoIO((struct IORequest *)io); }
static BOOL direct(ULONG k, ULONG *b) { if (!raw(FALSE, k, 1, buf)) return FALSE; CopyMem(buf, b, 512); return TRUE; }     /* from the disk itself */

/* ---- carrying a journal out ---- */
/* the changed blocks, sorted, to the disk; neighbours together. With check they are compared instead. A floppy drive reads a track before it writes a part of it: when the whole disk is in memory it gets
 * whole tracks, the rest as it is */
#define TRACK 11
static BOOL small;
static BOOL track(const ULONG *key, ULONG n)    /* only what is in key[]: other blocks in memory may be of a step that does not count yet */
{
    ULONG t = *key / TRACK * TRACK, j; Block b;
    for (j = 0; j < TRACK; j++) { if (n && *key == t + j) { CopyMem(changed(*key++)->data, buf + j * 512, 512); n--; } else { if (!disk(t + j, b)) return FALSE; CopyMem(b, buf + j * 512, 512); } }
    return store(t, TRACK, buf);
}
static BOOL blocksout(const ULONG *key, ULONG n, BOOL check)
{
    ULONG i, r, j;
    for (i = 0; i < n; i += r) {
        if (!check && small) {
            for (r = 1; i + r < n && key[i + r] / TRACK == key[i] / TRACK; r++);
            if (track(key + i, r)) continue;
        }
        for (r = 1; i + r < n && r < nbuf && key[i + r] == key[i] + r; r++);
        if (check) { if (raw(FALSE, key[i], r, buf)) for (j = 0; j < r; j++) if (memcmp(buf + j * 512, changed(key[i + j])->data, 512)) { badplace = key[i + j]; return FALSE; } else; else { for (j = 0; j < r; j++) if (!raw(FALSE, key[i + j], 1, buf)) break; badplace = key[i + (j < r ? j : 0)]; return FALSE; } }
        else { for (j = 0; j < r; j++) CopyMem(changed(key[i + j])->data, buf + j * 512, 512); if (!store(key[i], r, buf)) { for (j = 0; j < r; j++) { CopyMem(changed(key[i + j])->data, buf, 512); if (!store(key[i + j], 1, buf)) { badplace = key[i + j]; return FALSE; } } } }
    }
    return TRUE;
}
static void forget(void) { int i; for (i = 0; i < 1024; i++) while (ov[i]) { struct Ov *o = ov[i]; ov[i] = o->next; FreeVec(o); } nov = 0; }
/* what is in memory, to its places, in the order of the disk */
static BOOL flush(void)
{
    ULONG *key, n = 0, i; struct Ov *o; BOOL ok = TRUE;
    if (!nov) return TRUE;
    if (nomem || !(key = AllocVec(nov * 4, MEMF_ANY))) return FALSE;
    for (i = 0; i < 1024; i++) for (o = ov[i]; o; o = o->next) key[n++] = o->block;
    sort(key, n); ok = blocksout(key, n, FALSE) && command(CMD_UPDATE); command(CMD_CLEAR);
    ok = ok && blocksout(key, n, TRUE); FreeVec(key); forget(); return ok;
}
static BOOL own(ULONG k, ULONG *b, int i, ULONG v) { if (b[i] == v) return TRUE; if (nov >= most && !flush()) return FALSE; b[i] = v; put(k, b, SUM); return !nomem; }
static BOOL adopt(ULONG k)
{
    Block h, b; ULONG q, n = 0, i;
    if (!get(k, h)) return FALSE;
    if ((LONG)h[SEC] == IS_FILE) for (;;) {
        if (!fast) for (i = 0; i < h[NUM] && i < TAB; i++) { q = h[TABLE + TAB - 1 - i]; if (!inside(q) || !get(q, b) || !own(q, b, 1, k)) return FALSE; }
        if (!(q = h[EXT])) return TRUE;
        if (!inside(q) || !get(q, h) || !own(q, h, PARENT, k) || ++n > total) return FALSE;
    }
    if (cached) for (q = h[EXT]; q; q = b[4]) if (!inside(q) || !get(q, b) || !own(q, b, 2, k) || ++n > total) return FALSE;
    for (i = 0; i < TAB; i++) for (q = h[TABLE + i]; q; q = b[CHAIN]) if (!inside(q) || !get(q, b) || !own(q, b, PARENT, k) || ++n > total) return FALSE;
    return TRUE;
}
static BOOL finish(ULONG first)
{
    int pass; Block x, b, c; ULONG j, i, n, bootfrom = 0;
    for (pass = 0; pass < 3; pass += 2) {       /* the blocks, then the owners */
        for (j = first, n = 0; j; j = x[2]) {
            if (!inside(j) || !direct(j, x) || x[0] != JOURNAL || sum(x) || x[4] != total || x[3] > PAIRS || ++n > total) { printf("The journal in block %lu cannot be read\n", j); return FALSE; }
            for (i = 0; i < x[3]; i++) {
                ULONG to = x[6 + 2 * i], from = x[7 + 2 * i];
                if (to == ADOPT) { if (pass && !adopt(from)) { printf("block %lu: its blocks cannot be read or written\n", from); return FALSE; } continue; }
                if (!to) { bootfrom = from; if (!pass && direct(from, b)) { kind = b[0] & 7; fast = kind & 1; intl = kind >= 2; cached = kind >= 4; } continue; }
                if (pass) continue;
                if (!direct(from, b)) { printf("block %lu of the journal cannot be read\n", from); return FALSE; }
                if (nov >= most && !flush()) goto fail;
                put(to, b, -1);
            }
        }
    }
    if (!flush()) goto fail;                    /* all of it in one go over the disk, if the memory was enough */
    if (!bootfrom || !direct(bootfrom, b)) return FALSE;
    CopyMem(b, buf, 512); if (!store(markat, 1, buf) || !command(CMD_UPDATE)) { printf("The boot block cannot be written\n"); return FALSE; }
    command(CMD_CLEAR); return direct(markat, c) && !memcmp(b, c, 512);
fail:
    printf("block %lu cannot be written\n", badplace); forget(); return FALSE;
}

/* ---- one step ---- */
#define MOST 2048               /* blocks in it */
static struct { ULONG from, to; } mv[MOST]; static ULONG nmv, ops[MOST], nops, tail, hint;
static ULONG pos(ULONG o) { o += root + 1; return o < total ? o : o - total + reserved; }       /* the order on the disk: from the root to the end, then from the beginning to the root */
static BOOL isfree(ULONG k) { return !BIT(used, k) && !BIT(seen, k) && !BIT(unread, k); }
static ULONG now(ULONG k) { ULONG i; for (i = 0; i < nmv; i++) if (mv[i].from == k) return mv[i].to; return k; }
static BOOL point(ULONG *b, int i, ULONG k, ULONG n) { if (b[i] != k) return FALSE; b[i] = n; return TRUE; }
static BOOL inmap(ULONG *b, int first, int end, ULONG k, ULONG n) { for (; first < end; first++) if (point(b, first, k, n)) return TRUE; return FALSE; }
static ULONG *touch(ULONG k) { struct Ov *o = changed(k); if (!o) { Block b; if (!get(k, b)) return 0; put(k, b, -1); if (!(o = changed(k))) return 0; } return o->data; }

static BOOL move(ULONG k, ULONG n)      /* afterwards the disk, as get() shows it, is right again but for the owners */
{
    Block b, h, c; ULONG id = goal[k], t = KIND(hold[id]), hk = ID(hold[id]) == ID(~0) ? root : want[ID(hold[id])], q, i, p;
    if (nmv == most || !get(k, b) || !get(hk, h)) return FALSE;
    switch (t) {
    case DATA:
        for (i = 0; i < TAB && h[TABLE + TAB - 1 - i] != k; i++);
        if (i == TAB) return FALSE;
        h[TABLE + TAB - 1 - i] = n; if (h[TYPE] == T_HEAD && h[FIRST] == k) h[FIRST] = n;
        put(hk, h, SUM);
        if (!fast) {                    /* the one before it points here */
            if (i) q = h[TABLE + TAB - i]; else if (h[TYPE] == T_LIST) { p = want[ID(hold[goal[hk]])]; if (!get(p, c)) return FALSE; q = c[TABLE]; } else q = 0;
            if (q) { if (!inside(q) || !get(q, c) || !point(c, 4, k, n)) return FALSE; put(q, c, SUM); }
        }
        put(n, b, -1); break;
    case LIST:
        if (!point(h, EXT, k, n)) return FALSE;
        put(hk, h, SUM); b[OWN] = n; put(n, b, SUM); break;
    case CACHE:
        if (!point(h, h[TYPE] == T_CACHE ? 4 : EXT, k, n)) return FALSE;
        put(hk, h, SUM); b[OWN] = n; put(n, b, SUM); break;
    case MAP:
        if (!(hk == root ? inmap(h, PAGES, PAGES + 25, k, n) : inmap(h, 0, W - 1, k, n))) return FALSE;
        put(hk, h, hk == root ? SUM : -1); put(n, b, -1);
        for (i = 0; i < npages; i++) if (page[i] == k) page[i] = n;
        break;
    case MAPEXT:
        if (!point(h, hk == root ? PAGEX : W - 1, k, n)) return FALSE;
        put(hk, h, hk == root ? SUM : -1); put(n, b, -1); break;
    case HEAD:
        p = now(b[PARENT]);
        if (!point(h, CHAIN, k, n) && !(hk == p && inmap(h, TABLE, TABLE + TAB, k, n))) return FALSE;
        put(hk, h, SUM);
        if (cached) {
            BOOL found = FALSE; if (!get(p, h)) return FALSE;
            for (q = h[EXT]; q && !found; q = h[4]) {
                UBYTE *r = (UBYTE *)h + 24; if (!inside(q) || !get(q, h)) return FALSE;
                for (i = 0; i < h[3] && r < (UBYTE *)h + 486; i++) { if (*(ULONG *)r == k) { *(ULONG *)r = n; put(q, h, SUM); found = TRUE; break; } r += (25 + r[23] + r[24 + r[23]] + 1) & ~1; }
            }
            if (!found) return FALSE;
        }
        b[OWN] = n;
        if ((LONG)b[SEC] == IS_LFILE || (LONG)b[SEC] == IS_LDIR) {      /* the chain of links to one file: who points here? */
            for (q = b[REAL], i = 0; i < 65536; i++) { if (!inside(q) || !get(q, h)) return FALSE; if (point(h, LINKS, k, n)) { put(q, h, SUM); break; } q = h[LINKS]; }
        }
        else if ((LONG)b[SEC] != IS_SOFT) {
            for (q = b[LINKS], i = 0; q && i < 65536; i++) { if (!inside(q) || !get(q, h) || h[REAL] != k) return FALSE; h[REAL] = n; put(q, h, SUM); q = h[LINKS]; }
            for (i = (LONG)b[SEC] == IS_FILE ? TABLE + TAB : TABLE; i < TABLE + TAB && !b[i]; i++);
            if (b[EXT] || i < TABLE + TAB || !fast && b[NUM]) ops[nops++] = n;
        }
        put(n, b, SUM); break;
    default: return FALSE;
    }
    mv[nmv].from = k; mv[nmv++].to = n; want[id] = n; goal[n] = id; goal[k] = 0; SET(seen, n); SET(dead, k);
    return TRUE;
}
static void back(void)          /* as if the step had not been thought of */
{
    while (nmv) { ULONG id; nmv--; id = goal[mv[nmv].to]; want[id] = mv[nmv].from; goal[mv[nmv].from] = id; goal[mv[nmv].to] = 0; CLR(dead, mv[nmv].from); }
    nops = 0; forget(); findpages(FALSE);
}
/* free places, from the end; where it stopped the next step goes on, and once in each step it may begin again */
static BOOL again;
static ULONG temp(ULONG low) { for (;;) { while (tail > low) { ULONG k = pos(--tail); if (isfree(k)) { SET(seen, k); hint = tail; return k; } } if (again) return 0; again = TRUE; tail = span; } }
static ULONG anywhere(void) { ULONG k = temp(0), o; if (k) return k; for (o = span; o-- > 0;) if (isfree(k = pos(o))) { SET(seen, k); return k; } return 0; }

/* 1 done, 0 does not fit, -1 a block cannot be written: badplace, -2 something is wrong */
static int step(ULONG p, ULONG w)
{
    ULONG o, i, n, id, x, g, t, nold = 0, nnew = 0, nj, first, *key; Block b; struct Ov *v; int res = -2;
    nmv = nops = 0; memset(seen, 0, bytes); again = !hint; tail = hint;
    for (o = p; o < p + w && o < last && nmv < most; o++) { id = pos(o); if (want[id] && want[id] != id && isfree(id) && !move(want[id], id)) goto wrong; }
    for (o = p; o < p + 2 * w && o < last && nmv < most; o++) {
        id = pos(o); if (!goal[id] || goal[id] == id || BIT(seen, id)) continue;
        x = goal[id]; g = isfree(x) ? x : temp(p + 2 * w);
        if (!g) { if (o >= p + w || nmv) break; back(); return 0; }
        if (!move(id, g)) goto wrong;
    }
    for (i = 0; i < 2 * nmv; i++) {     /* the map */
        ULONG k = (i & 1 ? mv[i / 2].to : mv[i / 2].from) - reserved, *m = touch(page[k / ((W - 1) * 32)]); if (!m) goto wrong;
        k %= (W - 1) * 32; if (i & 1) m[1 + (k >> 5)] &= ~(1UL << (k & 31)); else m[1 + (k >> 5)] |= 1UL << (k & 31);
    }
    for (i = 0; i < npages; i++) if ((v = changed(page[i]))) { v->data[0] = 0; v->data[0] = -sum(v->data); }
    if (nomem) { back(); nomem = FALSE; return 0; }
    /* which blocks are new, which were in use? Those that have moved away do not count */
    if (!(key = AllocVec((2 * nov + nov / PAIRS + nops / PAIRS + 8) * 4, MEMF_ANY))) { back(); return 0; }
    for (i = 0; i < 1024; i++) for (v = ov[i]; v; v = v->next) if (!BIT(dead, v->block)) { if (BIT(used, v->block)) nold++; else key[nnew++] = v->block; }
    if (nnew != nmv) { FreeVec(key); goto wrong; }
    {   /* the journal: first its lists, then the blocks */
        ULONG *old = key + nnew, m = nold + 1 + nops, c = 0, next = 0; n = (m + PAIRS - 1) / PAIRS;
        ULONG *all = AllocVec((m + 1) * 8, MEMF_ANY), *at = all; if (!all) { FreeVec(key); back(); return 0; }
        for (i = 0; i < 1024; i++) for (v = ov[i]; v; v = v->next) if (!BIT(dead, v->block) && BIT(used, v->block)) old[c++] = v->block;
        sort(old, nold); nj = nnew;
        for (i = 0; i < nold; i++) { *at++ = old[i]; *at++ = 0; }
        for (i = 0; i < nops; i++) { *at++ = ADOPT; *at++ = ops[i]; }
        *at++ = 0; *at++ = 0;
        for (i = 0; i < m; i++) {
            Block d; if (all[2 * i] == ADOPT) continue;
            if (!(t = anywhere())) { FreeVec(all); FreeVec(key); back(); return 0; }
            if (all[2 * i]) { if (!get(all[2 * i], d)) { FreeVec(all); FreeVec(key); goto wrong; } } else if (!disk(0, d)) { FreeVec(all); FreeVec(key); goto wrong; }
            put(t, d, -1); all[2 * i + 1] = t; key[nj++] = t;           /* old[] is no longer needed: nj never overtakes i */
        }
        while (n) {
            n--; if (!(t = anywhere())) { FreeVec(all); FreeVec(key); back(); return 0; }
            memset(b, 0, 512); b[0] = JOURNAL; b[2] = next; b[3] = m - n * PAIRS < PAIRS ? m - n * PAIRS : PAIRS; b[4] = total; CopyMem(all + n * PAIRS * 2, b + 6, b[3] * 8); put(t, b, 1); key[nj++] = t; next = t;
        }
        first = next; FreeVec(all);
    }
    if (nomem) { FreeVec(key); back(); nomem = FALSE; return 0; }
    sort(key, nj);
    if (!blocksout(key, nj, FALSE) || !command(CMD_UPDATE)) res = -1;
    else { command(CMD_CLEAR); res = blocksout(key, nj, TRUE) ? 1 : -1; }
    FreeVec(key);
    if (res < 0) { back(); return res; }
    /* from here on it counts */
    memset(b, 0, 512); b[0] = MARK; b[1] = first; b[2] = ~first; b[3] = total;
    strcpy((char *)&b[4], "This disk is being defragmented. Do not format it: nothing is lost. DiskDefrag DRIVE: START goes on.");
    forget(); CopyMem(b, buf, 512);
    if (!store(0, 1, buf) || !command(CMD_UPDATE) || !finish(first)) { failed = TRUE; return -2; }
    for (i = 0; i < nmv; i++) { CLR(used, mv[i].from); CLR(dead, mv[i].from); SET(used, mv[i].to); }
    return 1;
wrong:
    back(); if (nomem) { nomem = FALSE; return 0; } broken = TRUE; return -2;
}

/* ---- where everything shall be ---- */
/* holder: the id of the block that points to it, ~0 the root */
static ULONG at, files, broke, pieces;
static void settle(ULONG k, ULONG id, ULONG t, ULONG holder) { if (!id || goal[k]) { broken = TRUE; return; } want[id] = k; goal[k] = id; hold[id] = t << 28 | ID(holder); blocks++; }
static ULONG spot(void)         /* the next place */
{
#ifdef TEST
    if (scatter) { static ULONG s; ULONG o, id; if (!s) s = scatter; do { s = s * 1103515245 + 12345; o = s >> 12; if (span > 1UL << 20) { s = s * 1103515245 + 12345; o = o << 12 ^ s >> 12; } o %= span; id = pos(o); } while (want[id]); if (o >= last) last = o + 1; want[id] = 1; return id; }
#endif
    while (at < span && BIT(unread, pos(at))) at++;
    if (at >= span) return 0;
    last = at + 1; return pos(at++);
}
static void place(ULONG k, ULONG t, ULONG holder) { settle(k, spot(), t, holder); }
static ULONG after;             /* the block that would go on in one piece */
static void contents(ULONG k)
{
    Block b; ULONG from = goal[k], x = 0, i, n = 0; get(k, b); after = 0; files++;
    for (;;) {
        for (i = 0; i < b[NUM]; i++) { ULONG q = b[TABLE + TAB - 1 - i]; if (q != after && !(after && x && q == x + 1 && x == after)) n++; after = q + 1; place(q, DATA, from); }
        if (!(x = b[EXT]) || broken) break;
        place(x, LIST, from); from = goal[x]; if (!get(x, b)) { broken = TRUE; break; }
    }
    if (n > 1) broke++;
    pieces += n;
}
#ifndef FEW
#define FEW 16
#endif
static ULONG few(ULONG j) { Block b; if (obj[j].type != IS_FILE) return 0; get(obj[j].key, b); return b[EXT] || b[NUM] > FEW ? 0 : b[NUM]; }
static void plan(void)
{
    ULONG i, j, c, k, n = 0; Block b;
    memset(want, 0, total * 4); memset(goal, 0, total * 4); at = last = blocks = files = broke = pieces = 0;
    findpages(FALSE);
    get(root, b); k = b[PAGEX]; j = ~0UL;
    for (i = 0; i < 25 && i < npages; i++) place(page[i], MAP, ~0UL);
    for (i = 25; i < npages; i += W - 1) { place(k, MAPEXT, j); j = goal[k]; for (c = i; c < i + W - 1 && c < npages; c++) place(page[c], MAP, j); get(k, b); k = b[W - 1]; }
    for (i = 0, c = 1; i < nobj && !broken && !stop(); i++) {
        ULONG me = obj[i].key == root ? ~0UL : goal[obj[i].key], chain = 0, prev = 0, from;
        if (obj[i].type != IS_DIR && obj[i].type != IS_ROOT) continue;
        if (cached) { get(obj[i].key, b); for (k = b[EXT], j = me; k && !broken; k = b[4]) { place(k, CACHE, j); j = goal[k]; get(k, b); } }
        for (from = c; c < nobj && obj[c].parent == obj[i].key; c++);
        if (c > from) {         /* a file of a few blocks follows its header, larger ones come behind all headers. Chains are kept in ascending order, also where the drawer goes over the end of the disk */
            ULONG *id = AllocVec((c - from) * 4, MEMF_ANY), size = c - from; BOOL near_ = TRUE; if (!id) { nomem = TRUE; return; }
            for (j = from; j < c; j++) size += few(j);
            if (pos(at) > root && root + 1 + at + size > total) near_ = FALSE;
#ifdef TEST
            if (scatter) near_ = FALSE;
#endif
            if (!near_) { for (j = 0; j < c - from; j++) id[j] = spot(); sort(id, c - from); }
            for (j = from; j < c && !broken; j++) { k = obj[j].key; settle(k, near_ ? spot() : id[j - from], HEAD, k == chain ? prev : me); prev = goal[k]; get(k, b); chain = b[CHAIN]; if (near_ && few(j)) contents(k); }
            FreeVec(id);
            for (j = from; j < c && !broken; j++) if (obj[j].type == IS_FILE && !(near_ && few(j))) contents(obj[j].key);
        }
    }
    for (k = reserved; k < total; k++) if (BIT(used, k)) n++;
    if (n != blocks + 1 || c != nobj) broken = TRUE;     /* the root has no place of its own */
}
static ULONG *freepieces(void) { static ULONG r[2]; ULONG k, n = 0; r[0] = r[1] = 0; for (k = reserved; k <= total; k++) if (k < total && !BIT(used, k)) n++; else { if (n) { r[0]++; if (n > r[1]) r[1] = n; } n = 0; } return r; }
static void state(void) { ULONG *f = freepieces(); printf("%lu files, %lu of them in several pieces, %lu pieces in all. Free space: %lu pieces, the largest %lu KB\n", files, broke, pieces, f[0], f[1] / 2); }

#include "others.c"

static void check(void)         /* DiskRepair's look at the whole disk: anything that is not right is in faults */
{
    int i; Block b;
    for (i = 0; i < nlines; i++) line[i].at = ~0;
    memset(dead, 0, bytes); memset(mapfree, 0, bytes); memset(mapknown, 0, bytes);
    small = total <= (ULONG)nlines * LINE && total % TRACK == 0 && nbuf >= TRACK;
    if (small) for (i = 0; i * LINE < (int)total; i++) disk(i * LINE, b);      /* a floppy: in its own order, that is faster */
    if (get(root, b)) { doubt = b[VALID] != ~0UL; findpages(TRUE); }
    run();
}

static ULONG inuse(void)        /* locks and open files know their headers by number: nothing of that may be left */
{
    struct DosList *dl; Block r; ULONG n = 0; BPTR l; get(root, r);
    dl = LockDosList(LDF_VOLUMES | LDF_READ);
    while ((dl = NextDosEntry(dl, LDF_VOLUMES))) {
        UBYTE *s = BADDR(dl->dol_Name); if (!equal(s, BNAME(r)) || memcmp(&dl->dol_misc.dol_volume.dol_VolumeDate, &r[121], 12)) continue;
        if (dl->dol_Task) { printf("another drive has this disk, too\n"); n++; continue; }
        for (l = dl->dol_misc.dol_volume.dol_LockList; l; l = ((struct FileLock *)BADDR(l))->fl_Link) { ULONG k = ((struct FileLock *)BADDR(l))->fl_Key; if (k != root && n++ < 10) printf("in use: %s\n", inside(k) ? path(k) : "?"); }
    }
    UnLockDosList(LDF_VOLUMES | LDF_READ); return n;
}

static BOOL memory(void) { most = AvailMem(MEMF_ANY) / 4 / sizeof(struct Ov); if (most > MOST) most = MOST; if (most < 16) nomem = TRUE; return !nomem; }   /* how many blocks may be changed at once */
#include "../diskrepair/gui.c"

static int work(void)
{
    LONG a[6] = { 0 }; struct RDArgs *r; int rc = 20, i, turn, s; char *name; Block b; ULONG p, w, steps = 0; BOOL marked_, checked = FALSE;
    if (!(r = ReadArgs(
#ifdef TEST
        "DRIVE/A,START/S,LOG/K,SCATTER/K/N,BAD/K/N", a, 0))) {
#else
        "DRIVE/A,START/S", a, 0))) {
#endif
        PrintFault(IoErr(), "DiskDefrag"); return 20; }
    name = (char *)a[0];
#ifdef TEST
    if (a[2]) logfile = Open((char *)a[2], MODE_NEWFILE); if (a[3]) scatter = *(LONG *)a[3]; if (a[4]) badblock = *(LONG *)a[4];
#endif
    if (!(name[strlen(name) - 1] == ':' ? opendrive(name) : openimage(name))) goto out;
    if (total < 16 || !reserved) { printf("too small\n"); goto out; }
    if (total > LARGEST) { printf("%s is larger than 128 GB: not yet\n", name); goto out; }
    if (!enough(0)) goto out; if (a[1] && locked()) { rc = 10; goto out; }
    root = (reserved + total - 1) / 2; bytes = total / 8 + 1; tables8(); npages = (total - reserved + (W - 1) * 32 - 1) / ((W - 1) * 32); roll = root; span = total - reserved - 1;
    used = mem(bytes); hdr = mem(bytes); seen = mem(bytes); orphan = mem(bytes); unread = mem(bytes); mapfree = mem(bytes); mapknown = mem(bytes); dead = mem(bytes); keep = mem(bytes); page = mem(npages * 4);
    for (nbuf = 64; nbuf > 4 && !(buf = AllocMem(nbuf * 512, memtype)); nbuf /= 2);
    for (nlines = 0; nlines < LINES && nlines * LINE < (LONG)total && (nlines < 8 || AvailMem(memtype) / 4 > (ULONG)nlines * LINE * 128); nlines++) { if (!(line[nlines].data = AllocMem(LINE * 512, memtype))) break; line[nlines].at = ~0; }
    if (nomem || nlines < 2 || !buf) { nomem = TRUE; goto done; }
    if (!memory()) goto done;
    if (!disk(0, b)) { printf("The boot block cannot be read\n"); rc = 10; goto done; }
    if (b[0] != MARK) { Block c; if (disk(2, c) && c[0] == MARK && c[2] == ~c[1] && c[3] == total) { CopyMem(c, b, 512); markat = 2; } }
    marked_ = b[0] == MARK;
    if (marked_) {
        if (b[2] != ~b[1] || b[3] != total) { printf("The mark in the boot block is damaged\n"); rc = 10; goto done; }
        printf("%s was not finished when it was defragmented last. Nothing is lost.\n", name);
        if (!a[1]) { printf("START goes on with it.\n"); rc = 5; goto done; }
        if (!finish(b[1])) { failed = TRUE; goto done; }
        printf("The step that was begun is finished: the disk is in order again.\n"); if (!disk(0, b)) goto done;
    }
    if ((other = others(b, 0))) {
        if (other == &pfs && envblock > 1 && !(get(2, b) && sane(b)) || b[0] == 0x53465302) { printf("%s: this kind of blocks: not yet\n", name); rc = 10; goto done; }
        printf("%s%s %s, %lu blocks\n", name, io ? "" : ":", other->what, total); start_defrag = a[1] != 0;
        if (!ocheck()) { if (stopped) goto done; printf("The disk is not in order: %lu faults, %lu blocks that cannot be read. DiskRepair first.\n", faults, nunread); rc = 10; goto done; }
        checked = TRUE; ostate(); if (other == &pfs) rc = pdefrag(); else if (!a[1]) { printf("START begins; nothing was changed.\n"); rc = broke ? 5 : 0; } else rc = sdefrag(name);
        goto done;
    }
    if (envblock > 1) { printf("%s: FFS with blocks larger than 512 bytes: not yet\n", name); rc = 10; goto done; }
    if ((b[0] & ~7) != 0x444f5300 || (b[0] & 7) > 5) { printf("This is no disk with OFS, FFS, PFS3 or SFS\n"); rc = 10; goto done; }
    if (!enough(12)) goto done; want = mem(total * 4); goal = mem(total * 4); hold = mem(total * 4); if (nomem || !memory()) goto done;
    kind = b[0] & 7; fast = kind & 1; intl = kind >= 2; cached = kind >= 4;
    printf("%s%s DOS\\%lu, %lu blocks\n", name, io ? "" : ":", kind, total);
    for (turn = 0; turn < 50; turn++) {         /* once more only after a place that cannot be written */
        quiet = TRUE; check(); quiet = FALSE;
        if (stop()) goto done;
        if (faults || nunread > (ULONG)turn) { printf("The disk is not in order: %lu faults, %lu blocks that cannot be read. DiskRepair first.\n", faults, nunread); rc = 10; goto done; }
        checked = TRUE;
        plan(); if (nomem) goto done; if (broken) { printf("Its blocks do not add up. The disk was not changed.\n"); rc = 10; goto done; } if (stop()) goto done;
        if (!turn) state();
        if (!a[1]) { ULONG n = 0; for (p = 0; p < span; p++) if (goal[pos(p)] && goal[pos(p)] != pos(p)) n++; printf(n ? "%lu blocks to move. START begins; nothing was changed.\n" : "Nothing to do.\n", n); rc = n ? 5 : 0; goto done; }
        if (inhibited && inuse()) { printf("Close what is open on it first. The disk with the running system: start from another one.\n"); rc = 10; goto done; }
        badplace = 0; w = most / 2; hint = span;
        for (p = 0; p < last && !stop();) {
            ULONG id = pos(p), now_ = last < 40000000 ? p * 100 / last : p / (last / 100);
            percent_(now_);
            if (!want[id] || want[id] == id) { p++; continue; }
            s = step(p, w);
            if (s == 1) { steps++; if (w * 2 <= most / 2) w *= 2; }
            else if (!s) { if (w > 1) w /= 2; else { printf("\rThe disk is too full to go on: %lu %% done.\n", now_); rc = 5; goto end; } }
            else if (s == -1 && badplace && inside(badplace)) { printf("\rblock %lu cannot be written, left out\n", badplace); SET(unread, badplace); nunread++; break; }
            else { if (s == -1) printf("\rThe disk cannot be written. It is as it was after the last step, in order.\n"); goto done; }
        }
        if (stopped) { printf("The disk is in order, but not finished: %s goes on.\n", BEGIN); rc = 5; goto done; }
        if (!badplace) { rc = 0; break; }
    }
end:
    printf("\r%lu steps. Checking ...\n", steps);
    check(); if (faults) { printf("%lu faults: DiskRepair\n", faults); rc = 20; goto done; }
    plan(); state(); if (!rc) printf("Done.\n");
done:
    if (nomem && !failed) { printf(checked ? "Not enough memory. The disk is in order.\n" : "Not enough memory. Stopped before anything was moved.\n"); rc = 20; }
    if (broken) { printf("Something on the disk is not as expected: stopped. The disk is in order.\n"); rc = 20; }
    if (failed) { printf("\nA step was not finished. NOTHING IS LOST, but the disk cannot be used until \"DiskDefrag %s START\" has gone on with it.\n", name); rc = 20; }
out:
#ifdef TEST
    if (logfile) Close(logfile);
#endif
    if (image) Close(image);
    if (io) { io->io_Command = TD_MOTOR; io->io_Length = 0; DoIO((struct IORequest *)io); CloseDevice((struct IORequest *)io); DeleteIORequest((struct IORequest *)io); }
    if (port) DeleteMsgPort(port);
    letgo();
    for (i = 0; i < LINES; i++) if (line[i].data) FreeMem(line[i].data, LINE * 512);
    if (buf) FreeMem(buf, nbuf * 512);
    forget(); unload(); FreeVec(moves); others_free(); FreeVec(want); FreeVec(goal); FreeVec(hold);
    FreeVec(used); FreeVec(hdr); FreeVec(seen); FreeVec(orphan); FreeVec(unread); FreeVec(mapfree); FreeVec(mapknown); FreeVec(dead); FreeVec(keep); FreeVec(page); FreeVec(obj);
    FreeArgs(r); return rc;
}
