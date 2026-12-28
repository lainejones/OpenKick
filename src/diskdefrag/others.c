/* SPDX-License-Identifier: MPL-2.0 */
/* DiskDefrag: PFS3 and SFS; docs/diskdefrag.md. Included by diskdefrag.c.
 *
 * SFS has a defragmenter in its file system, with the same safety as everything it writes: that one is used, by packets, and DiskRepair's check comes before and after it.
 * PFS3 has none. A file there is a chain of pieces (anodes), so a step copies pieces to free blocks, and only the pointers change: anode blocks, the map, the root. These go through the same
 * journal as for OFS and FFS, with the mark in the root block (sector 2), so that the file system does not take the disk while a step is half done.
 * The files get the order they have on the disk already: what is packed at the front stays where it is. */

/* ---- how it looks ---- */
static ULONG opieces, oprev;
static BOOL counting(ULONG k, ULONG n) { if (k != oprev) opieces++; oprev = k + n; return TRUE; }
static void ostate(void)
{
    ULONG i, k, n = 0, r = 0, big = 0, from = other == &pfs ? P.last + 1 : 0, to = other == &pfs ? P.size : S.n, scale = other == &pfs ? 1 : S.spb; files = broke = pieces = 0;
    for (i = 1; i < nnd; i++) if (nd[i].type == P_FILE || nd[i].type == P_ROLL) { opieces = 0; oprev = ~0; other->each(i, counting); files++; pieces += opieces; if (opieces > 1) broke++; }
    for (k = from; k <= to; k++) if (k < to && !BIT(used, k)) n++; else { if (n) { r++; if (n > big) big = n; } n = 0; }
    printf("%lu files, %lu of them in several pieces, %lu pieces in all. Free space: %lu pieces, the largest %lu KB\n", files, broke, pieces, r, big * scale / 2);
}
static BOOL ocheck(void) { int i; for (i = 0; i < nlines; i++) line[i].at = ~0; forget(); faults = nunread = 0; show->percent = 0; quiet = TRUE; other->run(); quiet = FALSE; return !faults && !nunread && !full && !stop(); }
static void percent_(ULONG n) { static ULONG last_ = 101; if (show != &alone) { show->percent = n + 1; return; } if (n != last_ && (io || n % 10 == 0)) { printf("\r%3lu %% ", last_ = n); fflush(stdout); } }
static ULONG part(ULONG a, ULONG b) { return b < 40000000 ? a * 100 / b : a / (b / 100); }

/* ---- SFS ---- */
#define ASDI (0xf00000 + 300 + 1)        /* ACTION_SFS_DEFRAGMENT_INIT, _STEP */
#define ASDS (0xf00000 + 300 + 2)
static int sdefrag(char *name)
{
    static ULONG st[1200]; struct MsgPort *p; ULONG n = 0, *s, quietly = 0; struct Process *me; APTR w; BOOL done = FALSE; BPTR l; LONG e;
    if (image) { printf("SFS is defragmented by its own file system: this works with a drive, not with an image\n"); return 10; }
    io->io_Command = TD_MOTOR; io->io_Length = 0; DoIO((struct IORequest *)io); letgo();
    me = (struct Process *)FindTask(0); w = me->pr_WindowPtr; me->pr_WindowPtr = (APTR)-1;     /* no requester when SFS does not take the disk, say because it has been copied to another place on the drive */
    for (e = 0; e < 40 && !(l = Lock(name, ACCESS_READ)); e++) Delay(10); me->pr_WindowPtr = w; if (!l) { printf("%s does not come back: error %ld\n", name, (long)IoErr()); return 20; } UnLock(l);
    if (!(p = DeviceProc(name)) || !DoPkt(p, ASDI, 0, 0, 0, 0, 0)) { printf("Its file system does not defragment: error %ld. SmartFileSystem 1.83 or later is needed\n", (long)IoErr()); return 10; }
    while (!done && !stop()) {
        memset(st, 0, sizeof(st)); if (!DoPkt(p, ASDS, (LONG)st, 1000, 0, 0, 0)) { printf("\rThe file system has stopped: error %ld\n", (long)IoErr()); return 10; }
        for (s = st; *s && s < st + 1000; s += 2 + s[1]) { if (*s == 0x444f4e45) done = TRUE; if (*s == 0x4d4f5645) { n++; quietly = 0; percent_(part(s[4], S.n)); } }
        if (!done && *st == 0 && ++quietly > 200000) break;
    }
    if (stopped) printf("The disk is in order, but not finished: %s goes on.\n", BEGIN);
    printf("\r%lu pieces moved. Checking ...\n", n); Delay(150);       /* SFS writes what is left after a moment */
    for (e = 0; e < 40 && !Inhibit(name, DOSTRUE); e++) Delay(10); if (e == 40) { printf("%s cannot be stopped for the check\n", name); return 5; }
    inhibited = TRUE; io->io_Command = CMD_CLEAR; DoIO((struct IORequest *)io);
    { BOOL was = stopped; stopped = FALSE; if (!ocheck()) { printf("%lu faults: DiskRepair\n", faults); return 20; } ostate(); stopped = was; }
    if (!stopped) printf("Done.\n"); return stopped ? 5 : 0;
}

/* ---- PFS3 ---- */
struct Piece { struct Piece *next, *then; ULONG at, n, off, file; };    /* next: in its bucket; then: of its file */
struct Whole { ULONG anode, n, to; struct Piece *first; UBYTE touched; };
#define BUCKET 1024                                                      /* blocks; a piece never goes over the end of one */
static struct Piece **bucket, *spare; static struct Whole *whole; static BOOL start_defrag; static ULONG nsteps, nwhole, base, *bmaps; static UBYTE *going;
static struct Pool { struct Pool *next; struct Piece p[200]; } *pools;
static struct Piece *newpiece(void) { struct Piece *p = spare; if (!p) { struct Pool *q = mem(sizeof(*q)); int i; if (!q) return 0; q->next = pools; pools = q; for (i = 0; i < 200; i++) q->p[i].next = spare, spare = &q->p[i]; p = spare; } spare = p->next; return p; }
static void hang(struct Piece *p) { struct Piece **b = &bucket[(p->at - base) / BUCKET]; p->next = *b; *b = p; }
static void unhang(struct Piece *p) { struct Piece **b = &bucket[(p->at - base) / BUCKET]; while (*b != p) b = &(*b)->next; *b = p->next; }
static struct Piece *split(struct Piece *p, ULONG n)    /* after n blocks; back comes the rest */
{
    struct Piece *q = newpiece(); if (!q) return 0; q->at = p->at + n; q->n = p->n - n; q->off = p->off + n; q->file = p->file; q->then = p->then; p->then = q; p->n = n; hang(q); return q;
}
static ULONG cur_; static struct Piece *tail_; static ULONG woff;
static BOOL loadpiece(ULONG at, ULONG n)
{
    while (n) { ULONG m = BUCKET - (at - base) % BUCKET; struct Piece *p = newpiece(); if (!p) return FALSE; if (m > n) m = n; p->at = at; p->n = m; p->off = woff; p->file = cur_; p->then = 0; hang(p); if (tail_) tail_->then = p; else whole[cur_].first = p; tail_ = p; woff += m; at += m; n -= m; }
    return TRUE;
}
static ULONG byfirst(ULONG a, ULONG b) { return whole[a].first->at > whole[b].first->at; }
static BOOL load(void)
{
    ULONG i, j, n = 0, g, to; struct Whole t; base = P.last + 1;
    for (i = 1; i < nnd; i++) if (nd[i].type == P_FILE || nd[i].type == P_SOFT || nd[i].type == P_ROLL) n++;
    if (!(whole = mem((n + 1) * sizeof(*whole))) || !(bucket = mem(((P.size - base) / BUCKET + 1) * 4)) || !(going = mem(bytes))) return FALSE;
    for (nwhole = 0, i = 1; i < nnd; i++) if (nd[i].type == P_FILE || nd[i].type == P_SOFT || nd[i].type == P_ROLL) { cur_ = nwhole; tail_ = 0; woff = 0; whole[cur_].anode = nd[i].id; whole[cur_].first = 0; pfs.each(i, loadpiece); if (nomem) return FALSE; if ((whole[cur_].n = woff)) nwhole++; }
    for (g = 1; g < nwhole / 3; g = g * 3 + 1);
    for (; g; g /= 3) for (i = g; i < nwhole; i++) { t = whole[i]; whole[nwhole] = t; for (j = i; j >= g && byfirst(j - g, nwhole); j -= g) whole[j] = whole[j - g]; whole[j] = t; }
    for (to = base, i = 0; i < nwhole; i++) { struct Piece *p; whole[i].to = to; to += whole[i].n; for (p = whole[i].first; p; p = p->then) p->file = i; }
    n = (P.size - base + P.iper * 32 - 1) / (P.iper * 32); if (!(bmaps = mem(n * 4))) return FALSE;
    for (i = 0; i < n; i++) { if (i % P.iper == 0) getn(R[24 + i / P.iper], P.rc, pI); bmaps[i] = pI[3 + i % P.iper]; }
    return TRUE;
}
static void unload(void) { while (pools) { struct Pool *q = pools; pools = q->next; FreeVec(q); } spare = 0; FreeVec(whole); FreeVec(bucket); FreeVec(going); FreeVec(bmaps); whole = 0; bucket = 0; going = 0; bmaps = 0; }

/* the map, in memory */
static void mark(ULONG k, ULONG n, BOOL free_)
{
    ULONG per = P.iper * 32; Block b;
    while (n) {
        ULONG i = (k - base) / per, z = (k - base) % per, bit = 96 + z, s = bmaps[i] + (bit >> 12); bit &= 4095; if (!get(s, b)) { broken = TRUE; return; }
        for (; n && bit < 4096 && z < per; bit++, z++, k++, n--) if (free_) b[bit >> 5] |= HEADBIT >> (bit & 31); else b[bit >> 5] &= ~(HEADBIT >> (bit & 31));
        put(s, b, -1);
    }
}
/* the pieces of a file as anodes: the first one keeps its number, that is in the directory */
static BOOL anodesof(struct Whole *w)
{
    struct Piece *p = w->first; ULONG n = w->anode, a[3], at, len, next;
    for (;;) {
        at = p->at; len = p->n; for (p = p->then; p && p->at == at + len; p = p->then) len += p->n;
        if (!an(n, a)) { broken = TRUE; return FALSE; }
        next = a[2]; if (!p) { setan(n, len, at, 0); while (next && an(next, a)) { n = next; next = a[2]; drop(n); } return TRUE; }
        if (!next) { if (!(next = aalloc())) return FALSE; setan(next, 0, ~0UL, 0); } setan(n, len, at, next); n = next;
    }
}

/* the changed blocks in memory are written by way of the journal. 1 done, 0 no room, -1 cannot be written, -2 the mark was set and it was not finished */
static int commit(void)
{
    ULONG n = 0, m, i, j, nl, t = base, *key, *at, next = 0, first; struct Ov *o; Block b, d; int res; static ULONG from_ = 0;
    if (nomem) return 0; m = nov + (changed(2) ? 0 : 1); nl = (m + PAIRS - 1) / PAIRS; if (!(key = AllocVec((m + nl) * 8, MEMF_ANY))) return 0; at = key + m;
    for (i = 0; i < 1024; i++) for (o = ov[i]; o; o = o->next) if (o->block != 2) key[n++] = o->block; sort(key, n);
    /* free places, from the end, but not those the step has just filled (they are in used) */
    if (from_ <= base || from_ > P.size) from_ = P.size;
    for (i = 0, j = 0, t = from_; i < m + nl; j++) { if (j > P.size - base) { FreeVec(key); return 0; } if (t <= base) t = P.size; t--; if (!BIT(used, t)) at[i++] = t; }
    for (i = 0; i < n; i++) { get(key[i], d); put(at[i], d, -1); } if (!get(2, d)) { FreeVec(key); return 0; } put(at[n], d, -1);         /* the root is the last one */
    for (i = nl; i--;) {
        ULONG c = m - i * PAIRS < PAIRS ? m - i * PAIRS : PAIRS; memset(b, 0, 512); b[0] = JOURNAL; b[2] = next; b[3] = c; b[4] = total;
        for (j = 0; j < c; j++) { ULONG x = i * PAIRS + j; b[6 + 2 * j] = x < n ? key[x] : 0; b[7 + 2 * j] = at[x]; } put(at[m + i], b, 1); next = at[m + i];
    }
    first = next; if (nomem) { FreeVec(key); return 0; }
    sort(at, m + nl); res = blocksout(at, m + nl, FALSE) && command(CMD_UPDATE) && command(CMD_CLEAR) && blocksout(at, m + nl, TRUE); FreeVec(key); if (!res) return -1;
    memset(b, 0, 512); b[0] = MARK; b[1] = first; b[2] = ~first; b[3] = total; strcpy((char *)&b[4], "This disk is being defragmented. Do not format it: nothing is lost. DiskDefrag DRIVE: START goes on.");
    forget(); markat = 2; CopyMem(b, buf, 512);
    if (!store(2, 1, buf) || !command(CMD_UPDATE) || !finish(first)) { failed = TRUE; return -2; }
    return 1;
}
struct Move { struct Piece *p; ULONG to; }; static struct Move *moves; static ULONG nmoves, mmoves;
static BOOL addmove(struct Piece *p, ULONG to) { MORE(moves, nmoves, mmoves, 128); if (nmoves == mmoves) return FALSE; moves[nmoves].p = p; moves[nmoves++].to = to; return TRUE; }
/* copies all pieces of moves[], and looks whether they arrived; then the pointers */
static int carry(void)
{
    ULONG i, j, m, half = nbuf / 2; int s; BOOL ok = TRUE;
    for (i = 0; i < nmoves; i++) for (j = 0; j < moves[i].p->n; j += m) { m = moves[i].p->n - j < nbuf ? moves[i].p->n - j : nbuf; if (!raw(FALSE, moves[i].p->at + j, m, buf) || !store(moves[i].to + j, m, buf)) { badplace = moves[i].to + j; return -1; } }
    if (!command(CMD_UPDATE)) return -1; command(CMD_CLEAR);
    for (i = 0; i < nmoves; i++) for (j = 0; j < moves[i].p->n; j += m) { m = moves[i].p->n - j < half ? moves[i].p->n - j : half; if (!raw(FALSE, moves[i].p->at + j, m, buf) || !raw(FALSE, moves[i].to + j, m, buf + half * 512) || memcmp(buf, buf + half * 512, m * 512)) { badplace = moves[i].to + j; return -1; } }
    for (i = 0; i < nmoves; i++) { struct Piece *p = moves[i].p; for (j = 0; j < p->n; j++) SET(used, moves[i].to + j); mark(p->at, p->n, TRUE); mark(moves[i].to, p->n, FALSE); unhang(p); j = p->at; p->at = moves[i].to; moves[i].to = j; hang(p); whole[p->file].touched = 1; }
    nres = 0; for (i = 0; i < nmoves && ok; i++) { struct Whole *w = &whole[moves[i].p->file]; if (w->touched) { w->touched = 0; ok = anodesof(w); } }
    if (!ok || broken) return broken ? -2 : 0;
    if (nres) {         /* one more anode block: a block of the reserved area is used up */
        Block b; for (i = 0; i < nres; i++) { ULONG bit = 96 + (resnew[i] - P.first) / P.rc, z = 3 + (bit >> 12); get(z, b); b[(bit & 4095) >> 5] &= ~(HEADBIT >> (bit & 31)); put(z, b, -1); bit = (resnew[i] - P.first) / P.rc; rmap[bit >> 3] &= ~(0x80 >> (bit & 7)); }
        R[15] -= nres; putn(2, 1, R);
    }
    s = commit(); if (s == 1) for (i = 0; i < nmoves; i++) for (j = 0; j < moves[i].p->n; j++) CLR(used, moves[i].to + j);
    return s;
}
/* free blocks outside from ... to: as many as there are in one piece from the end on, up to n */
static ULONG hole(ULONG from, ULONG to, ULONG *n)
{
    static ULONG at; ULONG best = 0, k, r = 0, c, big = 0; if (at <= base || at > P.size) at = P.size;
    for (c = 0, k = at; c <= P.size - base; c++) {
        if (k <= base) { k = P.size; if (r > big) big = r, best = k; r = 0; } k--;
        if (BIT(used, k) || BIT(going, k) || k >= from && k < to) { r = 0; continue; }
        if (++r > big) big = r, best = k; if (r == *n || r && (k - base) % BUCKET == 0 && r * 2 >= *n) break;
        if ((k - base) % BUCKET == 0) r = 0;
    }
    if (!big) return 0; if (big > *n) big = *n; *n = big; for (c = 0; c < big; c++) SET(going, best + c); at = best; return best;
}
static void ungo(void) { ULONG i, j; for (i = 0; i < nmoves; i++) for (j = 0; j < moves[i].p->n; j++) CLR(going, moves[i].to + j), CLR(going, moves[i].p->at + j); }
static int psteps(void)
{
    ULONG end = base, T = base, m, i, cf = 0, k, nfree = 0, chunk = 2048, lim; int s; struct Piece *p, *q; if (nwhole) end = whole[nwhole - 1].to + whole[nwhole - 1].n;
    for (k = base; k < P.size; k++) if (!BIT(used, k)) nfree++;
    lim = nfree > 400 ? (nfree - 200) / 2 : nfree / 4; if (chunk > lim) chunk = lim; if (chunk > most * 8) chunk = most * 8; if (!chunk) return 0;
    while (T < end && !stop()) {
        percent_(part(T - base, end - base)); m = end - T < chunk ? end - T : chunk; nmoves = 0;
        /* away with what does not belong here */
        for (i = (T - base) / BUCKET; i <= (T + m - 1 - base) / BUCKET; i++) for (p = bucket[i]; p; p = q) {
            struct Piece *w = p; q = p->next; if (p->at >= T + m || p->at + p->n <= T || whole[p->file].to + p->off == p->at) continue;
            if (w->at < T) { if (!(w = split(w, T - w->at))) return 0; } if (w->at + w->n > T + m && !split(w, T + m - w->at)) return 0;
            while (w) { ULONG n = w->n, to = hole(T, T + m, &n); struct Piece *rest = 0; if (!to) { ungo(); return 0; } if (n < w->n && !(rest = split(w, n))) return 0; if (!addmove(w, to)) return 0; w = rest; }
        }
        if (nmoves) { s = carry(); ungo(); if (s != 1) return s; nsteps++; }
        /* and here with what does */
        for (nmoves = 0, i = cf; i < nwhole && whole[i].to < T + m; i++) {
            if (whole[i].to + whole[i].n <= T) { cf = i + 1; continue; }
            for (p = whole[i].first; p; p = p->then) {
                ULONG t = whole[i].to + p->off, z; if (t + p->n <= T) continue; if (t >= T + m) break; if (p->at == t) continue;
                if (t < T) { if (!split(p, T - t)) return 0; continue; } if (t + p->n > T + m && !split(p, T + m - t)) return 0;
                z = BUCKET - (t - base) % BUCKET; if (z < p->n && !split(p, z)) return 0;
                if (!addmove(p, t)) return 0;
            }
        }
        if (nmoves) { s = carry(); if (s != 1) return s; nsteps++; }
        for (i = cf; i < nwhole && whole[i].to < T + m; i++) for (p = whole[i].first; p; p = p->then) while ((q = p->then) && q->at == p->at + p->n && (q->at - base) % BUCKET) { unhang(q); p->n += q->n; p->then = q->then; q->next = spare; spare = q; }    /* neighbours are one piece again */
        T += m;
    }
    return 1;
}
static BOOL nodeleted(void)     /* where deleted files are, something else will be: they can no longer be undeleted */
{
    ULONG i, j, n = P.opt & P_SUPERDEL ? pX[13] & 0xffff : 0, c = 0, a[3]; UBYTE *b = (UBYTE *)pD;
    for (i = 0; i < n; i++) { getn(pX[36 + i], P.rc, pD); for (j = 0; j < (P.rbs - 32) / 32; j++) { ULONG *e = (ULONG *)(b + 32 + j * 32), q = *e, x; if (!q) continue; c++; while (q && an(q, a)) { x = a[2]; drop(q); q = x; } memset(e, 0, 32); } putn(pX[36 + i], P.rc, pD); if (nov > most / 2 && commit() != 1) return FALSE; }
    if (c) printf("%lu deleted files that could have been undeleted are given up\n", c);
    return !nov || commit() == 1;
}
static ULONG pinuse(void)
{
    struct DosList *dl; ULONG n = 0; UBYTE *me = (UBYTE *)R + 20;
    dl = LockDosList(LDF_VOLUMES | LDF_READ);
    while ((dl = NextDosEntry(dl, LDF_VOLUMES))) { UBYTE *s = BADDR(dl->dol_Name); if (*s != *me || memcmp(s + 1, me + 1, *s)) continue; if (dl->dol_Task) { printf("another drive has a disk with this name, too\n"); n++; } else if (dl->dol_misc.dol_volume.dol_LockList) n++; }
    UnLockDosList(LDF_VOLUMES | LDF_READ); return n;
}
static int pdefrag(void)
{
    int s; ULONG i, n = 0; struct Piece *p;
    if (!load()) return 20;
    for (i = 0; i < nwhole; i++) for (p = whole[i].first; p; p = p->then) if (p->at != whole[i].to + p->off) n += p->n;
    if (!start_defrag) { printf(n ? "%lu blocks to move. START begins; nothing was changed.\n" : "Nothing to do.\n", n); return n ? 5 : 0; }
    if (!n) { printf("Nothing to do.\n"); return 0; }
    if (inhibited && pinuse()) { printf("Close what is open on it first. The disk with the running system: start from another one.\n"); return 10; }
    s = nodeleted() ? psteps() : failed ? -2 : 0; forget();
    if (failed) return 20;
    if (stopped) { printf("The disk is in order, but not finished: %s goes on.\n", BEGIN); return 5; }
    if (nomem) return 20;
    if (s == -1) printf("\rblock %lu cannot be written or read. The disk is as it was after the last step, in order.\n", badplace);
    if (!s) printf("\rThe disk is too full to go on. It is in order.\n");
    if (s < 0) { if (s == -2) broken = TRUE; return 20; }
    printf("\r%lu steps. Checking ...\n", nsteps); unload();
    if (!ocheck()) { printf("%lu faults: DiskRepair\n", faults); return 20; }
    ostate(); if (s) printf("Done.\n"); return s ? 0 : 5;
}
