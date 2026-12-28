/* SPDX-License-Identifier: MPL-2.0 */
/* iffcmp LIBRARY [FROM TO [raw]] - does the same random work with an iffparse.library and prints everything it gives back; tests/ifftest.py compares two of them.
 * evil: negative byte counts too (3.1 writes outside the buffer then). FROM 0: the fixed tests as well. raw: every single stream command, not only what they add up to. */
#include <exec/types.h>
#include <exec/memory.h>
#include <utility/hooks.h>
#include <libraries/iffparse.h>
#include <proto/exec.h>
#define IFFPARSE_BASE_NAME IFFParseBase
struct Library *IFFParseBase = NULL;        /* set, or libnix opens it by itself */
#include <proto/iffparse.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REG(r) __asm(#r)
#define ID(a,b,c,d) MAKE_ID(a,b,c,d)
#define MAXF 6000
static UBYTE file[MAXF + 64], data[4096];
static LONG evil, len, pos, fail, failval, raw, rd, wr, sk, trouble;
static ULONG rnd;
static ULONG R(ULONG n) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return n ? (rnd >> 7) % n : 0; }

static const char *S(ULONG id)
{
    static char b[8][12]; static int n; char *p = b[n = (n + 1) & 7]; int i, ok = 1;
    for (i = 0; i < 4; i++) { UBYTE c = id >> (24 - 8 * i); p[i] = c; if (c < 32 || c > 126) ok = 0; }
    p[4] = 0; if (!ok) sprintf(p, "$%08lx", id);
    return p;
}

/* ---- the stream: memory */
static ULONG stream(register struct Hook *h REG(a0), register struct IFFHandle *iff REG(a2), register struct IFFStreamCmd *c REG(a1))
{
    LONG n = c->sc_NBytes, k = c->sc_Command;
    if (raw) printf("      <%ld %ld at %ld>\n", k, k == 2 || k == 3 || k == 4 ? n : 0, pos);
    switch (k) {
    case IFFCMD_INIT: printf(" init"); if (fail == 1000) return failval; return 0;
    case IFFCMD_CLEANUP: printf(" cleanup"); return 5;
    case IFFCMD_READ: case IFFCMD_WRITE: case IFFCMD_SEEK:
        if (fail < 1000 && --fail < 0) { printf(" (stream fails)"); return failval; }
        if (k == IFFCMD_SEEK) { if (pos + n < 0 || pos + n > len) return 1; pos += n; sk += n; return 0; }
        if (n < 0) return 1;                      /* 3.1 does that when a chunk is fuller than its size */
        if (k == IFFCMD_READ) { if (pos + n > len) { pos = len; return 1; } memcpy(c->sc_Buf, file + pos, n); pos += n; rd += n; return 0; }
        if (pos + n > MAXF) return 1;
        memcpy(file + pos, c->sc_Buf, n); pos += n; if (pos > len) len = pos; wr += n; return 0;
    }
    printf(" (stream command %ld)", k);
    return 0;
}
static struct Hook shook = { { 0 }, (APTR)stream, 0, 0 };

/* ---- what can be seen from outside */
static void state(struct IFFHandle *iff)
{
    struct ContextNode *c, *p = FindPropContext(iff); int i, n = 0, at = -1;
    printf(" | flags %lx depth %ld at %ld", iff->iff_Flags, iff->iff_Depth, pos);
    for (c = CurrentChunk(iff); c && n < 20; c = ParentChunk(c), n++) {
        printf(" [%s", S(c->cn_ID)); printf(" %s %ld/%ld]", S(c->cn_Type), c->cn_Scan, c->cn_Size);
        if (c == p) at = n;
    }
    printf(" prop %d\n", p ? at == -1 ? 99 : at : -1); fflush(stdout);
}

/* ---- handlers */
struct Obj { LONG no, ret, read; struct IFFHandle *iff; };
static struct Obj obj[64]; static int nobj;
static ULONG handler(register struct Hook *h REG(a0), register struct Obj *o REG(a2), register LONG *m REG(a1))
{
    struct ContextNode *c = CurrentChunk(o->iff);
    printf(" {handler %ld cmd %ld", o->no, *m); if (c) printf(" in %s %ld/%ld", S(c->cn_ID), c->cn_Scan, c->cn_Size);
    if (o->read) { LONG g = ReadChunkBytes(o->iff, data, o->read); printf(" reads %ld", g); }
    printf("}");
    return o->ret;
}
static struct Hook hhook = { { 0 }, (APTR)handler, 0, 0 };
static ULONG purge(register struct Hook *h REG(a0), register struct LocalContextItem *l REG(a2), register LONG *m REG(a1))
{
    printf(" {purge %ld cmd %ld}", *(LONG *)LocalItemData(l), *m);
    FreeLocalItem(l);
    return 1;
}
static struct Hook phook = { { 0 }, (APTR)purge, 0, 0 };

/* ---- random files */
static const ULONG leafs[] = { ID('A','A','A','A'), ID('B','B','B','B'), ID('C','M','A','P'), ID('B','O','D','Y'), ID('(','c',')',' ') };
static const ULONG types[] = { ID('T','S','T','A'), ID('T','S','T','B'), ID('I','L','B','M') };
static const ULONG odd[] = { ID('F','O','R','M'), ID('L','I','S','T'), ID('C','A','T',' '), ID('P','R','O','P'), ID(' ',' ',' ',' '), 0, ID('a','b','c','d'), ID(' ','A','B','C'), ID('F','O','R','1'), ID('L','I','S','9'), ID('C','A','T','4') };
static ULONG leaf(void) { return R(25) ? leafs[R(5)] : odd[R(11)]; }
static ULONG type(void) { return R(25) ? types[R(3)] : R(3) ? leafs[R(5)] : odd[R(11)]; }
static void put(ULONG v) { file[len++] = v >> 24; file[len++] = v >> 16; file[len++] = v >> 8; file[len++] = v; }
static void chunk(int deep, ULONG in)
{
    LONG at, n, i; ULONG id;
    if (len > MAXF - 400) return;
    if (deep == 0) id = odd[R(3)];
    else if (deep > 4) id = 0;
    else if (in == ID_CAT) id = odd[R(3)];
    else if (in == ID_LIST) id = R(3) ? odd[R(4)] : ID_PROP;
    else if (in == ID_PROP) id = 0;
    else id = R(5) ? 0 : odd[R(3)];
    if (deep && !R(30)) id = odd[R(4)];
    put(id ? id : leaf()); put(0); at = len;
    if (id) { put(type()); n = R(5); for (i = 0; i < n; i++) chunk(deep + 1, id); }
    else { n = R(4) ? R(14) : R(120); for (i = 0; i < n; i++) file[len++] = R(256); }
    n = len - at;
    if (!R(80)) n += (LONG)R(9) - 4;
    if (!R(400)) n = R(2) ? -1 - (LONG)R(9) : 0x7ffffff0 + R(16);
    len -= 4; i = len; len = at - 4; put(n); len = i + 4;
    if ((len - at) & 1) file[len++] = R(2) ? 0 : 0x55;
}

static void sum(const char *w, LONG e) { printf("%s = %ld", w, e); if (rd | wr | sk) printf(" (read %ld wrote %ld seek %ld)", rd, wr, sk); rd = wr = sk = 0; }
static void hex(UBYTE *p, LONG n) { LONG i; for (i = 0; i < n && i < 64; i++) printf("%02lx", (ULONG)p[i]); }

static void lists(struct IFFHandle *iff, ULONG t, ULONG i)
{
    struct StoredProperty *sp = FindProp(iff, t, i); struct CollectionItem *ci = FindCollection(iff, t, i); int n = 0;
    if (sp) { printf("      prop %s", S(t)); printf(".%s %ld: ", S(i), sp->sp_Size); hex(sp->sp_Data, sp->sp_Size); printf("\n"); }
    if (ci) { printf("      coll %s", S(t)); printf(".%s:", S(i)); for (; ci && n++ < 40; ci = ci->ci_Next) { printf(" %ld:", ci->ci_Size); hex(ci->ci_Data, ci->ci_Size); } printf("\n"); }
}
static void all(struct IFFHandle *iff) { int a, b; for (a = 0; a < 3; a++) for (b = 0; b < 5; b++) lists(iff, types[a], leafs[b]); }

static void declare(struct IFFHandle *iff)
{
    ULONG t = type(), i = R(8) ? leaf() : odd[R(4)]; LONG e, p[12], n, k;
    for (n = 0; n < 12; n += 2) { p[n] = type(); p[n + 1] = leaf(); }
    n = R(7);
    switch (k = R(11)) {
    case 0: case 1: e = PropChunk(iff, t, i); break;
    case 2: e = PropChunks(iff, p, n); break;
    case 3: e = StopChunk(iff, t, i); break;
    case 4: e = StopChunks(iff, p, n / 2); break;
    case 5: case 6: e = CollectionChunk(iff, t, i); break;
    case 7: e = CollectionChunks(iff, p, n); break;
    case 8: e = StopOnExit(iff, t, i); break;
    default: {
        struct Obj *o = &obj[nobj < 63 ? nobj++ : 63]; static const LONG rets[] = { 0, 0, 0, 0, IFF_RETURN2CLIENT, IFF_RETURN2CLIENT, -5, 77, IFFERR_EOC, IFFERR_EOF }; LONG w = R(12) || !evil ? 1 + R(3) : R(6);
        o->no = nobj; o->ret = rets[R(10)]; o->read = R(3) ? 0 : R(30); o->iff = iff;
        e = k == 9 ? EntryHandler(iff, t, i, w, &hhook, o) : ExitHandler(iff, t, i, w, &hhook, o);
        printf("   handler %d ret %ld read %ld where %ld;", nobj, o->ret, o->read, w); } }
    printf("   declare %ld %s", k, S(t)); printf(".%s", S(i)); if (k == 2 || k == 4 || k == 7) for (e = e, n = k == 4 ? n / 2 : n, k = 0; k < n; k++) { printf(" %s", S(p[2 * k])); printf(".%s", S(p[2 * k + 1])); }
    printf(" = %ld\n", e);
}

static void item(struct IFFHandle *iff)
{
    static LONG no; ULONG t = types[R(2)], i = leafs[R(2)], x = R(2) ? ID('m','i','n','e') : ID('t','h','a','t');
    struct LocalContextItem *l; LONG w, e;
    if (R(3) == 0) {
        l = FindLocalItem(iff, t, i, x); printf("   find %s.", S(t)); printf("%s.%s: %ld\n", S(i), S(x), l ? *(LONG *)LocalItemData(l) : -1); return; }
    if (!(l = AllocLocalItem(t, i, x, 4 + R(20)))) { printf("   no item\n"); return; }
    *(LONG *)LocalItemData(l) = rnd >> 20; if (R(2)) SetLocalItemPurge(l, &phook);
    w = R(10) || !evil ? 1 + R(3) : R(6);
    if (iff->iff_Flags & IFFF_WRITE && !evil) w = IFFSLI_ROOT;       /* 3.1 forgets the others when a written chunk ends */
    printf("   item %ld %s.", rnd >> 20, S(t)); printf("%s.%s where %ld:", S(i), S(x), w); fflush(stdout);
    if (!R(4)) { struct ContextNode *c = CurrentChunk(iff); if (c && (evil || !(iff->iff_Flags & IFFF_WRITE))) { if (R(2) && ParentChunk(c)) c = ParentChunk(c); StoreItemInContext(iff, l, c); printf(" in context\n"); return; } }
    e = StoreLocalItem(iff, l, w); printf(" = %ld\n", e);
    if (e) FreeLocalItem(l);
}

static void dump(const char *w) { LONG i; printf("%s %ld:", w, len); for (i = 0; i < len; i++) { if (i % 48 == 0) printf("\n   "); printf("%02lx", (ULONG)file[i]); } printf("\n"); fflush(stdout); }

static void reading(void)
{
    struct IFFHandle *iff; LONG e = 0, n, i, bad = 0, ends = 0, mode = R(4), again = !R(5); static const LONG fl[] = { 0, IFFF_FSEEK, IFFF_FSEEK | IFFF_RSEEK, IFFF_RSEEK };
    len = 0; chunk(0, 0); if (!R(6)) chunk(0, 0);
    if (!R(5)) for (n = 1 + R(3); n; n--) file[R(len)] = R(256);
    if (!R(10)) len = R(len);
    dump("read");
    if (!(iff = AllocIFF())) { printf("no handle\n"); return; }
    nobj = 0; fail = R(8) ? 5000 : R(4) ? R(20) : 1000; failval = R(2) ? 1 : -3;
    n = fl[R(8) ? R(3) : 3]; InitIFF(iff, n, &shook); printf("init %ld fail %ld", n, fail); state(iff);
    for (n = R(5); n; n--) declare(iff);
    for (n = R(3); n; n--) if (!R(2)) item(iff);
twice:
    pos = 0; e = OpenIFF(iff, IFFF_READ); sum("open", e); state(iff);
    if (!e) for (i = 0; i < 120 && ends < 2 && bad < 2; i++) {
        LONG k = R(20);
        if (k < 14) { LONG m = mode == 3 ? R(3) : mode; if (!R(30)) m = R(3); e = ParseIFF(iff, m); printf("%ld ", i); sum(m == 0 ? "scan" : m == 1 ? "step" : "rawstep", e); state(iff); }
        else if (k < 16) { n = R(3) ? R(20) : R(200); if (!R(40) && evil) n = -(LONG)R(5); memset(data, 0xee, 256); e = ReadChunkBytes(iff, data, n); printf("%ld bytes %ld", i, n); sum(" ", e); state(iff); printf("      "); hex(data, n + 2); printf("\n"); if (e > 0) e = 0; }
        else if (k == 16) { LONG z = R(9); n = R(9); if (!z) z = 1; memset(data, 0xee, 256); e = ReadChunkRecords(iff, data, z, n); printf("%ld records %ld*%ld", i, z, n); sum(" ", e); state(iff); printf("      "); hex(data, n * z + 2); printf("\n"); if (e > 0) e = 0; }
        else if (k == 17) { if (R(3)) declare(iff); else item(iff); continue; }
        else if (k == 18) { all(iff); continue; }
        else if (!R(3)) { e = R(2) ? PushChunk(iff, 0, 0, 0) : PopChunk(iff); sum("push/pop", e); state(iff); }
        else { item(iff); continue; }
        if (e == IFFERR_EOF) ends++; else if (e < 0 && e != IFFERR_EOC) bad++;
    }
    all(iff);
    CloseIFF(iff); sum("close", 0); state(iff); all(iff);
    if (again) { again = 0; ends = bad = 0; printf("again\n"); if (fail < 5000) fail = 5000; if (!evil) iff->iff_Flags &= 7;   /* 3.1 keeps where it was */ goto twice; }
    FreeIFF(iff); printf("freed\n");
}

static void writing(void)
{
    struct IFFHandle *iff; LONG e, n, i, bad = 0, depth = 0; static const LONG fl[] = { 0, IFFF_FSEEK, IFFF_FSEEK | IFFF_RSEEK, IFFF_FSEEK | IFFF_RSEEK, IFFF_RSEEK }; LONG strict = R(3);
    ULONG at[12]; at[0] = 0;
    len = pos = 0; for (i = 0; i < 300; i++) data[i] = R(256);
    if (!(iff = AllocIFF())) return;
    n = fl[R(5)]; fail = R(10) || (!evil && !(n & IFFF_RSEEK)) ? 5000 : R(12); failval = 1; nobj = 0;
    InitIFF(iff, n, &shook); printf("write, flags %ld fail %ld\n", n, fail);
    if (!R(4)) { declare(iff); item(iff); }
    e = OpenIFF(iff, IFFF_WRITE); sum("open", e); state(iff);
    if (!e) for (i = 0; i < 50 && bad < 3; i++) {
        LONG k = R(12);
        if (k < 5 && depth < 9) {
            ULONG id, t = R(12) ? type() : 0; LONG z = R(3) ? IFFSIZE_UNKNOWN : R(4) ? R(30) : R(3) || !evil ? 4 * R(5) : -(LONG)R(5);
            if (strict) id = !depth ? odd[R(3)] : at[depth] == ID_FORM ? R(3) ? leaf() : odd[R(3)] : at[depth] == ID_PROP ? leaf() : odd[R(at[depth] == ID_LIST ? 4 : 3)];
            else id = R(2) ? leaf() : odd[R(4)];
            printf("%ld push %s", i, S(t)); printf(".%s %ld", S(id), z); fflush(stdout); e = PushChunk(iff, t, id, z); sum(" ", e); state(iff);
            if (!e) at[++depth] = id;
        } else if (k < 8) { n = R(40); if (!R(30) && evil) n = -(LONG)R(4); e = WriteChunkBytes(iff, data + R(9), n); printf("%ld bytes %ld", i, n); sum(" ", e); state(iff); if (e > 0) e = 0; }
        else if (k == 8) { LONG z = 1 + R(8); n = R(6); e = WriteChunkRecords(iff, data, z, n); printf("%ld records %ld*%ld", i, z, n); sum(" ", e); state(iff); if (e > 0) e = 0; }
        else if (k == 9 && !R(8)) { e = R(2) ? ParseIFF(iff, R(3)) : ReadChunkBytes(iff, data + 400, 4); sum("parse/read", e); state(iff); }
        else if (k == 10) { item(iff); continue; }
        else { e = PopChunk(iff); printf("%ld pop", i); sum(" ", e); state(iff); if (!e && depth) depth--; }
        if (e < 0) bad++;
    }
    while (!bad && depth-- > 0) { e = PopChunk(iff); sum("pop", e); state(iff); if (e) break; }
    CloseIFF(iff); sum("close", 0); state(iff);
    FreeIFF(iff); dump("file");
}

static void fixed(void)
{
    int p, c, k; char b[16]; ULONG id; struct LocalContextItem *l;
    printf("library %ld neg %ld\n", (LONG)IFFParseBase->lib_Version, (LONG)IFFParseBase->lib_NegSize);
    for (k = 0; k < 3; k++) for (p = 0; p < 4; p++) {
        printf("good %d.%d:", k, p);
        for (c = 0; c < 256; c++) { id = (k == 0 ? ID('A','B','C','D') : k == 1 ? ID(' ',' ',' ',' ') : ID('A',' ',' ',' ')); id = (id & ~(255UL << (24 - 8 * p))) | ((ULONG)c << (24 - 8 * p)); printf("%c", (GoodID(id) ? 1 : 0) + (GoodType(id) ? 2 : 0) + '0'); }
        printf("\n"); }
    for (k = 0; k < 11; k++) { printf("%s id %d", S(odd[k]), !!GoodID(odd[k])); printf(" type %d\n", !!GoodType(odd[k])); }
    for (k = 0; k < 300; k++) { id = R(0) + rnd; { static const UBYTE cs[] = "FORMLISTCATPROP 0123456789abz.~\177\200\0\37"; id = 0; for (p = 0; p < 4; p++) id = id << 8 | cs[R(sizeof(cs))]; } printf("%s=%d%d ", S(id), !!GoodID(id), !!GoodType(id)); } printf("\n");
    for (k = 0; k < 4; k++) { static const char *q[] = { "FORM", "LIST", "CAT ", "PROP" }; for (p = 0; p < 4; p++) for (c = 32; c < 127; c++) { memcpy(&id, q[k], 4); id = (id & ~(255UL << (24 - 8 * p))) | ((ULONG)c << (24 - 8 * p)); printf("%d%d", !!GoodID(id), !!GoodType(id)); } printf("\n"); }
    memset(b, 'x', 16); { char *r = (char *)IDtoStr(ID('A',0,'B',200), b); printf("idtostr %d ", r == b); hex((UBYTE *)b, 8); printf("\n"); }
    printf("null:"); FreeIFF(NULL); CloseIFF(NULL); FreeLocalItem(NULL); CloseClipboard(NULL); printf(" data %ld open %ld\n", (LONG)LocalItemData(NULL), OpenIFF(NULL, 0));
    l = AllocLocalItem(1, 2, 3, 32); if (l) { ULONG *d = LocalItemData(l); printf("item %ld %ld %ld data %lx %lx %lx\n", l->lci_Type, l->lci_ID, l->lci_Ident, d[0], d[3], d[7]); FreeLocalItem(l); }
    l = AllocLocalItem(1, 2, 3, 0); printf("empty item %d data %d\n", !!l, l ? !!LocalItemData(l) : 0); if (l) FreeLocalItem(l);
    { struct IFFHandle *i = AllocIFF(); LONG e; printf("new: stream %ld flags %lx depth %ld\n", i->iff_Stream, i->iff_Flags, i->iff_Depth);
      e = OpenIFF(i, IFFF_READ); printf("open without hook %ld flags %lx\n", e, i->iff_Flags); CloseIFF(i);
      printf("parse closed %ld\n", ParseIFF(i, 0)); printf("read closed %ld write closed %ld\n", ReadChunkBytes(i, data, 4), WriteChunkBytes(i, data, 4)); printf("push closed %ld pop closed %ld\n", PushChunk(i, 0, 0, 0), PopChunk(i));
      InitIFF(i, 0xffffffff, &shook); printf("init all flags: %lx\n", i->iff_Flags); InitIFFasDOS(i); printf("dos: %lx\n", i->iff_Flags); InitIFFasClip(i); printf("clip: %lx\n", i->iff_Flags);
      printf("parent of nothing: %ld\n", (LONG)ParentChunk(CurrentChunk(i) ? CurrentChunk(i) : (APTR)NULL));
      FreeIFF(i); }
}

int main(int argc, char **argv)
{
    LONG a = argc > 2 ? atol(argv[2]) : 0, b = argc > 3 ? atol(argv[3]) : 100, i; ULONG before;
    raw = argc > 4 && argv[4][0] == 'r'; evil = argc > 4 && argv[4][0] == 'e'; rnd = 1234567;
    if (!(IFFParseBase = OpenLibrary(argv[1], 0))) { printf("cannot open %s\n", argv[1]); return 20; }
    { APTR t = AllocIFF(); if (t) FreeIFF(t); }
    if (a == 0) fixed();
    before = AvailMem(MEMF_ANY);
    for (i = a; i < b; i++) {
        rnd = 0x9e3779b9UL * (i + 1); if (!rnd) rnd = 1; R(0); R(0); R(0); rd = wr = sk = pos = 0; memset(file, 0, sizeof(file));
        printf("=== %ld\n", i); fflush(stdout); if (R(5) < 3) reading(); else writing();
        fflush(stdout);
    }
    printf("memory %ld\nended\n", (LONG)(before - AvailMem(MEMF_ANY)));
    CloseLibrary(IFFParseBase);
    return 0;
}
