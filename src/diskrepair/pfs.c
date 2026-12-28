/* SPDX-License-Identifier: MPL-2.0 */
/* DiskRepair: PFS3. Written from the published format (docs/diskrepair.md).
 *
 * The root block is at sector 2. Behind it is the reserved area with blocks of 1 to 4 KB: directories (DB), anodes (AB) with their index (IB, SB), the map of free blocks (BM, MI), the
 * extension of the root (EX) and the deleted files (DD). An anode is one piece of a file: blocks, first block, next anode. PFS writes a changed block to a new place, and the old one stays
 * until its place is needed: that is where a lost block can come back from. */
enum { P_SPLIT = 2, P_DIREXT = 4, P_SIZE = 16, P_EXT = 32, P_SUPER = 128, P_SUPERDEL = 256, P_LARGE = 2048, P_INDEXED = 8192 };
enum { AB = 0x4142, BM = 0x424d, DB = 0x4442, DD = 0x4444, EX = 0x4558, IB = 0x4942, MI = 0x4d49, SB = 0x5342 };
enum { P_FILE = -3, P_LFILE = -4, P_ROLL = -16, P_DIR = 2, P_SOFT = 3, P_LDIR = 4 };
#define ANY (~0UL)
#define BADNUM (~0UL)
static struct { ULONG type, opt, rbs, rc, first, last, cluster, size, nper, iper; } P;
static Block R;                                 /* the root block */
static ULONG *pX, *pD, *pA, *pI, *pS, *pT, *pM; static ULONG pabat;     /* buffers for one reserved block each; pA: the anode block with the number pabat */
static ULONG *abk, nab; static UBYTE *taken, *isdirn, *refd, *rmap; static ULONG ntaken; static BOOL pagain, rknown, settled;
static ULONG aix(ULONG n) { ULONG q, o; if (P.opt & P_SPLIT) q = n >> 16, o = n & 0xffff; else q = n / P.nper, o = n % P.nper; return q < nab && abk[q] && o < P.nper ? q * P.nper + o : BADNUM; }
static ULONG anr(ULONG i) { return P.opt & P_SPLIT ? i / P.nper << 16 | i % P.nper : i; }
static BOOL ab(ULONG q) { if (pabat != q) { pabat = q; getn(abk[q], P.rc, pA); } return TRUE; }
static BOOL an(ULONG n, ULONG *a) { ULONG i = aix(n); if (i == BADNUM) return FALSE; ab(i / P.nper); CopyMem((UBYTE *)pA + 16 + i % P.nper * 12, a, 12); return TRUE; }
static void setan(ULONG n, ULONG s, ULONG b, ULONG x) { ULONG i = aix(n), *a; if (i == BADNUM) return; ab(i / P.nper); a = (ULONG *)((UBYTE *)pA + 16 + i % P.nper * 12); a[0] = s; a[1] = b; a[2] = x; putn(abk[pabat], P.rc, pA); }
static BOOL empty(const ULONG *a) { return !a[0] && !a[1] && !a[2]; }
static BOOL take(ULONG n) { ULONG a[3], i = aix(n); if (i == BADNUM || i < 5 || BIT(taken, i) || !an(n, a) || empty(a)) return FALSE; SET(taken, i); return TRUE; }
static void drop(ULONG n) { ULONG i = aix(n); if (i != BADNUM) { setan(n, 0, 0, 0); CLR(taken, i); } }

/* ---- reserved blocks ---- */
static BOOL rplace(ULONG k) { return k >= P.first + P.cluster && k <= P.last && !((k - P.first) % P.rc); }
static BOOL known(ULONG id) { return id == AB || id == BM || id == DB || id == DD || id == EX || id == IB || id == MI || id == SB; }
static BOOL rfreebit(ULONG k) { ULONG i = (k - P.first) / P.rc; return rmap[i >> 3] >> (7 - (i & 7)) & 1; }     /* what the disk's own map says */
static BOOL res(ULONG k, ULONG id, ULONG seq, ULONG *b) { return rplace(k) && !BIT(used, k) && getn(k, P.rc, b) && b[0] >> 16 == id && (seq == ANY || b[2] == seq); }
static ULONG resnew[32], nres;          /* those that were taken: DiskDefrag has to know */
static ULONG ralloc(void)
{
    int pass; ULONG i, n = (P.last + 1 - P.first) / P.rc; Block b;
    for (pass = 0; pass < 3; pass++) for (i = n; i--;) {
        ULONG k = P.first + i * P.rc; if (!rplace(k) || BIT(used, k) || BIT(keep, k) || BIT(unread, k)) continue;
        if (pass < 2 && rknown && !rfreebit(k)) continue;
        if (!pass || pass == 2 && !settled) if (!get(k, b) || known(b[0] >> 16)) continue;
        SET(used, k); if (nres < 32) resnew[nres++] = k; return k;
    }
    if (!full) printf("No room for the repair in the reserved area. COPY can still save the files.\n");
    full = TRUE; return 0;
}
/* all blocks of the reserved area but the directories, when something is missing: the newest one of a kind that is not newer than the root */
static struct Seen { ULONG k, id, seq, stamp; } *pl; static ULONG npl;
static ULONG newest(ULONG id, ULONG seq, ULONG *b)
{
    ULONG i, k, best = 0, stamp = 0; Block h;
    if (!pl) {
        if (!(pl = mem(((P.last + 1 - P.first) / P.rc + 1) * sizeof(*pl)))) return 0;
        for (npl = 0, k = P.first + P.cluster; k <= P.last && !stop(); k += P.rc) if (get(k, h) && known(h[0] >> 16) && h[0] >> 16 != DB) { pl[npl].k = k; pl[npl].id = h[0] >> 16; pl[npl].seq = pl[npl].id == EX ? 0 : h[2]; pl[npl].stamp = pl[npl].id == EX ? h[2] : h[1]; npl++; }
    }
    for (i = 0; i < npl; i++) if (pl[i].id == id && (seq == ANY || pl[i].seq == seq) && pl[i].stamp <= R[2] && pl[i].stamp >= stamp && !BIT(used, pl[i].k)) { best = pl[i].k; stamp = pl[i].stamp; }
    return best && getn(best, P.rc, b) && b[0] >> 16 == id && (seq == ANY || id == EX || b[2] == seq) ? best : 0;
}
static void head(ULONG *b, ULONG id, ULONG seq) { memset(b, 0, P.rbs); b[0] = id << 16; b[1] = R[2]; b[2] = seq; }
static const char *kindof(ULONG id) { return id == AB ? "anode block" : id == IB ? "index of the anodes" : id == SB ? "upper index of the anodes" : id == MI ? "index of the map" : id == BM ? "block of the map" : "block"; }

/* ---- the anodes ---- */
static void grow(ULONG q) { if (q >= nab) { ULONG n = q / P.iper * P.iper + P.iper, *x = mem(n * 4); if (!x) return; if (abk) { CopyMem(abk, x, nab * 4); FreeVec(abk); } abk = x; nab = n; } }
static ULONG index_(ULONG k, ULONG seq)         /* one block of the index; back comes where it is now */
{
    ULONG j; BOOL ch = FALSE;
    if (res(k, IB, seq, pI)) SET(used, k);
    else {
        fault("The %s, block %lu, is damaged: made anew", kindof(IB), k);
        if (!(k = ralloc())) return 0;
        head(pI, IB, seq); for (j = 0; j < P.iper; j++) pI[3 + j] = newest(AB, seq * P.iper + j, pT); ch = TRUE;
    }
    grow(seq * P.iper); if (nomem) return k;
    for (j = 0; j < P.iper; j++) {
        ULONG q = pI[3 + j]; if (!q) continue;
        if (!res(q, AB, seq * P.iper + j, pT)) {
            ULONG x = newest(AB, seq * P.iper + j, pT);
            fault(x ? "%s %lu, block %lu, is damaged: an older copy is in block %lu. Look at the files named below" : "%s %lu, block %lu, is lost", "Anode block", seq * P.iper + j, q, x); pI[3 + j] = q = x; ch = TRUE;
        }
        if (q) SET(used, q); abk[seq * P.iper + j] = q;
    }
    if (ch) putn(k, P.rc, pI); return k;
}
static void anodes(void)
{
    ULONG i, j;
    if (abk) memset(abk, 0, nab * 4); pabat = ~0;
    if (!(P.opt & P_SUPER)) { for (i = 0; i < 99 && !stop(); i++) if (R[29 + i]) { ULONG k = index_(R[29 + i], i); if (k != R[29 + i]) { R[29 + i] = k; putn(2, 1, R); } } }
    else for (i = 0; i < 16 && !stop(); i++) if (pX[16 + i]) {
        ULONG k = pX[16 + i]; BOOL ch = FALSE;
        if (res(k, SB, i, pS)) SET(used, k);
        else { fault("The %s, block %lu, is damaged: made anew", kindof(SB), k); if (!(k = ralloc())) return; head(pS, SB, i); for (j = 0; j < P.iper; j++) pS[3 + j] = newest(IB, i * P.iper + j, pT); pX[16 + i] = k; putn(R[22], P.rc, pX); ch = TRUE; }
        for (j = 0; j < P.iper && !stop(); j++) if (pS[3 + j]) { ULONG q = index_(pS[3 + j], i * P.iper + j); if (q != pS[3 + j]) { pS[3 + j] = q; ch = TRUE; } }
        if (ch) putn(k, P.rc, pS);
    }
    if (nab * P.nper > ntaken) { FreeVec(taken); FreeVec(isdirn); FreeVec(refd); refd = mem(nab * P.nper / 8 + 1); taken = mem(nab * P.nper / 8 + 1); isdirn = mem(nab * P.nper / 8 + 1); ntaken = nab * P.nper; }
    if (nomem) return;
    memset(refd, 0, ntaken / 8 + 1); for (i = 5; i < nab * P.nper; i++) if (abk[i / P.nper]) { ULONG a[3], x; an(anr(i), a); if (a[2] && (x = aix(a[2])) != BADNUM && x != i) SET(refd, x); }
    memset(taken, 0, ntaken / 8 + 1); memset(isdirn, 0, ntaken / 8 + 1); for (i = 0; i < 5; i++) SET(taken, i);
}
static ULONG aalloc(void)       /* a free anode */
{
    ULONG q, i, a[3];
    for (q = 0; q < nab; q++) if (abk[q]) for (i = q ? 0 : 6; i < P.nper; i++) if (!BIT(taken, q * P.nper + i)) { an(anr(q * P.nper + i), a); if (empty(a)) { SET(taken, q * P.nper + i); return anr(q * P.nper + i); } }
    for (q = 0; q < nab; q++) if (!abk[q]) {    /* one more block of them, where the index has room */
        ULONG s = q / P.iper, k = 0; if (P.opt & P_SUPER) { if (pX[16 + s / P.iper] && getn(pX[16 + s / P.iper], P.rc, pS)) k = pS[3 + s % P.iper]; } else k = R[29 + s];
        if (!k || !getn(k, P.rc, pI) || !(i = ralloc())) break;
        head(pT, AB, q); putn(i, P.rc, pT); pI[3 + q % P.iper] = i; putn(k, P.rc, pI); abk[q] = i; SET(taken, q * P.nper); return anr(q * P.nper);
    }
    if (!full) printf("No room for the repair: no free anodes. COPY can still save the files.\n");
    full = TRUE; return 0;
}

/* ---- entries of a directory block ---- 0 length, 1 type, 2 anode, 6 size, 10 date, 16 protection, 17 name; then the comment, and at the end the extra fields, the last one first */
#define NOTE(e) ((e) + 18 + (e)[17])
static ULONG lng(const UBYTE *p) { return (ULONG)p[0] << 24 | (ULONG)p[1] << 16 | p[2] << 8 | p[3]; }
static BOOL entryok(const UBYTE *e, const UBYTE *end)
{
    ULONG l = *e, n, w; BYTE t; if (l < 20 || l & 1 || e + l > end || !e[17] || 19UL + e[17] > l) return FALSE;
    n = 19 + e[17] + *NOTE(e); if (n > l || *NOTE(e) > 79 || !goodname(e + 18, e[17]) || !lng(e + 2)) return FALSE;
    if (P.opt & P_DIREXT) { UWORD f = e[l - 2] << 8 | e[l - 1]; if (f & ~0x7ff) return FALSE; for (w = 2; f; f >>= 1) if (f & 1) w += 2; if (n + w > l) return FALSE; }
    t = e[1]; return t == P_FILE || t == P_DIR || t == P_SOFT || t == P_LFILE || t == P_LDIR || t == P_ROLL;
}
static void extra(const UBYTE *e, UWORD *x)     /* 0 link, 2 uid, 3 gid, 4 protection, 6 virtual size, 8 roll pointer, 10 size */
{
    UWORD f; int i; const UBYTE *p = e + *e - 2; memset(x, 0, 22); if (!(P.opt & P_DIREXT)) return;
    f = p[0] << 8 | p[1]; for (i = 0; i < 11; i++, f >>= 1) if (f & 1) { p -= 2; x[i] = p[0] << 8 | p[1]; }
}
static ULONG entry(UBYTE *to, const UBYTE *from, const char *name, const UWORD *x)      /* like from, but with this name and these fields */
{
    ULONG l = strlen(name), c, n, i; UWORD f = 0; const UBYTE *note = NOTE(from); static UBYTE t[260];
    memset(t, 0, sizeof(t)); CopyMem((APTR)from, t, 18); t[17] = l; CopyMem((APTR)name, t + 18, l); c = *note; if (c > 79) c = 0; if (c) CopyMem((APTR)note, t + 18 + l, c + 1);
    n = (20 + l + c) & ~1;
    if (P.opt & P_DIREXT) { for (i = 11; i--;) if (x[i]) { f |= 1 << i; t[n++] = x[i] >> 8; t[n++] = x[i]; } t[n++] = f >> 8; t[n++] = f; }
    t[0] = n; CopyMem(t, to, n); return n;
}
static ULONG endof(const UBYTE *b) { ULONG at = 20; while (at < P.rbs && b[at]) at += b[at]; return at; }
static void cutout(ULONG k, ULONG off) { UBYTE *b = (UBYTE *)pT; ULONG l, e; getn(k, P.rc, pT); l = b[off]; e = endof(b); if (e > P.rbs) e = P.rbs; memmove(b + off, b + off + l, e - off - l); memset(b + e - l, 0, l); putn(k, P.rc, pT); }
static void newdir(ULONG k, ULONG dir, ULONG up) { memset(pT, 0, P.rbs); pT[0] = (ULONG)DB << 16; pT[1] = R[2]; pT[3] = dir; pT[4] = up; putn(k, P.rc, pT); }
static void insert(ULONG dir, const UBYTE *e)           /* into the first block with room */
{
    ULONG n = dir, a[3], c = 0, k, x, up = 0;
    while (n && c++ < 100000 && an(n, a)) {
        getn(a[1], P.rc, pT); x = endof((UBYTE *)pT); up = pT[4];
        if (x + *e + 2 <= P.rbs) { CopyMem((APTR)e, (UBYTE *)pT + x, *e); putn(a[1], P.rc, pT); return; }
        if (!a[2]) break; n = a[2];
    }
    if (!(k = ralloc()) || !(x = aalloc())) return;
    newdir(k, dir, up); CopyMem((APTR)e, (UBYTE *)pT + 20, *e); putn(k, P.rc, pT); setan(x, 1, k, 0); an(n, a); setan(n, a[0], a[1], x);
}
/* the entry of nd[i]. It may have moved up a little in its block */
static BOOL pentry(ULONG i, UBYTE *e)
{
    static ULONG b[1024]; ULONG at = 20; UBYTE *p = (UBYTE *)b;
    if (peek(nd[i].at, nd[i].off, nd[i].off + 256 > P.rbs ? P.rbs - nd[i].off : 256, e) && lng(e + 2) == nd[i].id && e[1] == (UBYTE)nd[i].type && entryok(e, e + 256)) return TRUE;
    for (getn(nd[i].at, P.rc, b); at < P.rbs && p[at]; at += p[at]) if (entryok(p + at, p + P.rbs) && lng(p + at + 2) == nd[i].id && p[at + 1] == (UBYTE)nd[i].type) { nd[i].off = at; CopyMem(p + at, e, p[at]); return TRUE; }
    return FALSE;
}
static BOOL pinfo(ULONG i, struct Info *x)
{
    static UBYTE e[260]; UWORD f[11];
    if (!pentry(i, e)) { x->name[0] = x->note[0] = 0; return FALSE; }
    extra(e, f); CopyMem(e + 18, x->name, e[17]); x->name[e[17]] = 0; CopyMem(NOTE(e) + 1, x->note, *NOTE(e)); x->note[*NOTE(e)] = 0;
    x->size = lng(e + 6); x->over = P.opt & P_LARGE ? f[10] : 0; x->prot = (ULONG)f[4] << 16 | f[5] | e[16];
    x->date.ds_Days = e[10] << 8 | e[11]; x->date.ds_Minute = e[12] << 8 | e[13]; x->date.ds_Tick = e[14] << 8 | e[15]; return TRUE;
}
static BOOL peach(ULONG i, BOOL (*f)(ULONG, ULONG))
{
    ULONG n = nd[i].id, a[3], c = 0; UBYTE e[260]; UWORD x[11];
    if (nd[i].type == P_LFILE) { if (!pentry(i, e)) return FALSE; extra(e, x); n = (ULONG)x[0] << 16 | x[1]; }
    while (n && c++ < total && an(n, a)) { if (a[0] && !f(a[1], a[0])) return FALSE; n = a[2]; }
    return !n;
}
static void change(ULONG i, const char *name, const UWORD *x, const ULONG *size)       /* rewrites an entry: it may get another place */
{
    static UBYTE e[260], n[260]; char s[110];
    if (!pentry(i, e)) return;
    if (!name) { CopyMem(e + 18, s, e[17]); s[e[17]] = 0; name = s; }
    if (size) { e[6] = *size >> 24; e[7] = *size >> 16; e[8] = *size >> 8; e[9] = *size; }
    entry(n, e, name, x);
    if (*n == *e) { getn(nd[i].at, P.rc, pT); CopyMem(n, (UBYTE *)pT + nd[i].off, *n); putn(nd[i].at, P.rc, pT); return; }
    cutout(nd[i].at, nd[i].off); insert(nd[nd[i].up].id, n); pagain = TRUE;
}
static BOOL there(ULONG dir, const char *name, ULONG *id)       /* in a drawer, by its anode */
{
    ULONG n = dir, a[3], at, c = 0; UBYTE *p = (UBYTE *)pM; char s[110];
    while (n && c++ < 100000 && an(n, a)) { getn(a[1], P.rc, pM); for (at = 20; at < P.rbs && p[at]; at += p[at]) { CopyMem(p + at + 18, s, p[at + 17]); s[p[at + 17]] = 0; if (samename((UBYTE *)s, (UBYTE *)name)) { if (id) *id = p[at + 1] == P_DIR ? lng(p + at + 2) : 0; return TRUE; } } n = a[2]; }
    return FALSE;
}
static void freename(ULONG dir, const char *name, char *to)     /* one that is not there yet */
{
    ULONG i; int l = strlen(name); if (l > 30) l = 30; memcpy(to, name, l); to[l] = 0;
    for (i = 1; there(dir, to, 0) && i < 100000; i++) { char t[12]; int m = l; sprintf(t, "~%lu", i); if (m + strlen(t) > 30) m = 30 - strlen(t); memcpy(to, name, m); strcpy(to + m, t); }
}
static void rename2(ULONG i) { static UBYTE e[260]; UWORD x[11]; char s[110], t[40]; if (!pentry(i, e)) return; extra(e, x); CopyMem(e + 18, s, e[17]); s[e[17]] = 0; freename(nd[nd[i].up].id, s, t); change(i, t, x, 0); pagain = TRUE; }

/* ---- the tree ---- */
static ULONG length(ULONG n) { ULONG a[3], c = 0, have = 0; while (n && c++ < total && an(n, a)) { have += a[0]; n = a[2]; } return have; }
static ULONG blocksof(const UBYTE *e) { UWORD x[11]; ULONG size = lng(e + 6), n = (size >> 9) + ((size & 511) != 0); if (P.opt & P_LARGE) { extra(e, x); n += (ULONG)x[10] << 23; } return n; }
/* does the anode of an entry look like that of a drawer, or of a file? If not, it is the number that is wrong, and what is behind it belongs to somebody else */
static BOOL fits(const UBYTE *e)
{
    ULONG n = lng(e + 2), a[3], i = aix(n); BYTE t = e[1]; if (t == P_LFILE || t == P_LDIR) return TRUE; if (i == BADNUM || !an(n, a)) return FALSE;
    if (t == P_DIR) return a[0] == 1 && rplace(a[1]) && !BIT(refd, i);
    if (a[0] && a[1] <= P.last) return FALSE; return !BIT(refd, i) || length(n) == blocksof(e);
}
static void removed(const UBYTE *e, ULONG i, const char *why) { char s[110]; CopyMem((APTR)(e + 18), s, e[17]); s[e[17]] = 0; fault("%s: \"%s\" %s, taken out", npath(i), s, why); }
static void pdir(ULONG i)
{
    ULONG D = nd[i].id, up = nd[i].up == TOP ? 0 : nd[nd[i].up].id, prev = 0, n = D, a[3], p[3], from = nnd, l; UBYTE *b = (UBYTE *)pD;
    if (aix(D) != BADNUM) SET(isdirn, aix(D));
    while (n && !stop()) {
        ULONG at = 20; BOOL ch = FALSE;
        if (!an(n, a) || prev && !take(n)) { fault("%s: the chain of its directory blocks is broken", npath(i)); an(prev, p); setan(prev, p[0], p[1], 0); break; }
        if (a[0] != 1 || !res(a[1], DB, ANY, pD) || pD[3] != D) {
            fault("%s: directory block %lu is damaged", npath(i), a[1]); pagain = TRUE;
            if (prev) { an(prev, p); setan(prev, p[0], p[1], a[2]); drop(n); n = a[2]; continue; }
            if (a[2] && an(a[2], p) && take(a[2])) { l = a[2]; setan(n, p[0], p[1], p[2]); drop(l); continue; }
            if (!(l = ralloc())) return;
            newdir(l, D, up); CLR(used, l); setan(n, 1, l, 0); continue;
        }
        SET(used, a[1]);
        if (pD[4] != up) { fault("%s: wrong drawer number %lu", npath(i), pD[4]); pD[4] = up; ch = TRUE; }
        while (at < P.rbs && b[at]) {
            UBYTE *e = b + at; const char *why = 0;
            if (!entryok(e, b + P.rbs)) {       /* where does it go on? */
                ULONG q, z; for (q = at + 2; q + 20 < P.rbs; q += 2) { for (z = q; z < P.rbs && b[z] && entryok(b + z, b + P.rbs); z += b[z]); if (z > q && (z >= P.rbs || !b[z])) break; }
                fault("%s: damaged entries in directory block %lu, taken out", npath(i), a[1]); ch = TRUE; pagain = TRUE;
                if (q + 20 >= P.rbs) { memset(e, 0, P.rbs - at); break; }
                memmove(e, b + q, P.rbs - q); memset(b + P.rbs - (q - at), 0, q - at); continue;
            }
            if (!fits(e)) why = "has the number of something else"; else if (!take(lng(e + 2))) why = "belongs to another entry or has lost its anode";
            if (why) { removed(e, i, why); l = *e; memmove(e, e + l, P.rbs - at - l); memset(b + P.rbs - l, 0, l); ch = TRUE; pagain = TRUE; continue; }
            addnode(lng(e + 2), i, a[1], at, (BYTE)e[1]); at += *e;
        }
        if (ch) putn(a[1], P.rc, pD);
        prev = n; n = a[2];
    }
    twice(from, rename2);
}

/* ---- files ---- */
static BOOL mainfree(ULONG k, ULONG n) { ULONG i; for (i = 0; i < n; i++) if (BIT(used, k + i)) return FALSE; return TRUE; }
static ULONG mainalloc(ULONG n) { ULONG k, r = 0; for (k = P.last + 1; k < P.size; k++) { r = BIT(used, k) || BIT(unread, k) ? 0 : r + 1; if (r == n) { for (r = 0; r < n; r++) SET(used, k - r); return k + 1 - n; } } return 0; }
struct Twin { struct Twin *next; ULONG n, node; }; static struct Twin *twins;
static ULONG chain(ULONG first_, ULONG i, ULONG need)   /* the blocks of a file; what cannot be right is cut off */
{
    ULONG n = first_, prev = 0, a[3], p[3], have = 0;
    while (n && !stop()) {
        BOOL bad = FALSE;
        if (prev && !take(n)) bad = TRUE;
        an(n, a);
        if (!bad && a[0] && !(a[1] > P.last && a[1] < P.size && a[0] <= P.size - a[1])) { if (prev) drop(n); else { setan(n, 0, ~0UL, 0); } bad = TRUE; }
        if (bad) { fault("%s: a piece of it is lost or outside, the file ends before it", npath(i)); if (prev) { an(prev, p); setan(prev, p[0], p[1], 0); } break; }
        if (!mainfree(a[1], a[0]) && have < need && have + a[0] > need && !a[2]) { fault("%s: a piece of it is too long", npath(i)); a[0] = need - have; setan(n, a[0], a[1], 0); }
        if (!mainfree(a[1], a[0])) { struct Twin *t = mem(sizeof(*t)); if (!t) return 0; t->n = n; t->node = i; t->next = twins; twins = t; }
        else { ULONG j; for (j = 0; j < a[0]; j++) SET(used, a[1] + j); }
        have += a[0]; prev = n; n = a[2];
    }
    return have;
}
static void pfile(ULONG i, BOOL later)  /* first those whose blocks and length agree: they are more likely to be right about what is theirs */
{
    static UBYTE e[260]; UWORD x[11]; ULONG have, size, need; if (!pentry(i, e)) return; need = blocksof(e); if (!later && length(nd[i].id) != need) { nd[i].flags |= 1; return; }
    have = chain(nd[i].id, i, need); if (stop() || !pentry(i, e)) return; extra(e, x); size = lng(e + 6);
    if (have == need) return;
    fault("%s: blocks for %lu KB, but the length is %lu bytes: length changed", npath(i), (have + 1) / 2, size);
    size = have << 9; if (P.opt & P_LARGE) x[10] = have >> 23; change(i, 0, x, &size);
}
static void ptwins(void)        /* blocks that two have: the second one gets a copy */
{
    struct Twin *t; ULONG a[3], k, j, p[3], n; Block b;
    while ((t = twins)) {
        twins = t->next;
        if (!stop() && an(t->n, a)) {
            if (a[0] < AvailMem(MEMF_ANY) / 2048 && (k = mainalloc(a[0]))) { fault("%s: %lu of its blocks also belong to something else: they were copied, look at its contents", npath(t->node), a[0]); for (j = 0; j < a[0]; j++) { get(a[1] + j, b); put(k + j, b, -1); } setan(t->n, a[0], k, a[2]); }
            else {
                fault("%s: %lu of its blocks also belong to something else, and there is no room for a copy: the file ends before them", npath(t->node), a[0]);
                if (t->n == nd[t->node].id) setan(t->n, 0, ~0UL, 0); else for (n = nd[t->node].id; an(n, p) && p[2]; n = p[2]) if (p[2] == t->n) { setan(n, p[0], p[1], 0); break; }
                pagain = TRUE;
            }
        }
        FreeVec(t);
    }
}
static void deldir(void)        /* the files that can still be undeleted: only their anodes belong to them */
{
    ULONG i, n = pX[13] & 0xffff, j, a[3]; UBYTE *b = (UBYTE *)pD;
    if (!(P.opt & P_SUPERDEL) || !(P.opt & P_EXT)) { if (R[20] && res(R[20], DD, ANY, pD)) SET(used, R[20]); return; }
    if (n > 32) { fault("The number of blocks with deleted files is wrong"); for (n = 0; n < 32 && pX[36 + n]; n++); pX[13] = (pX[13] & 0xffff0000) | n; putn(R[22], P.rc, pX); }
    for (i = 0; i < n && !stop(); i++) {
        ULONG k = pX[36 + i]; BOOL ch = FALSE;
        if (!res(k, DD, i, pD)) { fault("The list of deleted files is damaged in block %lu: emptied", k); if (!(k = ralloc())) return; head(pD, DD, i); memcpy((UBYTE *)pD + 22, pX + 33, 10); pX[36 + i] = k; putn(R[22], P.rc, pX); ch = TRUE; }
        SET(used, k);
        for (j = 0; j < (P.rbs - 32) / 32; j++) { ULONG *e = (ULONG *)(b + 32 + j * 32), q = *e, c = 0; if (!q) continue; if (!take(q)) { fault("A deleted file has lost its anode: it cannot be undeleted"); *e = 0; ch = TRUE; continue; } while (an(q, a) && a[2] && c++ < total) { if (!take(a[2])) { setan(q, a[0], a[1], 0); fault("A deleted file has lost a piece"); break; } q = a[2]; } }
        if (ch) putn(k, P.rc, pD);
    }
}

/* ---- what belongs to nothing ---- */
static ULONG recovered(void)    /* the drawer "Recovered" */
{
    static const UBYTE blank[20] = { 0, P_DIR }; UBYTE e[260], t[32]; UWORD x[11] = { 0 }; ULONG id = 0, k; struct DateStamp d; char s[40];
    if (there(5, "Recovered", &id) && id) return id;
    if (!(k = ralloc()) || !(id = aalloc())) return 0;
    newdir(k, id, 5); setan(id, 1, k, 0); SET(isdirn, aix(id)); freename(5, "Recovered", s); DateStamp(&d);
    CopyMem((APTR)blank, t, 20); t[2] = id >> 24; t[3] = id >> 16; t[4] = id >> 8; t[5] = id; t[10] = d.ds_Days >> 8; t[11] = d.ds_Days; t[12] = d.ds_Minute >> 8; t[13] = d.ds_Minute; t[14] = d.ds_Tick >> 8; t[15] = d.ds_Tick;
    entry(e, t, s, x); insert(5, e); return id;
}
static BOOL alive(ULONG dir) { ULONG i = aix(dir); return i != BADNUM && BIT(isdirn, i); }
struct Lost { ULONG n, k, stamp; UWORD off; BOOL dir; };
#define MOSTLOST 2000
static BOOL plost(void)
{
    static UBYTE e[260], o[260]; ULONG i, m = nab * P.nper, nl = 0, junk = 0, a[3], c, k, D, n; UBYTE *ref; struct Lost *l; UWORD x[11]; BOOL any = FALSE; char s[110], t[40];
    if (!(ref = mem(m / 8 + 1))) return FALSE;
    if (!(l = mem(MOSTLOST * sizeof(*l)))) { FreeVec(ref); return FALSE; }
    for (i = 6; i < m && !stop(); i++) if (abk[i / P.nper] && !BIT(taken, i)) { an(anr(i), a); if (!empty(a) && a[2] && aix(a[2]) != BADNUM && aix(a[2]) != i) SET(ref, aix(a[2])); }
    for (i = 6; i < m && !stop() && nl < MOSTLOST; i++) if (abk[i / P.nper] && !BIT(taken, i) && !BIT(ref, i)) {
        an(anr(i), a); if (empty(a)) continue;
        if (a[0] == 1 && res(a[1], DB, ANY, pD)) { if (pD[3] != anr(i)) { setan(anr(i), 0, 0, 0); junk++; any = TRUE; continue; } l[nl].dir = TRUE; }
        else if (!a[0] || !(a[1] > P.last && a[1] < P.size && a[0] <= P.size - a[1]) || !mainfree(a[1], a[0])) { setan(anr(i), 0, 0, 0); junk++; any = TRUE; continue; }     /* what comes behind it is a head the next time */
        l[nl++].n = anr(i);
    }
    if (junk) fault("%lu anodes in use belong to nothing: freed", junk);
    if (nl) for (k = P.first + P.cluster; k <= P.last && !stop(); k += P.rc) {         /* older directory blocks may still know their names */
        ULONG at = 20; UBYTE *b = (UBYTE *)pD; Block h;
        if (BIT(used, k) || !get(k, h) || h[0] >> 16 != DB || h[1] > R[2]) continue;
        for (getn(k, P.rc, pD); at < P.rbs && b[at] && entryok(b + at, b + P.rbs); at += b[at]) {
            ULONG q = lng(b + at + 2), lo = 0, hi = nl; i = aix(q); if (i == BADNUM || BIT(taken, i) || BIT(ref, i)) continue;
            while (lo < hi) { ULONG mid = (lo + hi) / 2; if (aix(l[mid].n) < i) lo = mid + 1; else hi = mid; }
            if (lo < nl && l[lo].n == q && l[lo].dir == (b[at + 1] == P_DIR) && (BYTE)b[at + 1] != P_LFILE && (BYTE)b[at + 1] != P_LDIR && pD[1] >= l[lo].stamp) { l[lo].stamp = pD[1]; l[lo].k = k; l[lo].off = at; }
        }
    }
    for (i = 0; i < nl && !stop(); i++) {
        n = l[i].n; if (BIT(taken, aix(n))) continue;
        memset(e, 0, sizeof(e)); memset(x, 0, sizeof(x)); D = 0;
        if (l[i].k) { getn(l[i].k, P.rc, pD); CopyMem((UBYTE *)pD + l[i].off, e, ((UBYTE *)pD)[l[i].off]); extra(e, x); x[0] = x[1] = 0; D = pD[3]; CopyMem(e + 18, s, e[17]); s[e[17]] = 0; }
        else { struct DateStamp d; DateStamp(&d); e[1] = l[i].dir ? P_DIR : P_FILE; e[2] = n >> 24; e[3] = n >> 16; e[4] = n >> 8; e[5] = n; e[10] = d.ds_Days >> 8; e[11] = d.ds_Days; e[12] = d.ds_Minute >> 8; e[13] = d.ds_Minute; sprintf(s, l[i].dir ? "drawer-%lu" : "file-%lu", n); }
        if (!l[i].dir) {
            ULONG size; c = length(n); if (c != blocksof(e)) { size = c << 9; e[6] = size >> 24; e[7] = size >> 16; e[8] = size >> 8; e[9] = size; if (P.opt & P_LARGE) x[10] = c >> 23; }
        }
        SET(taken, aix(n));                     /* aalloc() must not take it */
        if (!alive(D)) D = recovered(); if (!D) break;
        freename(D, s, t); entry(o, e, t, x); insert(D, o); any = TRUE;
        fault("%s \"%s\" was in no drawer, brought back%s", l[i].dir ? "The drawer" : "The file", t, l[i].k ? "" : " with a new name, into \"Recovered\"");
    }
    FreeVec(l); FreeVec(ref); if (any) return TRUE;
    /* directory blocks in use that hang nowhere */
    if (rknown) for (n = 0, c = 0; n < 2 && !any; n++) for (k = P.first + P.cluster; k <= P.last && !stop(); k += P.rc) {
        Block h; UBYTE *b = (UBYTE *)pD; ULONG q, z = 0;
        if (BIT(used, k) || rfreebit(k) || !res(k, DB, ANY, pD) || pD[1] > R[2] || !entryok(b + 20, b + P.rbs)) continue;
        D = pD[3]; get(k, h);
        if (alive(D)) {
            SET(used, k); if (!(q = aalloc())) break;
            for (z = D, c = 0; an(z, a) && a[2] && c++ < total; z = a[2]);
            setan(q, 1, k, 0); setan(z, a[0], a[1], q); any = TRUE; fault("Directory block %lu was not in the chain of its drawer, brought back", k); continue;
        }
        if (!n && pD[4] && !alive(pD[4])) continue;     /* first those whose drawer is there */
        SET(used, k); i = aix(D); if (i == BADNUM || BIT(taken, i)) { if (!(D = aalloc())) break; pD[3] = D; putn(k, P.rc, pD); } else SET(taken, i);
        setan(D, 1, k, 0); SET(isdirn, aix(D)); any = TRUE;
        memset(e, 0, sizeof(e)); memset(x, 0, sizeof(x)); e[1] = P_DIR; e[2] = D >> 24; e[3] = D >> 16; e[4] = D >> 8; e[5] = D; sprintf(s, "drawer-%lu", D); if (!(z = recovered())) break;
        freename(z, s, t); entry(o, e, t, x); insert(z, o); fault("A drawer that was in no other one, brought back as \"Recovered/%s\"", t); if (n) break;
    }
    return any;
}

/* ---- hard links: the anode of the link is (drawer of the file, drawer of the link, next link); the file knows the first one, the link knows the file ---- */
static BOOL plinks(void)
{
    static UBYTE e[260]; UWORD x[11]; ULONG i, j, n = 0, a[3], k; struct { ULONG node, to; } *l = 0; BOOL again = FALSE;
    for (i = 0; i < nnd; i++) if (nd[i].type == P_LFILE || nd[i].type == P_LDIR) n++;
    if (n && !(l = mem(n * sizeof(*l)))) return FALSE;
    for (i = n = 0; i < nnd && !stop(); i++) if (nd[i].type == P_LFILE || nd[i].type == P_LDIR) {
        if (!pentry(i, e)) continue; extra(e, x); k = (ULONG)x[0] << 16 | x[1];
        for (j = 0; j < nnd && !(nd[j].id == k && nd[j].type == (nd[i].type == P_LFILE ? P_FILE : P_DIR)); j++);
        if (j == nnd || nd[j].up == TOP) { fault("%s: link to something that is gone, taken out", npath(i)); cutout(nd[i].at, nd[i].off); drop(nd[i].id); again = TRUE; continue; }
        l[n].node = i; l[n++].to = j;
    }
    if (!again) for (i = 1; i < nnd && !stop() && !again; i++) if (nd[i].type == P_FILE || nd[i].type == P_DIR) {
        ULONG want = 0, c = 0, first_ = 0, q; BOOL bad = FALSE;
        for (j = 0; j < n; j++) if (l[j].to == i) want++;
        if (!pentry(i, e)) continue; extra(e, x); k = q = (ULONG)x[0] << 16 | x[1]; if (!k && !want) continue;
        for (; k && !bad; k = a[2]) { for (j = 0; j < n && !(l[j].to == i && nd[l[j].node].id == k); j++); if (j == n || ++c > want || !an(k, a) || a[0] != nd[nd[i].up].id || a[1] != nd[nd[l[j].node].up].id) bad = TRUE; }
        if (!bad && c == want) continue;
        fault("%s: the chain of its links is wrong", npath(i));
        for (j = 0; j < n; j++) if (l[j].to == i) { setan(nd[l[j].node].id, nd[nd[i].up].id, nd[nd[l[j].node].up].id, first_); first_ = nd[l[j].node].id; }
        if (first_ != q) { x[0] = first_ >> 16; x[1] = first_; change(i, 0, x, 0); again = pagain; }
    }
    if (l) FreeVec(l);
    return again;
}

/* ---- the maps ---- */
static void pmaps(void)
{
    ULONG per = P.iper * 32, n = (P.size - P.last - 1 + per - 1) / per, i, j, k, z, isfree = 0, isused = 0, count = 0, q; UBYTE *w = (UBYTE *)pD, *m = (UBYTE *)pT; BOOL ch;
    for (i = 0; i * P.iper < n && !stop(); i++) {
        ch = FALSE; k = R[24 + i];
        if (res(k, MI, i, pI)) SET(used, k); else { fault("The %s, block %lu, is damaged: made anew", kindof(MI), k); if (!(k = ralloc())) return; head(pI, MI, i); R[24 + i] = k; putn(2, 1, R); ch = TRUE; }
        for (j = 0; j < P.iper && i * P.iper + j < n; j++) {
            ULONG seq = i * P.iper + j; BOOL new = FALSE; q = pI[3 + j];
            if (res(q, BM, seq, pT)) SET(used, q); else { if (!ch) fault("A %s, block %lu, is damaged: made anew", kindof(BM), q); if (!(q = ralloc())) return; pI[3 + j] = q; ch = TRUE; new = TRUE; head(pT, BM, seq); }
            CopyMem(pT, pD, 12); memset(pD + 3, 0, P.rbs - 12);
            for (z = 0; z < per && (k = P.last + 1 + seq * per + z) < P.size; z++) {
                BOOL f, o; if (!(z & 7) && k + 8 <= P.size) { UBYTE x = ~rev[eight(used, k)], y = m[12 + (z >> 3)]; w[12 + (z >> 3)] = x; count += ones[x]; if (!new) { isused += ones[x & ~y & 255]; isfree += ones[y & ~x & 255]; } z += 7; continue; }
                f = !BIT(used, k); o = m[12 + (z >> 3)] >> (7 - (z & 7)) & 1;
                if (f) { w[12 + (z >> 3)] |= 0x80 >> (z & 7); count++; } if (!new) { if (f && !o) isused++; if (!f && o) isfree++; }
            }
            if (new || memcmp(pD, pT, P.rbs)) putn(q, P.rc, pD);
        }
        if (ch) putn(R[24 + i], P.rc, pI);
    }
    if (stop()) return;
    if (isfree) fault("%lu blocks in use are marked as free", isfree);
    if (isused) fault("%lu free blocks are marked as in use", isused);
    if (R[17] != count) { fault("The number of free blocks is %lu, not %lu", count, R[17]); R[17] = count; }
    /* the reserved area. At last: until here blocks of it were taken */
    for (i = 0; i < P.cluster / P.rc; i++) SET(used, P.first + i * P.rc);
    {
        ULONG *b = mem(P.cluster * 512), nr = (P.last + 1 - P.first) / P.rc; UBYTE *r = (UBYTE *)b + 512; if (!b) return; getn(P.first, P.cluster, b); count = isfree = isused = 0; ch = FALSE;
        if (b[128] >> 16 != BM) { fault("The map of the reserved area is damaged, made anew"); memset(r, 0, P.cluster * 512 - 512); b[128] = (ULONG)BM << 16; ch = TRUE; }
        for (i = 0; i < nr; i++) { BOOL f = !BIT(used, P.first + i * P.rc), o = r[12 + (i >> 3)] >> (7 - (i & 7)) & 1; count += f; if (f == o) continue; if (f) { isused++; r[12 + (i >> 3)] |= 0x80 >> (i & 7); } else { isfree++; r[12 + (i >> 3)] &= ~(0x80 >> (i & 7)); } }
        if (!ch && isfree) fault("%lu reserved blocks in use are marked as free", isfree);
        if (!ch && isused) fault("%lu free reserved blocks are marked as in use", isused);
        CopyMem(R, b, 512); if (b[15] != count) { fault("The number of free reserved blocks is %lu, not %lu", count, b[15]); R[15] = b[15] = count; }
        putn(P.first, P.cluster, b); FreeVec(b);
    }
}

/* ---- the root and all of it ---- */
static BOOL pfsid(ULONG t) { return t >> 8 == 0x504653 || t >> 8 == 0x414653 || t >> 16 == 0x6d75 && (t >> 8 & 255) != 'F'; }
static BOOL sane(const ULONG *b)        /* the numbers of the reserved area: all the rest can be put right */
{
    ULONG rbs = b[16] >> 16, rc = rbs / 512, cl = b[16] & 0xffff, last_ = b[13], n;
    if (rbs != 1024 && rbs != 2048 && rbs != 4096 || b[14] != 2 || last_ <= 2 || last_ >= total || (last_ - 1) % rc || cl < rc || cl % rc || cl > 521 || cl >= last_) return FALSE;
    n = 12 + ((last_ - 1) / rc + 7) / 8; return n <= (cl - 1) * 512UL && n + 1024 + rbs > (cl - 1) * 512UL;
}
static BOOL proot(void)         /* FALSE: this is no PFS disk, or not one that can be worked on */
{
    Block b; ULONG k, rc, n, i, j, high, top = 0, low = ~0, stamp = 0, t, *w; struct DateStamp d; UBYTE *r; static const char *no = "PFS: the root block is gone, and there is too little left to make it anew\n";
    get(0, b); t = b[0];
    if (get(2, R) && sane(R)) {
        BOOL ch = FALSE; ULONG ext = 0, sup = 0;
        if (!pfsid(R[0])) { fault("The root does not say what kind of disk this is"); R[0] = pfsid(t) ? t : 0x50465301; ch = TRUE; }
        if (R[0] == 0x50465303 && R[1] & P_INDEXED) goto ok;
        if (get(R[22], b) && R[22] <= R[13] && b[0] >> 16 == EX) { ext = P_EXT; for (i = 0; i < 16; i++) { ULONG x[1]; if (peek(R[22], 64 + i * 4, 4, x) && *x && *x <= R[13] && get(*x, b) && b[0] >> 16 == SB) sup = P_SUPER; } }
        if ((R[1] & ~0x3fffUL) || (R[1] & 7) != 7 || R[1] & P_INDEXED || ext && !(R[1] & P_EXT) || sup && !(R[1] & P_SUPER)) {
            fault("The options in the root are damaged: %lx", R[1]); R[1] = (R[0] & 255) == 2 ? 0x7ff | P_SUPER : 0x75f | ext | P_SUPERDEL; if (sup) R[1] |= P_SUPER; else R[1] &= ~P_SUPER; if (!ext) R[1] &= ~P_SUPERDEL; ch = TRUE;
        }
        if (P_SIZE & R[1] && R[21] != total) { fault("The root says that the disk has %lu blocks", R[21]); R[21] = total; ch = TRUE; }
        if (ch) putn(2, 1, R);
        goto ok;
    }
    fault("The root block is gone: made anew, the name of the disk is \"Repaired\"");
    for (rc = 8; rc >= 2; rc /= 2) { for (n = i = 0, k = 4; k < total && k < 40000 && !stop(); k++) if (get(k, b) && known(b[0] >> 16) && !(b[0] & 0xffff) && b[1] < 0x10000000 && (b[0] >> 16 == EX || b[1])) { n++; if ((k - 2) % rc) i++; } if (n > 3 && i * 50 < n) break; }
    if (rc < 2) { printf(no); return FALSE; }
    /* no more reserved blocks than this; how many there are says their map: usually the last ones are free */
    for (n = 32, j = 2048; j && j / 2 < total; j <<= 1) n += n * (j >= 512UL * 2048 ? 10 : 14) / 16;
    n = (n / (rc / 2) + 31) & ~31; while (1 + n * rc >= total) n -= 32;
    get(3, b); for (high = i = 0, k = b[0] >> 16 == BM ? 3 : total; k < 3 + (12 + n / 8 + 511) / 512 && get(k, b) && ((k - 2) % rc || !known(b[0] >> 16)); k++) for (r = (UBYTE *)b, j = k == 3 ? 12 : 0; j < 512; j++, i += 8) if (r[j]) high = i + 8;
    high = (high + 31) & ~31; if (high > n) high = 0;
    memset(R, 0, 512); R[2] = ~0; P.first = 2; P.last = 1 + n * rc; P.cluster = P.rc = rc; P.rbs = rc * 512; P.iper = P.rbs / 4 - 3; P.nper = (P.rbs - 16) / 12; memset(used, 0, bytes);
    if (!(w = mem(4096))) return FALSE;
    k = newest(EX, ANY, w); if (nomem) { FreeVec(w); return FALSE; }
    R[14] = 2; R[21] = total; R[0] = pfsid(t) ? t : 0x50465301; R[1] = 0x65f; if (k) { R[22] = k; R[1] |= P_EXT; if (w[13] & 0xffff) R[1] |= P_SUPERDEL; }
    for (i = j = 0; i < npl; i++) { if (pl[i].stamp > stamp) stamp = pl[i].stamp; if (pl[i].k > top) top = pl[i].k; if (pl[i].id == SB) R[1] |= P_SUPER; if (pl[i].id == AB) j++; }
    for (k = 2 + rc; k <= P.last; k += rc) if (get(k, b) && b[0] >> 16 == DB && k > top) top = k;
    if (!j) { FreeVec(w); printf(no); return FALSE; }
    for (i = 0; i < npl; i++) if (pl[i].id == AB && newest(AB, pl[i].seq, w) == pl[i].k) for (j = 0; j < P.nper; j++) { ULONG *a = (ULONG *)((UBYTE *)w + 16 + j * 12); if (a[0] && a[1] > top && a[1] < low) low = a[1]; }        /* where the files begin */
    if (!high || 1 + high * rc < top || 1 + high * rc >= low) { high = ((top - 1) / rc + 32) & ~31; if (1 + high * rc >= low) { FreeVec(w); printf(no); return FALSE; } }
    R[13] = 1 + high * rc; for (n = 1, i = 125; i < high / 32; i += 256) n++; n = (n * 2 + rc - 1) / rc * rc; R[16] = rc * 512 << 16 | n; P.cluster = n;
    if (R[1] & P_SUPER) R[0] = (R[0] & ~255) | 2; else for (i = 0; i < 99; i++) R[29 + i] = newest(IB, i, w);
    for (i = 0; i < (R[1] & P_SUPER ? 104 : 5); i++) R[24 + i] = newest(MI, i, w);
    FreeVec(w); R[2] = stamp; DateStamp(&d); R[3] = d.ds_Days << 16 | d.ds_Minute; R[4] = d.ds_Tick << 16 | 0xf0; strcpy((char *)R + 20, "\010Repaired"); if (total > 20000) R[18] = total / 20;
    if (!sane(R)) { printf(no); return FALSE; }
    FreeVec(pl); pl = 0; putn(2, 1, R);
ok:
    P.type = R[0]; P.opt = R[1]; P.rbs = R[16] >> 16; P.rc = P.rbs / 512; P.cluster = R[16] & 0xffff; P.first = R[14]; P.last = R[13]; P.size = total; P.nper = (P.rbs - 16) / 12; P.iper = P.rbs / 4 - 3;
    if (P.opt & P_INDEXED) { printf("PFS with indexed drawers (PFS\\3): not yet\n"); return FALSE; }
    return TRUE;
}
static void prun(void)
{
    ULONG i, *b; int turn = 0; Block h;
    if (!proot()) { full = TRUE; return; }
    if (!get(0, h) || !pfsid(h[0])) { fault("The boot block does not say what kind of disk this is"); h[0] = P.type; put(0, h, -1); }
    if (!pD) { pX = mem(4096); pD = mem(4096); pA = mem(4096); pI = mem(4096); pS = mem(4096); pT = mem(4096); pM = mem(4096); if (nomem) return; }
    if (((UBYTE *)R)[20] > 31 || !goodname((UBYTE *)R + 21, ((UBYTE *)R)[20])) { fault("The disk has no proper name: \"Repaired\""); memset((UBYTE *)R + 20, 0, 32); strcpy((char *)R + 20, "\010Repaired"); putn(2, 1, R); }
    if (!(b = mem(P.cluster * 512))) return; FreeVec(rmap); rmap = (UBYTE *)b;
    getn(P.first, P.cluster, b); rknown = b[128] >> 16 == BM; memmove(b, (UBYTE *)b + 524, P.cluster * 512 - 524);
    do {
        pagain = FALSE; settled = FALSE; memset(used, 0, bytes); memset(keep, 0, bytes); nnd = 0; twins = 0;
        for (i = 0; i < P.cluster; i += P.rc) SET(used, P.first + i);
        memset(pX, 0, P.rbs);
        if (P.opt & P_EXT) {
            ULONG k = R[22]; if (res(k, EX, ANY, pX)) SET(used, k);
            else { fault("The extension of the root, block %lu, is damaged", k); if (!(k = newest(EX, ANY, pX))) { if (!(k = ralloc())) return; memset(pX, 0, P.rbs); pX[0] = (ULONG)EX << 16; pX[2] = R[2]; pX[3] = 0x50013; pX[14] = 32UL << 16; for (i = 0; i < 16 && P.opt & P_SUPER; i++) pX[16 + i] = newest(SB, i, pT); }
                   SET(used, k); R[22] = k; putn(2, 1, R); putn(k, P.rc, pX); }
            if (pX[7]) { fault("An operation was not finished when the disk was used last"); pX[7] = pX[8] = pX[9] = pX[10] = 0; putn(R[22], P.rc, pX); }
        }
        anodes(); if (stop()) return;
        if (aix(5) == BADNUM) { if (!nab || !abk[0]) { ULONG k = 0, s; fault("The first anodes are gone: made anew"); if (!nab || !(s = P.opt & P_SUPER ? (pX[16] && getn(pX[16], P.rc, pS) ? pS[3] : 0) : R[29]) || !(k = ralloc())) { full = TRUE; return; } head(pT, AB, 0); for (i = 0; i < 5; i++) ((ULONG *)((UBYTE *)pT + 16))[i * 3 + 1] = ~0; putn(k, P.rc, pT); getn(s, P.rc, pI); pI[3] = k; putn(s, P.rc, pI); abk[0] = k; pabat = ~0; } }
        { ULONG a[3]; an(5, a); if (empty(a)) { fault("The anode of the root drawer is empty"); setan(5, 1, 0, 0); } SET(taken, 5); }
        addnode(5, TOP, 0, 0, P_DIR);
        for (i = 0; i < nnd && !stop(); i++) if (nd[i].type == P_DIR) pdir(i);
        settled = TRUE;
        if (!pagain) { for (i = 1; i < nnd && !stop(); i++) if (nd[i].type == P_FILE || nd[i].type == P_SOFT || nd[i].type == P_ROLL) pfile(i, FALSE); for (i = 1; i < nnd && !stop(); i++) if (nd[i].flags & 1) pfile(i, TRUE); ptwins(); if (!pagain && !stop()) deldir(); }
        if (!pagain && !stop() && (plost() || plinks())) pagain = TRUE;
    } while (pagain && !stop() && turn++ < 200);
    if (turn >= 200) { full = TRUE; return; }
    if (!stop()) pmaps();
}
static BOOL psoft(ULONG i, char *to) { struct Info x; ULONG a[3], l; if (!pinfo(i, &x) || !an(nd[i].id, a) || !a[0] || !getn(a[1], 1, pT)) return FALSE; l = x.size > 255 ? 255 : x.size; CopyMem(pT, to, l); to[l] = 0; return TRUE; }
static const struct Other pfs = { "PFS3", prun, pinfo, peach, psoft };
static BOOL ptraces(void)       /* neither boot block nor root: is there something of PFS behind them? */
{
    ULONG k, n = 0; Block b; for (k = 4; k < total && k < 4000 && !stop(); k += 2) if (get(k, b) && known(b[0] >> 16) && !(b[0] & 0xffff) && b[1] < 0x10000000) n++;
    return n > 4;
}
