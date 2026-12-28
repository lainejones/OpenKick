/* SPDX-License-Identifier: MPL-2.0 */
/* DiskRepair: SFS (SFS\0). Written from the published headers (docs/diskrepair.md).
 *
 * Every block but the data has an id, a checksum and its own number. The root is there twice, in the first block and in the last. Everything else that is no data is in "admin spaces" of 32
 * blocks (list: ADMC): entries (OBJC), hash tables (HTAB), the tree with the pieces of all files (BNDC), the tree of the entries' numbers (NDC). Entries and pieces are what counts: the hash
 * tables, the numbers, the maps and the counters can be made anew from them. */
enum { ADMC = 0x41444d43, OBJC = 0x4f424a43, HTAB = 0x48544142, NDC = 0x4e444320, BNDC = 0x424e4443, TROK = 0x54524f4b, TRFA = 0x54524641, SLNK = 0x534c4e4b, BTMP = 0x42544d50 };
#define HEADBIT 0x80000000UL    /* the first piece of a file has the number of the entry in place of the piece before it */
static struct { ULONG bs, spb, n, shift, bm, ad, oc, ex, on, nmap, per; BOOL cased; } S;
static ULONG *sR, *sB, *sT, *sC, *sH;           /* buffers for one block each */
struct Space { ULONG at, old, bits, said; }; static struct Space *sp; static ULONG nsp, msp;          /* old: what the disk says */
struct Ext { ULONG key, next, prev; UWORD len, flag; }; static struct Ext *ex; static ULONG nex, mex;
struct Num { ULONG blk, next; UWORD hash, flag; }; static struct Num *sn; static ULONG nsn;
enum { TAKEN = 1, ISDIR = 2, HASHED = 4 };
static ULONG *pool[3], npool[3], mpool[3];      /* blocks of the trees and of the list of admin spaces: made anew they go there again */
static BOOL sagain, exnew, numnew, admnew, admbad, lateron, hunt;         /* hunt: something is in no admin space, so their list is wrong although it looks right */

static ULONG bsum(const ULONG *b) { ULONG s = 1, i; for (i = S.bs / 4; i; i--) s += *b++; return s; }
static BOOL bget(ULONG k, void *b) { return getn(k * S.spb, S.spb, b); }
static void bput(ULONG k, ULONG *b) { b[2] = k; b[1] = 0; b[1] = -bsum(b); putn(k * S.spb, S.spb, b); }
static int good(ULONG k, ULONG id, ULONG *b) { if (!k || k >= S.n || !bget(k, b) || b[0] != id || b[2] != k) return 0; return bsum(b) ? 2 : 1; }        /* 2: all but the checksum */
static void start_(ULONG k, ULONG id, ULONG *b) { memset(b, 0, S.bs); b[0] = id; b[2] = k; }
#define MORE(p, n, m, first) do { if ((n) == (m)) { ULONG mm_ = (m) ? (m) * 2 : (first); void *x_ = mem(mm_ * sizeof(*(p))); if (!x_) break; if (p) { CopyMem(p, x_, (n) * sizeof(*(p))); FreeVec(p); } p = x_; m = mm_; } } while (0)
static void keepk(int w, ULONG k) { MORE(pool[w], npool[w], mpool[w], 32); if (npool[w] < mpool[w]) pool[w][npool[w]++] = k; }
static void freepool(int w) { while (npool[w]) { npool[w]--; CLR(seen, pool[w][npool[w]]); } }

/* ---- admin spaces ---- */
static void addspace(ULONG at, ULONG old) { int i; MORE(sp, nsp, msp, 64); if (nsp == msp) return; sp[nsp].at = at; sp[nsp].old = sp[nsp].said = old; sp[nsp++].bits = 0; for (i = 0; i < 32; i++) { SET(used, at + i); SET(hdr, at + i); } }
static BOOL spacefree(ULONG at) { int i; if (!at || at >= S.n || at + 32 > S.n) return FALSE; for (i = 0; i < 32; i++) if (BIT(used, at + i)) return FALSE; return TRUE; }
static BOOL adminid(ULONG id) { return id == ADMC || id == OBJC || id == HTAB || id == NDC || id == BNDC || id == SLNK || id == TROK; }
static int claimb(ULONG k, ULONG id, ULONG *b)          /* a block that something points to */
{
    int g; ULONG j, q; if (!k || k >= S.n || BIT(seen, k) || !(g = good(k, id, b))) return 0;
    if (!BIT(hdr, k)) {                 /* in no known space: only when the list of them was damaged */
        Block h; if (!admbad) hunt = TRUE; if (!admbad || BIT(used, k)) return 0;
        for (q = k, j = 1; j < 32 && k > j && !BIT(used, k - j); j++) if (get((k - j) * S.spb, h) && adminid(h[0]) && h[2] == k - j) q = k - j;
        while (q && q + 32 > k && !spacefree(q)) q--;
        if (q + 32 <= k || !q) return 0; addspace(q, ~0UL); admnew = TRUE;
    }
    SET(seen, k); return g;
}
static ULONG balloc(int w)      /* a block for one of these; w: from this pool if there is one, -1 */
{
    ULONG i, j, k; if (w >= 0 && npool[w]) return pool[w][--npool[w]];
    for (i = 0; i < nsp; i++) for (j = 0; j < 32; j++) if (!BIT(seen, sp[i].at + j) && (lateron || !(sp[i].old & HEADBIT >> j))) { SET(seen, sp[i].at + j); return sp[i].at + j; }
    if (!lateron) { memset(keep, 0, bytes); for (i = 0; i < nex; i++) for (j = 0; j < ex[i].len && ex[i].key + j < S.n; j++) SET(keep, ex[i].key + j); }       /* the files have not been gone through yet */
    for (k = 1; k + 32 < S.n; k++) if (spacefree(k)) {
        if (!lateron) { for (j = 0; j < 32 && !BIT(keep, k + j); j++); if (j < 32) { k += j; continue; } }
        addspace(k, 0); admnew = TRUE; SET(seen, k); return k; }
    if (!full) printf("The disk is full: no room for the repair. COPY can still save the files.\n");
    full = TRUE; return 0;
}
static BOOL realspace(const ULONG *e)   /* is there what the list says? */
{
    ULONG i, n = 0, ok = 0; Block h; for (i = 0; i < 32; i++) if (e[1] & HEADBIT >> i) { n++; if (get((e[0] + i) * S.spb, h) && adminid(h[0]) && h[2] == e[0] + i) ok++; }
    return !n || ok * 2 >= n;
}
static void spaces(void)
{
    ULONG k = S.ad, prev = 0, i, doubtful = ~0; nsp = 0; npool[2] = 0; admbad = admnew = FALSE; if (hunt) { admbad = admnew = TRUE; fault("The list of the admin spaces is wrong: made anew"); }
    while (k && !stop()) {
        int g = BIT(seen, k) ? 0 : good(k, ADMC, sB);
        if (!g) { fault("The list of the admin spaces is damaged at block %lu", k); admbad = admnew = TRUE; break; }
        if (g == 2 && doubtful == ~0UL) doubtful = nsp;
        if (g == 2 || sB[4] != prev) { fault("Block %lu, admin spaces: wrong checksum or number", k); admnew = TRUE; }
        for (i = 6; i + 1 < S.bs / 4 && sB[i]; i += 2) if (spacefree(sB[i]) && (!hunt || realspace(sB + i))) addspace(sB[i], sB[i + 1]); else { fault("Admin space %lu is outside or belongs to something else", sB[i]); admbad = admnew = TRUE; }
        if (!BIT(hdr, k)) { fault("Block %lu, admin spaces, is in none", k); admbad = admnew = TRUE; if (!spacefree(k)) break; addspace(k, ~0UL); }
        SET(seen, k); keepk(2, k); prev = k; k = sB[3];
    }
    for (i = doubtful; i < nsp; i++) sp[i].old = ~0;
    if (admbad) for (k = 1; k < S.n && !stop(); k++) if (!BIT(used, k)) {      /* which other blocks look like it, and are in use by the map? */
        Block h; ULONG q = k; if (!get(k * S.spb, h) || !adminid(h[0]) || h[2] != k || !good(k, h[0], sB) || bsum(sB)) continue;
        i = k / S.per; if (good(S.bm + i, BTMP, sB) == 1 && sB[3 + (k % S.per >> 5)] >> (31 - (k % S.per & 31)) & 1) continue;
        while (q && q + 32 > k && !spacefree(q)) q--;
        if (q && q + 32 > k) addspace(q, ~0UL);
    }
    if (!nsp && spacefree(S.ad)) addspace(S.ad, ~0UL);
    if (!npool[2] && !nsp) { full = TRUE; return; }
}
static void putspaces(void)
{
    ULONG per = (S.bs - 24) / 8, i, j, k, prev = 0, lost_ = 0, gone = 0, n;
    for (n = npool[2]; n * per < nsp && !full; n++) { k = balloc(-1); keepk(2, k); }         /* a new space may come with it */
    while (n > 1 && (n - 1) * per >= nsp) { n--; CLR(seen, pool[2][n]); admnew = TRUE; }
    for (i = 0; i < nsp; i++) for (j = 0, sp[i].bits = 0; j < 32; j++) if (BIT(seen, sp[i].at + j)) { sp[i].bits |= HEADBIT >> j; if (!(sp[i].old & HEADBIT >> j)) gone++; } else if (sp[i].old & HEADBIT >> j) lost_++;
    if (!admnew && gone) fault("%lu admin blocks in use are marked as free", gone);
    if (!admnew && lost_) fault("%lu admin blocks in use belong to nothing", lost_);
    if (full || !(admnew || gone || lost_)) return;
    for (i = 0; i < n; i++) {
        start_(pool[2][i], ADMC, sB); sB[3] = i + 1 < n ? pool[2][i + 1] : 0; sB[4] = prev; ((UBYTE *)sB)[20] = 32; prev = pool[2][i];
        for (j = 0; j < per && i * per + j < nsp; j++) { sB[6 + 2 * j] = sp[i * per + j].at; sB[7 + 2 * j] = sp[i * per + j].bits; }
        bput(pool[2][i], sB);
    }
    if (n && pool[2][0] != S.ad) { fault("The root did not know the list of the admin spaces"); S.ad = sR[25] = pool[2][0]; bput(S.n - 1, sR); bput(0, sR); }
}

/* ---- the pieces of the files ---- */
static UWORD word(const UBYTE *p) { return p[0] << 8 | p[1]; }
static void setl(UBYTE *p, ULONG v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void addext(const UBYTE *e) { MORE(ex, nex, mex, 512); if (nex == mex) return; ex[nex].key = lng(e); ex[nex].next = lng(e + 4); ex[nex].prev = lng(e + 8); ex[nex].len = word(e + 12); ex[nex++].flag = 0; }
static BOOL leafok(const ULONG *b) { const UBYTE *p = (UBYTE *)b; ULONG n = word(p + 12), i; if (p[14] != 1 || p[15] != 14 || 16 + n * 14 > S.bs) return FALSE; for (i = 1; i < n; i++) if (lng(p + 16 + i * 14) <= lng(p + 2 + i * 14)) return FALSE; return TRUE; }
static BOOL extents(ULONG k, int deep)
{
    ULONG *b, i, n; UBYTE *p; BOOL ok = FALSE; int g;
    if (deep > 12 || !(b = mem(S.bs))) return FALSE;
    p = (UBYTE *)b; g = claimb(k, BNDC, b); if (!g) goto out; keepk(0, k); n = word(p + 12);
    if (p[14] == 1) { if (!leafok(b) || nex && n && lng(p + 16) <= ex[nex - 1].key) goto out; if (g == 2) goto out; for (i = 0; i < n; i++) addext(p + 16 + i * 14); ok = TRUE; }
    else { if (p[14] || p[15] != 8 || !n || 16 + n * 8 > S.bs || g == 2) goto out; for (ok = TRUE, i = 0; i < n && ok && !stop(); i++) ok = (!i || lng(p + 16 + i * 8) > lng(p + 8 + i * 8)) && extents(lng(p + 20 + i * 8), deep + 1) && (i + 1 == n || !nex || ex[nex - 1].key < lng(p + 24 + i * 8)); }
out:
    FreeVec(b); return ok;
}
static void sortext(void)
{
    LONG g, i, j, n = nex; for (g = 1; g < n / 3; g = g * 3 + 1);
    for (; g; g /= 3) for (i = g; i < n; i++) { struct Ext v = ex[i]; for (j = i; j >= g && ex[j - g].key > v.key; j -= g) ex[j] = ex[j - g]; ex[j] = v; }
    for (i = j = 0; i < n; i++) if (ex[i].len && (!j || ex[j - 1].key != ex[i].key)) ex[j++] = ex[i]; nex = j;       /* len 0: taken out */
}
static struct Ext *extent(ULONG key) { ULONG lo = 0, hi = nex; while (lo < hi) { ULONG m = (lo + hi) / 2; if (ex[m].key < key) lo = m + 1; else hi = m; } return lo < nex && ex[lo].key == key ? &ex[lo] : 0; }
static void gather(void)        /* the tree is damaged: all leaves that can be found */
{
    ULONG i, j, n; nex = 0; fault("The tree with the pieces of the files is damaged: made anew from what is left of it"); exnew = TRUE;
    for (i = 0; i < nsp && !stop(); i++) for (j = 0; j < 32; j++) if (sp[i].old & HEADBIT >> j) {
        ULONG k = sp[i].at + j; if (BIT(seen, k)) { for (n = 0; n < npool[0] && pool[0][n] != k; n++); if (n == npool[0]) continue; }
        if (!good(k, BNDC, sB)) continue; if (!BIT(seen, k)) { SET(seen, k); keepk(0, k); }
        { UBYTE *p = (UBYTE *)sB; ULONG m = word(p + 12), from = nex; if (good(k, BNDC, sB) != 1 || p[14] != 1 || p[15] != 14 || 16 + m * 14 > S.bs) continue;
          for (n = 0; n < m; n++) addext(p + 16 + n * 14); for (; from < nex; from++) ex[from].flag = !(sp[i].said & HEADBIT >> j); }        /* an old one counts only where there is no other */
    }
    for (i = 0; i < nex; i++) if (ex[i].flag) { ex[i].flag = 0; for (j = 0; j < nex; j++) if (j != i && ex[j].key == ex[i].key && !ex[j].flag && ex[j].len) { ex[i].len = 0; break; } }
    sortext();
}
static void puttree(void)
{
    ULONG lp = (S.bs - 16) / 14, ip = (S.bs - 16) / 8, n, i, j, m, *key, *at; UBYTE *p = (UBYTE *)sB; BOOL leaf = TRUE;
    for (i = 0; i < npool[0]; i++) if (pool[0][i] == S.ex) { pool[0][i] = pool[0][--npool[0]]; break; }
    if (!BIT(seen, S.ex)) SET(seen, S.ex);
    lp -= lp / 8; n = nex; if (!(key = mem((nex / lp + 2) * 4)) || !(at = mem((nex / lp + 2) * 4))) { FreeVec(key); return; }
    for (;;) {                          /* level for level, up to what goes into one block: that is the root */
        ULONG per = leaf ? lp : ip, got = 0, size = leaf ? 14 : 8; BOOL last_ = n <= (leaf ? (S.bs - 16) / 14 : ip); if (last_) per = n;
        for (i = 0; i < n || last_; i += m) {
            ULONG k = last_ ? S.ex : balloc(0); if (!k) goto out;
            m = n - i < per ? n - i : per; start_(k, BNDC, sB); p[12] = m >> 8; p[13] = m; p[14] = leaf; p[15] = size;
            for (j = 0; j < m; j++) { UBYTE *e = p + 16 + j * size; if (leaf) { struct Ext *x = &ex[i + j]; setl(e, x->key); setl(e + 4, x->next); setl(e + 8, x->prev); e[12] = x->len >> 8; e[13] = x->len; } else { setl(e, key[i + j]); setl(e + 4, at[i + j]); } }
            j = leaf ? n ? ex[i].key : 0 : key[i]; bput(k, sB); key[got] = got ? j : 0; at[got++] = k; if (last_) goto out;
        }
        n = got; leaf = FALSE;
    }
out:
    freepool(0);
    FreeVec(key); FreeVec(at); exnew = FALSE;
}

/* ---- the numbers of the entries ---- */
#define LEAF ((S.bs - 20) / 10)
#define INNER ((S.bs - 20) / 4)
static void room(ULONG n) { if (n > nsn) { struct Num *x = mem(n * sizeof(*x)); if (!x) return; if (sn) { CopyMem(sn, x, nsn * sizeof(*x)); FreeVec(sn); } sn = x; nsn = n; } }
static BOOL numbers(ULONG k, ULONG first_, ULONG w, int deep)           /* w: how many numbers belong to each place in it, 0 for the topmost */
{
    ULONG *b, i, sub; UBYTE *p; BOOL ok = TRUE;
    if (deep > 8 || !(b = mem(S.bs))) return FALSE; p = (UBYTE *)b;
    if (claimb(k, NDC, b) != 1) { FreeVec(b); return FALSE; }
    keepk(1, k); if (!w) for (w = 1; w != b[4] && w < 0x1000000; w = w == 1 ? LEAF : w * INNER);
    if (b[3] != first_ || b[4] != w) { FreeVec(b); return FALSE; }
    if (w == 1) { room(first_ + LEAF); if (!nomem) for (i = 0; i < LEAF; i++) { sn[first_ + i].blk = lng(p + 20 + i * 10); sn[first_ + i].next = lng(p + 24 + i * 10); sn[first_ + i].hash = word(p + 28 + i * 10); } }
    else for (sub = w == LEAF ? 1 : w / INNER, i = 0; i < INNER && ok; i++) if (b[5 + i]) ok = numbers(b[5 + i] >> S.shift, first_ + i * w, sub, deep + 1); else if (w == LEAF && i * w + first_ < nsn) ok = FALSE;
    FreeVec(b); return ok;
}
static BOOL putleaf(ULONG k, ULONG first_)      /* is every place in it taken? */
{
    UBYTE *p = (UBYTE *)sB; ULONG i; BOOL all = TRUE; start_(k, NDC, sB); sB[3] = first_; sB[4] = 1;
    for (i = 0; i < LEAF; i++) { struct Num *x = &sn[first_ + i]; if (first_ + i >= nsn || !x->blk) { all = FALSE; continue; } setl(p + 20 + i * 10, x->blk); setl(p + 24 + i * 10, x->next); p[28 + i * 10] = x->hash >> 8; p[29 + i * 10] = x->hash; }
    bput(k, sB); return all;
}
static ULONG putlevel(ULONG k, ULONG first_, ULONG w)   /* what the block above it says: the place, and 1 when it is full */
{
    ULONG *b, i; BOOL all = TRUE; if (!k && !(k = balloc(1))) return 0;
    if (w == 1) return k << S.shift | putleaf(k, first_);
    if (!(b = mem(S.bs))) return 0; start_(k, NDC, b); b[3] = first_; b[4] = w;
    for (i = 0; i < INNER; i++) if (first_ + i * w < nsn) { b[5 + i] = putlevel(0, first_ + i * w, w == LEAF ? 1 : w / INNER); if (!(b[5 + i] & 1)) all = FALSE; } else all = FALSE;
    bput(k, b); FreeVec(b); return k << S.shift | all;
}
static void putnumbers(void)
{
    ULONG i, w; for (i = 0; i < npool[1]; i++) if (pool[1][i] == S.on) { pool[1][i] = pool[1][--npool[1]]; break; }
    SET(seen, S.on); for (w = 1; nsn - 1 > (w == 1 ? LEAF : w * INNER); w = w == 1 ? LEAF : w * INNER);
    putlevel(S.on, 1, w); freepool(1); numnew = FALSE;
}

/* ---- entries ---- 4 number, 8 protection, 12 hash table or first piece, 16 first block of the drawer or length, 20 date, 24 bits, 25 name 0 note 0, even */
static ULONG objlen(const UBYTE *e, const UBYTE *end)           /* 0: that is none */
{
    const UBYTE *p = e + 25, *q; ULONG n = lng(e + 4); if (e + 27 > end || !n || n >= HEADBIT) return 0;
    while (p < end && *p) p++; if (p == end || !goodname(e + 25, p - e - 25)) return 0;
    for (q = ++p; p < end && *p; p++); if (p >= end || p - q > 80) return 0;
    n = p + 1 - e; return (n + 1) & ~1;
}
static LONG typeof_(const UBYTE *e) { return e[24] & 0x60 ? P_SOFT : e[24] & 0x80 ? P_DIR : P_FILE; }
static ULONG lastin(ULONG k) { return k == S.oc ? S.bs - 36 : S.bs; }
static BOOL sentry(ULONG i, UBYTE *e)
{
    ULONG at = 24, l, end = lastin(nd[i].at); UBYTE *p = (UBYTE *)sC;
    if (!bget(nd[i].at, sC)) return FALSE;
    if (nd[i].off < end && (l = objlen(p + nd[i].off, p + end)) && lng(p + nd[i].off + 4) == nd[i].id) { CopyMem(p + nd[i].off, e, l); return TRUE; }
    for (; at < end && (l = objlen(p + at, p + end)); at += l) if (lng(p + at + 4) == nd[i].id) { nd[i].off = at; CopyMem(p + at, e, l); return TRUE; }
    return FALSE;
}
static BOOL sinfo(ULONG i, struct Info *x)
{
    static UBYTE e[260]; ULONG t; x->name[0] = x->note[0] = 0; if (!sentry(i, e)) return FALSE;
    strcpy((char *)x->name, (char *)e + 25); strcpy((char *)x->note, (char *)e + 26 + strlen((char *)e + 25)); x->size = nd[i].type == P_FILE ? lng(e + 16) : 0; x->over = 0; x->prot = lng(e + 8) ^ 15;
    t = lng(e + 20); x->date.ds_Days = t / 86400; t %= 86400; x->date.ds_Minute = t / 60; x->date.ds_Tick = t % 60 * 50; return TRUE;
}
static BOOL seach(ULONG i, BOOL (*f)(ULONG, ULONG))
{
    UBYTE e[260]; ULONG q, c = 0; struct Ext *x; if (!sentry(i, e)) return FALSE;
    for (q = lng(e + 12); q && c++ <= nex; q = x->next) { if (!(x = extent(q)) || !f(q * S.spb, x->len * S.spb)) return FALSE; }
    return TRUE;
}
static void setobj(ULONG i, int at, ULONG v) { UBYTE e[260]; if (!sentry(i, e)) return; setl((UBYTE *)sC + nd[i].off + at, v); bput(nd[i].at, sC); }
static void cutobj(ULONG k, ULONG off) { UBYTE *p = (UBYTE *)sT; ULONG l, end = lastin(k); bget(k, sT); if (!(l = objlen(p + off, p + end))) return; memmove(p + off, p + off + l, end - off - l); memset(p + end - l, 0, l); bput(k, sT); }
static ULONG putobj(ULONG dir, const UBYTE *e)          /* into the first block of the drawer with room */
{
    UBYTE d[260], *p = (UBYTE *)sT; ULONG l = objlen(e, e + 260), k, prev = 0, at, z, c = 0; if (!sentry(dir, d)) return 0;
    for (k = lng(d + 16); k && c++ < S.n; k = sT[4]) {
        bget(k, sT); for (at = 24; at < S.bs && (z = objlen(p + at, p + S.bs)); at += z);
        if (at + l <= S.bs) { CopyMem((APTR)e, p + at, l); bput(k, sT); return k; } prev = k;
    }
    if (!(k = balloc(-1))) return 0;
    start_(k, OBJC, sT); sT[3] = nd[dir].id; sT[5] = prev; CopyMem((APTR)e, p + 24, l); bput(k, sT);
    if (prev) { bget(prev, sT); sT[4] = k; bput(prev, sT); } else setobj(dir, 16, k);
    return k;
}
static ULONG newnumber(void) { ULONG i, n; for (i = 4; i < nsn; i++) if (!sn[i].blk && !(sn[i].flag & TAKEN)) { sn[i].flag |= TAKEN; return i; } n = nsn; room(nsn + LEAF); if (nomem) return 0; numnew = TRUE; sn[n].flag |= TAKEN; return n; }
static ULONG object(UBYTE *e, ULONG num, ULONG a, ULONG b, UBYTE bits, const char *name) { struct DateStamp d; memset(e, 0, 260); DateStamp(&d); setl(e + 4, num); setl(e + 8, 15); setl(e + 12, a); setl(e + 16, b); setl(e + 20, d.ds_Days * 86400 + d.ds_Minute * 60 + d.ds_Tick / 50); e[24] = bits; strcpy((char *)e + 25, name); return objlen(e, e + 260); }
static ULONG child_(ULONG dir, const char *name) { static struct Info x; ULONG i; for (i = 1; i < nnd; i++) if (nd[i].up == dir && sinfo(i, &x) && samename(x.name, (UBYTE *)name)) return i; return 0; }
static void sname(ULONG dir, const char *name, char *to) { ULONG i; int l = strlen(name); if (l > 90) l = 90; memcpy(to, name, l); to[l] = 0; for (i = 1; child_(dir, to) && i < 100000; i++) sprintf(to + l, "~%lu", i); }
static void srename(ULONG i)
{
    UBYTE e[260], n[300]; char t[110]; ULONG l; if (!sentry(i, e)) return; sname(nd[i].up, (char *)e + 25, t);
    memset(n, 0, sizeof(n)); CopyMem(e, n, 25); strcpy((char *)n + 25, t); l = strlen(t); strcpy((char *)n + 26 + l, (char *)e + 26 + strlen((char *)e + 25)); if (!objlen(n, n + 260)) return;
    cutobj(nd[i].at, nd[i].off); putobj(nd[i].up, n); sagain = TRUE;
}
static ULONG srecovered(void)           /* the drawer "Recovered": its place in nd */
{
    UBYTE e[260]; ULONG i = child_(0, "Recovered"), k, n; char t[110]; if (i && nd[i].type == P_DIR) return i;
    sname(0, "Recovered", t); if (!(n = newnumber()) || !(k = balloc(-1))) return 0;
    start_(k, HTAB, sT); sT[3] = n; bput(k, sT); object(e, n, k, 0, 0x80, t); if (!(k = putobj(0, e))) return 0;
    sn[n].flag |= ISDIR; i = addnode(n, 0, k, 24, P_DIR); return i;
}

/* ---- the tree ---- */
static void sdir(ULONG i)
{
    UBYTE e[260], *p = (UBYTE *)sB; ULONG k, prev = 0, me = nd[i].id, from = nnd, l, at; if (!sentry(i, e)) return;
    for (k = lng(e + 16); k && !stop();) {
        int g = k == S.oc ? 0 : claimb(k, OBJC, sB); BOOL ch = FALSE;
        if (g && sB[3] != me) { CLR(seen, k); g = 0; }
        if (!g) { fault("%s: block %lu with its entries is damaged", npath(i), k); if (prev) { bget(prev, sB); sB[4] = 0; bput(prev, sB); } else setobj(i, 16, 0); break; }
        if (g == 2) { fault("%s: block %lu has a wrong checksum", npath(i), k); ch = TRUE; }
        if (sB[5] != prev) { fault("%s: the chain of its blocks is wrong", npath(i)); sB[5] = prev; ch = TRUE; }
        for (at = 24; at + 27 <= S.bs;) {
            UBYTE *o = p + at; ULONG q, z, n;
            if (!(l = objlen(o, p + S.bs))) {
                for (q = at; q < S.bs && !p[q]; q++); if (q == S.bs) break;          /* only zeros: the end */
                if (!o[25] && !lng(o + 4)) { ULONG y; for (y = at; y < at + 27 && !p[y]; y++); if (y == at + 27) break; }      /* old bytes behind the end */
                for (q = at + 2; q + 27 <= S.bs; q += 2) { for (z = q; z + 27 <= S.bs && (n = objlen(p + z, p + S.bs)) && lng(p + z + 4) < nsn + 0; z += n); if (z > q && (z + 27 > S.bs || !p[z + 25])) break; }
                fault("%s: damaged entries in block %lu, taken out", npath(i), k); ch = TRUE; if (q + 27 > S.bs) { memset(o, 0, S.bs - at); break; }
                memmove(o, p + q, S.bs - q); memset(p + S.bs - (q - at), 0, q - at); continue;
            }
            n = lng(o + 4);
            if (n >= nsn && numnew && n < S.n) { room(n + 1); if (nomem) return; }
            if (n >= nsn || n < 2 || n == 3 || sn[n].flag & TAKEN) { fault("%s: \"%s\" has the number of another entry or none, taken out", npath(i), o + 25); memmove(o, o + l, S.bs - at - l); memset(p + S.bs - l, 0, l); ch = TRUE; continue; }
            sn[n].flag |= TAKEN; if (typeof_(o) == P_DIR) sn[n].flag |= ISDIR;
            addnode(n, i, k, at, typeof_(o)); at += l;
        }
        if (ch) bput(k, sB);
        prev = k; k = sB[4];
    }
    twice(from, srename);
}
/* ---- files ---- */
static void cutchain(ULONG i, struct Ext *prev, const char *why) { fault("%s: %s, the file ends before it", npath(i), why); if (prev) prev->next = 0; else setobj(i, 12, 0); exnew = TRUE; }
static ULONG frees(ULONG n) { ULONG k, r = 0; for (k = 1; k < S.n; k++) { r = BIT(used, k) || BIT(unread, k * S.spb) ? 0 : r + 1; if (r == n) return k + 1 - n; } return 0; }
static BOOL allfree(ULONG k, ULONG n) { for (; n--; k++) if (BIT(used, k)) return FALSE; return TRUE; }
static struct Copy { ULONG node, key; } *copies; static ULONG ncopies, mcopies;
static void scopies(void)       /* blocks that two have: the second one gets a copy, now that it is known what is free */
{
    ULONG c, j, to; struct Ext *x, *p; Block d; UBYTE e[260];
    for (c = 0; c < ncopies && !stop(); c++) if ((x = extent(copies[c].key))) {
        ULONG i = copies[c].node, prev = x->prev; p = prev & HEADBIT ? 0 : extent(prev); sagain = exnew = TRUE;
        if (!(to = x->len * S.spb < AvailMem(MEMF_ANY) / 2048 ? frees(x->len) : 0)) { x->len = 0; cutchain(i, p, "a piece of it also belongs to something else, and there is no room for a copy"); continue; }
        fault("%s: %lu of its blocks also belong to something else: they were copied, look at its contents", npath(i), (ULONG)x->len);
        for (j = 0; j < x->len * S.spb; j++) { get(x->key * S.spb + j, d); put(to * S.spb + j, d, -1); }
        if (p) p->next = to; else if (sentry(i, e) && lng(e + 12) == x->key) setobj(i, 12, to);
        if (x->next && (p = extent(x->next)) && p->prev == x->key) p->prev = to;
        for (j = 0; j < x->len; j++) SET(used, to + j); x->key = to; sortext();
        for (j = c + 1; j < ncopies; j++) if (copies[j].key == copies[c].key) copies[j].key = 0;
    }
    ncopies = 0;
}
static void sfile(ULONG i, BOOL later) /* first those whose blocks and length agree */
{
    UBYTE e[260]; ULONG q, back, have = 0, size, j; struct Ext *x, *prev = 0; ULONG need; if (!sentry(i, e)) return; back = nd[i].id | HEADBIT; size = lng(e + 16); need = size / S.bs + (size % S.bs != 0);
    if (!later) { for (q = lng(e + 12), j = 0; q && j++ <= nex && (x = extent(q)); q = x->next) have += x->len; if (q || have != need || need && (x = extent(lng(e + 12))) && x->prev != back) { nd[i].flags |= 1; return; } have = 0; }
    for (q = lng(e + 12); q; prev = x, back = q, q = x->next) {
        if (!(x = extent(q)) || x->flag || !x->len || q >= S.n || x->len > S.n - q) { cutchain(i, prev, "a piece of it is lost or belongs to another file"); break; }
        if (!allfree(q, x->len) && have < need && have + x->len > need && !x->next) { fault("%s: a piece of it is too long", npath(i)); x->len = need - have; exnew = TRUE; }
        if (!allfree(q, x->len)) { MORE(copies, ncopies, mcopies, 32); if (ncopies < mcopies) copies[ncopies].node = i, copies[ncopies++].key = q; }
        else for (j = 0; j < x->len; j++) SET(used, q + j);
        if (x->prev != back) { fault("%s: the chain of its pieces is wrong", npath(i)); x->prev = back; exnew = TRUE; }
        x->flag = 1; have += x->len;
    }
    if (need != have) { fault("%s: %lu blocks, but the length is %lu bytes: length changed", npath(i), have, size); setobj(i, 16, have * S.bs); }
}
static BOOL slost(void)
{
    UBYTE e[260], *p = (UBYTE *)sB; ULONG i, j, k, n, turn, nh = 0; char s[40], t[110]; BOOL any = FALSE;
    for (turn = 0; turn < 2 && !any; turn++) for (i = 0; i < nsp && !stop(); i++) for (j = 0; j < 32 && !(turn && any); j++) {       /* blocks with entries that hang nowhere; first those whose drawer is there */
        ULONG prev = 0, c = 0, dir; k = sp[i].at + j; if (!(sp[i].old & HEADBIT >> j) || BIT(seen, k) || k == S.oc || good(k, OBJC, sB) != 1 || !objlen(p + 24, p + S.bs)) continue;
        n = sB[3]; if (!n || n == 3 || n >= HEADBIT) continue; if (n >= nsn) { if (n >= S.n) continue; room(n + 1); numnew = TRUE; if (nomem) return FALSE; }
        if (!(sn[n].flag & ISDIR)) {
            ULONG r; if (!turn) continue; if (sn[n].flag & TAKEN) continue;
            sn[n].flag |= TAKEN | ISDIR; if (!(r = srecovered())) return any; sprintf(s, "drawer-%lu", n); sname(r, s, t); object(e, n, 0, k, 0x80, t);
            bget(k, sB); sB[5] = 0; bput(k, sB); SET(seen, k); if (!(c = balloc(-1))) return any; start_(c, HTAB, sT); sT[3] = n; bput(c, sT); setl(e + 12, c); putobj(r, e);
            fault("A drawer that was in no other one, brought back as \"Recovered/%s\"", t); any = TRUE; continue;
        }
        for (dir = 0; dir < nnd && nd[dir].id != n; dir++); if (dir == nnd || !sentry(dir, e)) continue;
        fault("%s: a lost block with entries, brought back", npath(dir));
        for (c = 0, prev = lng(e + 16); prev && c++ < S.n && bget(prev, sT) && sT[4]; prev = sT[4]);
        bget(k, sB); sB[5] = prev; sB[4] = 0; bput(k, sB); SET(seen, k); if (prev) { sT[4] = k; bput(prev, sT); } else setobj(dir, 16, k); any = TRUE;
    }
    if (any) return TRUE;
    for (i = 0; i < nex && !stop(); i++) if (!ex[i].flag && !(ex[i].prev & HEADBIT)) { struct Ext *x = extent(ex[i].prev); if (!x || x->flag || x->next != ex[i].key) { ex[i].prev = HEADBIT; exnew = TRUE; } }
    for (i = 0; i < nex && !stop(); i++) if (!ex[i].flag && ex[i].prev & HEADBIT) {        /* pieces of files without an entry */
        struct Ext *x = &ex[i], *prev = 0; ULONG q = x->key, len = 0, r;
        while (q && (x = extent(q)) && !x->flag && q < S.n && x->len <= S.n - q && allfree(q, x->len)) { for (j = 0; j < x->len; j++) SET(used, q + j); if (prev && x->prev != prev->key) { x->prev = prev->key; exnew = TRUE; } x->flag = 1; len += x->len; prev = x; q = x->next; }
        if (!prev) { ex[i].len = 0; ex[i].flag = 1; exnew = any = TRUE; nh++; continue; } if (prev->next) { prev->next = 0; exnew = TRUE; }
        n = ex[i].prev & ~HEADBIT; if (n < 4 || n >= nsn && n >= S.n || n < nsn && sn[n].flag & TAKEN) { if (!(n = newnumber())) return any; } else { if (n >= nsn) { room(n + 1); numnew = TRUE; if (nomem) return any; } sn[n].flag |= TAKEN; }
        if (ex[i].prev != (n | HEADBIT)) { ex[i].prev = n | HEADBIT; exnew = TRUE; }
        if (!(r = srecovered())) return any; sprintf(s, "file-%lu", n); sname(r, s, t); object(e, n, ex[i].key, len * S.bs, 0, t); putobj(r, e); any = TRUE;
        fault("A file that was in no drawer, brought back as \"Recovered/%s\"", t);
    }
    if (nh) fault("%lu pieces belong to nothing: taken out", nh);
    return any;
}
/* ---- finding by name ---- */
static UWORD hash16(const UBYTE *n) { ULONG h = strlen((char *)n); for (; *n; n++) h = h * 13 + (S.cased ? *n : upi(*n)); return h; }
static void hashes(void)
{
    static struct Info x; ULONG i, c = 1, from, t = (S.bs - 16) / 4, j, k, n; UBYTE e[260];
    for (i = 0; i < nnd && !stop(); i++) {
        ULONG found = 0, hk; BOOL bad = FALSE; if (nd[i].type != P_DIR) continue;
        for (from = c; c < nnd && nd[c].up == i; c++);
        if (!sentry(i, e) || !(hk = lng(e + 12))) continue;
        for (j = from; j < c; j++) { ULONG h; if (!sinfo(j, &x)) continue; h = hash16(x.name); if (sn[nd[j].id].hash != h) { sn[nd[j].id].hash = h; bad = TRUE; } sn[nd[j].id].flag |= HASHED; }
        { int g = claimb(hk, HTAB, sH); if (g != 1 || sH[3] != nd[i].id) { bad = TRUE; if (g && sH[3] != nd[i].id) CLR(seen, hk), g = 0; if (!g) { if (!(hk = balloc(-1))) return; setobj(i, 12, hk); } } }
        for (j = 0; j < t && !bad; j++) for (n = sH[4 + j]; n; n = sn[n].next) { if (n >= nsn || !(sn[n].flag & HASHED) || sn[n].hash % t != j) { bad = TRUE; break; } sn[n].flag &= ~HASHED; found++; }
        for (j = from; j < c; j++) sn[nd[j].id].flag &= ~HASHED;
        if (!bad && found == c - from) continue;
        fault("%s: its hash table is wrong, made anew", npath(i)); start_(hk, HTAB, sH); sH[3] = nd[i].id;
        for (j = from; j < c; j++) { struct Num *y = &sn[nd[j].id]; k = 4 + y->hash % t; y->next = sH[k]; sH[k] = nd[j].id; }
        bput(hk, sH); numnew = TRUE;
    }
}
/* ---- the map ---- */
static void smap(void)
{
    ULONG i, j, k, count = 0, isfree = 0, isused = 0, db = 0, df = 0, *r; UBYTE *w = (UBYTE *)sB, *m = (UBYTE *)sT; static struct Info x;
    for (i = 0; i < S.nmap && !stop(); i++) {
        BOOL ok = good(S.bm + i, BTMP, sT) == 1; if (!ok) fault("Block %lu of the map is damaged, made anew", i);
        start_(S.bm + i, BTMP, sB);
        for (j = 0; j < S.per && (k = i * S.per + j) < S.n; j++) { BOOL f, o; if (!(j & 7) && k + 8 <= S.n) { UBYTE x = ~rev[eight(used, k)], y = m[12 + (j >> 3)]; w[12 + (j >> 3)] = x; count += ones[x]; if (ok) { isused += ones[x & ~y & 255]; isfree += ones[y & ~x & 255]; } j += 7; continue; } f = !BIT(used, k); o = m[12 + (j >> 3)] >> (7 - (j & 7)) & 1; if (f) { w[12 + (j >> 3)] |= 0x80 >> (j & 7); count++; } if (ok) { if (f && !o) isused++; if (!f && o) isfree++; } }
        if (!ok || memcmp(sB + 3, sT + 3, S.bs - 12)) bput(S.bm + i, sB);
    }
    if (stop()) return;
    if (isfree) fault("%lu blocks in use are marked as free", isfree);
    if (isused) fault("%lu free blocks are marked as in use", isused);
    for (i = 1; i < nnd; i++) if (nd[i].type == P_FILE && nd[nd[i].up].id == 2 && sinfo(i, &x)) { df++; db += x.size / S.bs + (x.size % S.bs != 0); }
    bget(S.oc, sB); r = sB + S.bs / 4 - 9;
    if (r[0] != db || r[1] != df || r[2] != count) { fault("Free and deleted blocks: %lu and %lu, not %lu and %lu", count, db, r[2], r[0]); r[0] = db; r[1] = df; r[2] = count; bput(S.oc, sB); }
}

/* ---- the root and all of it ---- */
static BOOL rootok(ULONG at, ULONG bs, ULONG num, ULONG *b)     /* the checksum is another matter */
{
    return at + bs / 512 <= total && getn(at, bs / 512, b) && b[0] == 0x53465300 && b[13] == bs && b[2] == num && b[12] <= total / (bs / 512) && b[12] >= 64;
}
static BOOL leadsto(ULONG k, int i)     /* is there what the root says? */
{
    static const ULONG id[5] = { BTMP, ADMC, OBJC, BNDC, NDC }; Block h; return k && k < S.n && get(k * S.spb, h) && h[0] == id[i] && h[2] == k;
}
static BOOL sroot(void)
{
    ULONG bs, *a = sR, *b = sB, end = 0, i; BOOL x = FALSE, y = FALSE, ch = FALSE, sx, sy;
    for (bs = 512; bs <= 32768; bs *= 2) if ((x = rootok(0, bs, 0, a))) break;
    if (x) { end = a[12] - 1; if (!(y = rootok(end * (bs / 512), bs, end, b)) && (S.bs = bs, bsum(a)) && total / (bs / 512) - 1 != end) { end = total / (bs / 512) - 1; if ((y = rootok(end * (bs / 512), bs, end, b))) a[12] = b[12]; } }
    else for (bs = 512; bs <= 32768; bs *= 2) if ((end = total / (bs / 512) - 1) > 64 && end < total && (y = rootok(end * (bs / 512), bs, end, b))) break;
    if (!x && !y) { printf("SFS: both root blocks are damaged\n"); return FALSE; }
    S.bs = bs; S.spb = bs / 512; S.n = x ? a[12] : b[12]; sx = x && !bsum(a); sy = y && !bsum(b);
    if (!sx && (sy || !x)) { fault("The first root block is damaged: taken from the last one"); CopyMem(b, a, bs); ch = TRUE; }
    else if (!sy) { fault("The last root block is damaged: taken from the first one"); ch = TRUE; if (!y) CopyMem(a, b, bs); }
    else if (memcmp(a + 24, b + 24, 20)) { fault("The two root blocks do not agree"); ch = TRUE; if ((UWORD)b[3] > (UWORD)a[3]) { ULONG *t = sT; CopyMem(a, t, bs); CopyMem(b, a, bs); CopyMem(t, b, bs); } }
    for (i = 0; i < 5; i++) if (y && a[24 + i] != b[24 + i] && !leadsto(a[24 + i], i) && leadsto(b[24 + i], i)) a[24 + i] = b[24 + i];
    for (i = 0; i < 5; i++) if (!a[24 + i] || a[24 + i] >= S.n) { printf("SFS: both root blocks are damaged\n"); return FALSE; }
    for (S.shift = 0; 32UL << S.shift < bs; S.shift++); S.per = (bs - 12) * 8; S.nmap = (S.n + S.per - 1) / S.per;
    S.bm = a[24]; S.ad = a[25]; S.oc = a[26]; S.ex = a[27]; S.on = a[28]; S.cased = ((UBYTE *)a)[20] >> 7;
    if (ch) { bput(0, a); CopyMem(a, b, bs); bput(S.n - 1, b); }
    return TRUE;
}
static void trust(void)        /* where something is in a block that is marked as free, nothing is believed of what the disk says about that admin space */
{
    ULONG i, j; int w; memset(orphan, 0, bytes);
    for (i = 0; i < nsp; i++) for (j = 0; j < 32; j++) if (!(sp[i].old & HEADBIT >> j)) SET(orphan, sp[i].at + j);
    for (i = 1; i < nsn; i++) if (sn[i].blk && sn[i].blk < S.n && !BIT(hdr, sn[i].blk) && good(sn[i].blk, OBJC, sB) == 1) hunt = TRUE; else if (sn[i].blk && sn[i].blk < S.n && BIT(orphan, sn[i].blk) && good(sn[i].blk, OBJC, sB) == 1) for (j = 0; j < nsp; j++) if (sn[i].blk - sp[j].at < 32) sp[j].old = ~0;
    for (w = 0; w < 2; w++) for (i = 0; i < npool[w]; i++) if (BIT(orphan, pool[w][i])) for (j = 0; j < nsp; j++) if (pool[w][i] - sp[j].at < 32) sp[j].old = ~0;
}
static void srun(void)
{
    ULONG i, k, num; int turn = 0, g; UBYTE e[260]; hunt = FALSE;
    if (!sR) { sR = mem(32768); sB = mem(32768); sT = mem(32768); sC = mem(32768); sH = mem(32768); if (nomem) return; }
    if (!sroot()) { full = TRUE; return; }
    do {
        sagain = exnew = numnew = lateron = FALSE; ncopies = 0; nnd = nex = npool[0] = npool[1] = 0; memset(used, 0, bytes); memset(hdr, 0, bytes); memset(seen, 0, bytes); if (sn) memset(sn, 0, nsn * sizeof(*sn)); nsn = 0; FreeVec(sn); sn = 0;
        for (k = S.ad < S.bm ? S.ad : S.bm; k--;) SET(used, k); SET(used, S.n - 1); for (i = 0; i < S.nmap && S.bm + i < S.n; i++) SET(used, S.bm + i);
        spaces(); if (stop()) return;
        k = S.oc + 2; g = good(k, TRFA, sB);            /* the place where an unfinished change would be */
        if (g && sB[3]) { printf("SFS was interrupted in the middle of a change. It finishes that by itself when the disk is used: let it do so, then check again\n"); full = TRUE; return; }
        if (!g && good(k, TROK, sB) != 1) { fault("The block for unfinished changes is damaged: made anew"); start_(k, TROK, sB); bput(k, sB); }
        SET(seen, k);
        /* the root drawer */
        g = claimb(S.oc, OBJC, sB); SET(seen, S.oc);
        if (!g || !objlen((UBYTE *)sB + 24, (UBYTE *)sB + S.bs - 36) || sB[7] != 1) {
            ULONG a = 0, h = 0, j, r[9]; memcpy(r, sB + S.bs / 4 - 9, 36); if (!g) memset(r, 0, 36);
            fault("The entry of the disk itself is gone: made anew, its name is \"Repaired\"");
            for (i = 0; i < nsp; i++) for (j = 0; j < 32; j++) if (sp[i].old & HEADBIT >> j) { k = sp[i].at + j; if (k == S.oc) continue; if (!a && good(k, OBJC, sB) == 1 && sB[3] == 1 && !sB[5]) a = k; if (!h && good(k, HTAB, sB) == 1 && sB[3] == 1) h = k; }
            if (!h && !(h = balloc(-1))) return;
            object(e, 1, h, a, 0x80, "Repaired"); start_(S.oc, OBJC, sB); CopyMem(e, sB + 6, objlen(e, e + 260)); memcpy(sB + S.bs / 4 - 9, r, 36); bput(S.oc, sB);
        } else if (g == 2) { fault("The entry of the disk has a wrong checksum"); bput(S.oc, sB); }
        num = numbers(S.on, 1, 0, 0); trust();
        nex = 0; if (!extents(S.ex, 0) && !stop() && (admbad || !hunt)) { trust(); gather(); }
        if (stop()) return; if (hunt && !admbad) { sagain = TRUE; continue; }
        if (!num) { fault("The list of the entries' numbers is damaged: made anew"); numnew = TRUE; room(1 + LEAF); for (i = 0; i < nsp; i++) for (g = 0; g < 32; g++) if (sp[i].old & HEADBIT >> g && !BIT(seen, sp[i].at + g) && good(sp[i].at + g, NDC, sB)) { SET(seen, sp[i].at + g); keepk(1, sp[i].at + g); } }
        room(1 + LEAF); if (nomem) return;
        sn[1].flag |= TAKEN | ISDIR; addnode(1, TOP, S.oc, 24, P_DIR);
        for (i = 0; i < nnd && !stop(); i++) if (nd[i].type == P_DIR) sdir(i);
        for (i = 1; i < nnd && !stop(); i++) if (nd[i].type == P_SOFT && sentry(i, e) && claimb(lng(e + 12), SLNK, sB) != 1) { fault("%s: soft link without its text, taken out", npath(i)); cutobj(nd[i].at, nd[i].off); sagain = TRUE; break; }
        if (!sagain) for (i = 1; i < nnd && !stop(); i++) if (nd[i].type == P_FILE) sfile(i, FALSE); if (!sagain) for (i = 1; i < nnd && !stop(); i++) if (nd[i].flags & 1) sfile(i, TRUE); if (!sagain && !stop()) scopies();
        if (!stop() && !sagain && slost()) sagain = TRUE;
        if (stop()) return;
        if (exnew) { sortext(); puttree(); }
        if (!sagain) {
            ULONG wrong = 0, none = 0;
            hashes(); if (stop()) return;
            for (i = 0; i < nnd; i++) if (sn[nd[i].id].blk != nd[i].at) { sn[nd[i].id].blk = nd[i].at; wrong++; }
            for (i = 1; i < nsn; i++) if (!(sn[i].flag & TAKEN)) { if (i == 3) sn[i].blk = ~0; else if (sn[i].blk && sn[i].blk != ~0UL) { none++; sn[i].blk = 0; } if (!sn[i].blk) sn[i].next = sn[i].hash = 0; }
            if (num && wrong) fault("%lu entries have a wrong place in the list of numbers", wrong); if (num && none) fault("%lu numbers belong to no entry", none);
            if (numnew || wrong || none) putnumbers();
        } else if (numnew || !num) putnumbers();
        lateron = TRUE; putspaces(); if (stop()) return;
    } while (sagain && !stop() && turn++ < 200);
    if (turn >= 200) { full = TRUE; return; }
    smap();
}
static BOOL ssoft(ULONG i, char *to) { UBYTE e[260]; if (!sentry(i, e) || !good(lng(e + 12), SLNK, sC)) return FALSE; CopyMem(sC + 6, to, 255); to[255] = 0; return TRUE; }
static const struct Other sfs = { "SFS", srun, sinfo, seach, ssoft };
