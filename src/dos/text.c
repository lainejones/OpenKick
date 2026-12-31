/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library, the calls that work on text: paths, numbers, items, templates, patterns, dates, errors. Written from the autodocs and from what 3.1's
 * library answers (tests/doscmp.c), see docs/dos.md. The functions take their arguments in the order of the autodocs; dos.h has the rest. */
#include "dos.h"
#ifndef ITEM_EQUAL
#define ITEM_EQUAL -2
#endif

/* ---- paths ---- */

STRPTR o_FilePart(STRPTR s)
{
    STRPTR p = 0, c = 0, b = s; UBYTE x;
    while ((x = *s++)) if (x <= ':') { if (x == '/') p = s; else if (x == ':' && !c) c = s; }
    return p ? p : c ? c : b;
}

static STRPTR lastslash(STRPTR s, STRPTR *colon)
{
    STRPTR p = 0; *colon = 0;
    for (; *s; s++) if (*s == '/') p = s; else if (*s == ':' && !*colon) *colon = s;
    return p;
}

STRPTR o_PathPart(STRPTR s)
{
    STRPTR c, p = lastslash(s, &c);
    if (p) return p == s || p[-1] == '/' || p[-1] == ':' ? p + 1 : p;
    return c ? c + 1 : s;
}

LONG o_AddPart(STRPTR dir, STRPTR file, ULONG size)
{
    STRPTR f = file, d = dir; ULONG n, keep; BOOL slash = 0;
    while (*f && *f != ':') f++;
    if (*f) {                                   /* the file has a volume, or starts at the root of the directory's */
        keep = 0;
        if (f == file) { while (*d && *d != ':') d++; if (*d) keep = d - dir; }
    } else {
        keep = len(dir);
        slash = keep && dir[keep - 1] != ':' && dir[keep - 1] != '/';
    }
    n = keep + slash + len(file) + 1;
    if (n > size) { seterr(ERROR_LINE_TOO_LONG); return 0; }
    d = dir + keep; if (slash) *d++ = '/';
    while ((*d++ = *file++)) ;
    return DOSTRUE;
}

/* a part that fills the buffer leaves the position on the separator, not behind it */
LONG o_SplitName(STRPTR name, UBYTE sep, STRPTR buf, WORD pos, LONG size)
{
    UBYTE c; LONG room = size - 1;
    for (; (c = name[pos]) && c != sep; pos++, room--) if (room > 0) *buf++ = c;
    *buf = 0;
    return !c ? -1 : room > 0 ? pos + 1 : pos;
}

/* ---- numbers ---- */

LONG o_StrToLong(STRPTR s, LONG *value)
{
    STRPTR at = s; ULONG v = 0; BOOL neg = 0, any = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { neg = 1; s++; }
    for (; *s >= '0' && *s <= '9'; s++) {
        any = 1;
        if (v >> 28 && v >> 28 != 15) { v <<= 3; break; }      /* 3.1 stops here, with this value */
        v = (v << 3) + (v << 1) + (*s - '0');
    }
    if (!any) { *value = 0; return -1; }
    *value = neg ? -v : v;
    return s - at;
}

/* ---- items: words of a command line ---- */

struct Src { struct DosLibrary *dos; struct CSource *cs; };     /* cs 0: Input() */

static LONG get(struct Src *s)
{
    struct CSource *c = s->cs;
    if (!c) return inget(s->dos);
    return c->CS_CurChr < c->CS_Length ? c->CS_Buffer[c->CS_CurChr++] : -1;
}
/* 3.1 also steps back when there was nothing to read: a last word without a line end is never used up. Programs know that by now */
static void unget(struct Src *s) { if (!s->cs) inunget(s->dos); else if (s->cs->CS_CurChr > 0) s->cs->CS_CurChr--; }

static LONG item(struct Src *s, UBYTE *b, LONG room)
{
    LONG c;
    do c = get(s); while (c == ' ' || c == '\t');
    *b = 0;
    if (c < 0 || c == '\n' || c == ';' || !c) { unget(s); return ITEM_NOTHING; }
    if (c == '=') return ITEM_EQUAL;
    if (c == '"') {
        for (;;) {
            c = get(s);
            if (c == '"') { *b = 0; return ITEM_QUOTED; }
            if (c == '*') {
                c = get(s);
                if (c == 'n' || c == 'N') { c = '\n'; goto put; }
                if (c == 'e' || c == 'E') { c = 27; goto put; }
            }
            if (c < 0 || c == '\n' || !c) { unget(s); *b = 0; return ITEM_ERROR; }
put:        if (--room <= 0) { *b = 0; return ITEM_ERROR; }
            *b++ = c;
        }
    }
    for (;;) {
        if (--room <= 0) { *b = 0; return ITEM_ERROR; }
        *b++ = c;
        c = get(s);
        if (c == ' ' || c == '\t' || c == '=') break;
        if (c < 0 || c == '\n' || c == ';' || !c) { unget(s); break; }
    }
    *b = 0;
    return ITEM_UNQUOTED;
}

LONG o_ReadItem(STRPTR buf, LONG max, struct CSource *cs, struct DosLibrary *dos) { struct Src s; s.dos = dos; s.cs = cs; return item(&s, buf, max); }

/* ---- templates ---- */

LONG o_FindArg(STRPTR key, STRPTR tmpl)
{
    LONG n = 0;
    for (;;) {
        STRPTR k = key;
        while (*k && *tmpl && *tmpl != '=' && *tmpl != '/' && *tmpl != ',' && up(*k) == up(*tmpl)) { k++; tmpl++; }
        if (!*k && (!*tmpl || *tmpl == '=' || *tmpl == '/' || *tmpl == ',')) return n;
        while (*tmpl && *tmpl != '=' && *tmpl != ',') { if (*tmpl == '/') while (tmpl[1] && tmpl[1] != ',' && tmpl[1] != '=') tmpl++; tmpl++; }
        if (!*tmpl) return -1;
        if (*tmpl++ == ',') n++;
    }
}

#define T_A 1
#define T_K 2
#define T_S 4
#define T_N 8
#define T_T 16
#define T_F 32
#define T_M 64
#define T_GIVEN 128
#define MOST 100
#define LINE 4096                               /* text of one line; more if the source says that it is longer */
#define OURS 0x80000000                         /* RDA_Flags: ReadArgs() made the structure */

struct Args { struct Src s; struct RDArgs *r; UBYTE *text, *end; LONG many; LONG *list; LONG room; BOOL quoted; };

static APTR more(struct Args *a, ULONG size)
{
    ULONG *p = getmem(size + 4);
    if (!p) return 0;
    *p = a->r->RDA_DAList; a->r->RDA_DAList = (LONG)p;
    return p + 1;
}

static LONG word(struct Args *a)
{
    LONG t = item(&a->s, a->text, a->end - a->text); a->quoted = t == ITEM_QUOTED; return t;
}
static UBYTE *keep(struct Args *a) { UBYTE *p = a->text; a->text += len(p) + 1; return p; }

/* the rest of the line behind what is in text already */
static BOOL rest(struct Args *a, BOOL first)
{
    UBYTE *p = a->text, *q; LONG c;
    if (first) { p += len(p); }
    q = p;
    c = get(&a->s);
    if (first && !a->quoted && c >= 0 && c != '\n') *p++ = ' ';
    for (; c >= 0 && c != '\n' && c; c = get(&a->s)) { if (p >= a->end - 1) return 0; *p++ = c; }
    unget(&a->s);
    if (!(first && a->quoted)) while (p > q && p[-1] == ' ') p--;
    *p = 0;
    return 1;
}

/* the text becomes the value of option i; 0 or an error */
static LONG value(struct Args *a, LONG *array, UBYTE *flag, LONG i)
{
    LONG v = (LONG)keep(a);
    if (flag[i] & T_N) {
        LONG *n = more(a, 4), l;
        if (!n) return ERROR_NO_FREE_STORE;
        l = o_StrToLong((STRPTR)v, n); if (l < 0 || ((STRPTR)v)[l]) return ERROR_BAD_NUMBER;
        v = (LONG)n;
    }
    if (flag[i] & T_M) {
        if (a->many + 1 >= a->room) {
            LONG k, *l = more(a, (a->room += a->room + 16) * 4);
            if (!l) return ERROR_NO_FREE_STORE;
            for (k = 0; k < a->many; k++) l[k] = a->list[k];
            a->list = l;
        }
        a->list[a->many++] = v; a->list[a->many] = 0;
    } else array[i] = v;
    flag[i] |= T_GIVEN;
    return 0;
}

static BOOL same(STRPTR a, STRPTR b) { while (*a && up(*a) == up(*b)) { a++; b++; } return !*a && !*b; }

static void drop(struct RDArgs *r) { ULONG *p = (ULONG *)r->RDA_DAList, *n; r->RDA_DAList = 0; for (; p; p = n) { n = (ULONG *)*p; freemem(p); } }

void o_FreeArgs(struct RDArgs *r) { if (r) { drop(r); if ((ULONG)r->RDA_Flags & OURS) freemem(r); } }

struct RDArgs *o_ReadArgs(STRPTR tmpl, LONG *array, struct RDArgs *r, struct DosLibrary *dos)
{
    UBYTE flag[MOST]; struct Args a; LONG n = 0, i, t, e = 0, multi = -1, size; STRPTR p; BOOL help = 0, lineend = 0;

    for (p = tmpl; ; p++) {
        if (n == MOST) { seterr(ERROR_BAD_TEMPLATE); return 0; }
        flag[n] = 0;
        for (; *p && *p != ','; p++) if (*p == '/') switch (p[1] & 0xdf) {
            case 'A': flag[n] |= T_A; break; case 'K': flag[n] |= T_K; break; case 'S': flag[n] |= T_S; break; case 'N': flag[n] |= T_N; break;
            case 'T': flag[n] |= T_T; break; case 'F': flag[n] |= T_F; break; case 'M': flag[n] |= T_M; multi = n; break;
        }
        n++;
        if (!*p) break;
    }
    if (!r) { ULONG *q; if (!(r = getmem(sizeof(*r)))) { seterr(ERROR_NO_FREE_STORE); return 0; } for (q = (ULONG *)r, i = 0; i < sizeof(*r) / 4; i++) q[i] = 0; r->RDA_Flags = OURS; }
    a.r = r; a.s.dos = dos; a.s.cs = r->RDA_Source.CS_Buffer ? &r->RDA_Source : 0; a.many = a.room = 0; a.list = 0;
    r->RDA_DAList = 0;
    size = LINE; if (a.s.cs && r->RDA_Source.CS_Length > LINE / 2) size += r->RDA_Source.CS_Length * 2;
    if (r->RDA_Buffer && r->RDA_BufSiz >= size) { a.text = r->RDA_Buffer; size = r->RDA_BufSiz; }
    else if (!(a.text = more(&a, size))) { e = ERROR_NO_FREE_STORE; goto out; }
    a.end = a.text + size;
    if (multi >= 0) array[multi] = 0;

again:
    for (;;) {
        t = word(&a);
        if (t == ITEM_NOTHING) break;
        if (t < 0) { e = ERROR_LINE_TOO_LONG; goto out; }
        if (t == ITEM_UNQUOTED && a.text[0] == '?' && !a.text[1] && !(r->RDA_Flags & RDAF_NOPROMPT)) {
            {
                LONG c;
                while ((c = get(&a.s)) == ' ' || c == '\t') ;
                if (c < 0 || c == '\n' || !c) {
                    prompt(dos, help && r->RDA_ExtHelp ? r->RDA_ExtHelp : tmpl); help = 1; a.s.cs = 0; goto again;
                }
                unget(&a.s);
            }
        }
        i = t == ITEM_UNQUOTED ? o_FindArg(a.text, tmpl) : -1;
        if (i >= 0) {
            if (flag[i] & T_S) { array[i] = DOSTRUE; flag[i] |= T_GIVEN; continue; }
            if (flag[i] & T_F) { if (!rest(&a, 0)) { e = ERROR_LINE_TOO_LONG; goto out; } }
            else {
                t = word(&a); if (t == ITEM_EQUAL) t = word(&a);
                if (t == ITEM_NOTHING) { e = ERROR_KEY_NEEDS_ARG; goto out; }
                if (t < 0) { e = ERROR_LINE_TOO_LONG; goto out; }
            }
            if ((flag[i] & (T_GIVEN | T_M)) == T_GIVEN) { e = ERROR_TOO_MANY_ARGS; goto out; }
            if (flag[i] & T_T) {
                if (same(a.text, "on") || same(a.text, "yes")) array[i] = DOSTRUE;
                else if (same(a.text, "off") || same(a.text, "no")) array[i] = 0;
                else { e = ERROR_KEY_NEEDS_ARG; goto out; }
                flag[i] |= T_GIVEN; continue;
            }
        } else {
            for (i = 0; i < n; i++) if ((!(flag[i] & (T_K | T_S | T_T)) || flag[i] & T_F) && (flag[i] & T_M || !(flag[i] & T_GIVEN))) break;
            if (i == n) { e = ERROR_TOO_MANY_ARGS; goto out; }
            if (flag[i] & T_F && !rest(&a, 1)) { e = ERROR_LINE_TOO_LONG; goto out; }
        }
        if ((e = value(&a, array, flag, i))) goto out;
    }
    get(&a.s); lineend = 1;                     /* the line end */
    for (i = 0; i < n; i++) if ((flag[i] & (T_A | T_GIVEN | T_M)) == T_A) {
        if (flag[i] & T_K || a.many < 2) { e = ERROR_REQUIRED_ARG_MISSING; goto out; }
        array[i] = a.list[--a.many]; a.list[a.many] = 0;        /* the last ones of /M */
    }
    if (multi >= 0) {
        if (a.many) array[multi] = (LONG)a.list; else if (flag[multi] & T_A) e = ERROR_REQUIRED_ARG_MISSING;
    }
out:
    if (e) {
        if (!lineend && e != ERROR_NO_FREE_STORE) { LONG c; while ((c = get(&a.s)) >= 0 && c != '\n' && c != ';') ; }        /* the rest of the line is not read as the next one */
        o_FreeArgs(r); seterr(e); return 0; }
    return r;
}

/* ---- patterns ---- */

struct Parse { UBYTE *s, *d, *end; LONG err; UBYTE wild, fold, star, *low; };

static void emit(struct Parse *p, UBYTE c) { if (p->d >= p->end) { if (!p->err) p->err = ERROR_LINE_TOO_LONG; } else *p->d++ = c; }
/* 3.1 looks for room for the zero as well before it opens a bracket: that decides which of two errors a caller sees */
static void begin(struct Parse *p, UBYTE c) { if (p->d + 1 >= p->end) p->err = ERROR_LINE_TOO_LONG; else *p->d++ = c; }
static UBYTE lit(struct Parse *p, UBYTE c) { return p->fold ? up(c) : c; }

static BOOL special(UBYTE c) { const char *s = "#?()|~[]%'*"; while (*s) if (*s++ == c) return 1; return 0; }
static void seq(struct Parse *p, LONG depth);

static void one(struct Parse *p, LONG depth, BOOL repeat)
{
    UBYTE c = *p->s;
    if (&c < p->low) { p->err = ERROR_TOO_MANY_LEVELS; return; }
    if (c) p->s++;
    switch (c) {
    case 0: p->err = p->err ? p->err : ERROR_BAD_TEMPLATE; return;
    case '#':
        p->wild = 1;
        if (*p->s == '?') { p->s++; emit(p, P_ANY); return; }
        begin(p, P_REPBEG); if (!p->err) one(p, depth + 1, 1); if (!p->err) emit(p, P_REPEND);
        return;
    case '?': p->wild = 1; emit(p, P_SINGLE); return;
    case '~':
        if (!*p->s) { emit(p, c); return; }
        while (*p->s == '%') p->s++;
        p->wild = 1; emit(p, P_NOT); if (!p->err) one(p, depth + 1, 0); if (!p->err) emit(p, P_NOTEND);
        return;
    case '(':
        p->wild = 1; begin(p, P_ORSTART); if (!p->err) seq(p, depth + 1);
        if (!p->err) { if (*p->s != ')') { p->err = p->d < p->end ? ERROR_BAD_TEMPLATE : ERROR_LINE_TOO_LONG; return; } p->s++; emit(p, P_OREND); }
        return;
    case ')': case '|': p->err = p->err ? p->err : ERROR_BAD_TEMPLATE; return;
    case '%': if (repeat) p->err = p->err ? p->err : ERROR_BAD_TEMPLATE; return;
    case '[':
        p->wild = 1;
        if (*p->s == '~') { p->s++; begin(p, P_NOTCLASS); } else begin(p, P_CLASS);
        if (!p->err) { UBYTE *q = p->s; while (*q && *q != ']') q += *q == '\'' && q[1] ? 2 : 1; if (!*q) { p->err = ERROR_BAD_TEMPLATE; return; } }
        while (!p->err && (c = *p->s) != ']') {
            if (c == '\'' && p->s[1]) c = *++p->s;
            if (!c) { p->err = ERROR_BAD_TEMPLATE; return; }
            p->s++; emit(p, lit(p, c));
        }
        if (!p->err) { p->s++; emit(p, P_CLASS); }
        return;
    case '*': if (p->star) { p->wild = 1; emit(p, P_ANY); return; } break;
    case '\'': if (special(*p->s)) { p->wild = 1; c = *p->s++; } break;
    }
    emit(p, lit(p, c));
}

static void seq(struct Parse *p, LONG depth)
{
    while (!p->err && *p->s && !(depth && *p->s == ')')) {
        UBYTE c = *p->s;
        if (c >= '+' && c != '?' && c != '[' && c < '|') { p->s++; emit(p, lit(p, c)); continue; }
        if (depth && c == '|') { p->s++; emit(p, P_ORNEXT); } else one(p, depth, 0);
    }
}

LONG o_ParsePattern(STRPTR s, STRPTR d, LONG size, BOOL fold, struct DosLibrary *dos)
{
    struct Parse p;
    p.s = s; p.d = d; p.end = d + size - 1; p.err = 0; p.wild = 0; p.fold = fold; p.star = starflag(dos); p.low = stacklow();
    seq(&p, 0);
    if (!p.err && p.d >= p.end) p.err = ERROR_LINE_TOO_LONG;
    if (p.err) { seterr(p.err); return -1; }
    *p.d = 0;
    return p.wild;
}

/* The matcher does not call itself: what is left to try is on a list of notes, the first few on the stack, more from the heap. A note is used up from the
 * end, and nothing that is still in use points to a later one, so going back is only a step down the list. */
enum { N_ALT, N_OR, N_ANY, N_NOT, N_REP };
struct Note { UBYTE *p, *s; struct Note *rep, *up; WORD kind, not; };       /* N_REP: a # we are in: where it starts, the text when this round began */
struct Notes { struct Notes *prev, *next; struct Note n[1]; };
#define FIRST 6
#define CHUNK 60
struct Match { struct Note *top, *end; struct Notes *now; };

static UBYTE *over(UBYTE *p, BOOL alt)                          /* p is behind an opening token: gives what is behind its end; alt: the next alternative, or 0 */
{
    LONG n = 1;
    for (; *p; p++) {
        if ((UBYTE)(*p - P_ANY) > P_REPEND - P_ANY) continue;
        switch (*p) {
        case P_CLASS: case P_NOTCLASS: for (p++; *p && *p != P_CLASS; p++) ; if (!*p) goto out; break;
        case P_REPBEG: case P_ORSTART: case P_NOT: n++; break;
        case P_REPEND: case P_OREND: case P_NOTEND: if (!--n) return alt ? 0 : p + 1; break;
        case P_ORNEXT: if (alt && n == 1) return p + 1; break;
        }
    }
out:
    return alt ? 0 : p;
}

static struct Note *note(struct Match *m, WORD kind, UBYTE *p, UBYTE *s, struct Note *rep, WORD not)
{
    struct Note *n = m->top;
    if (n == m->end) {
        struct Notes *c = m->now->next;
        if (!c) {
            if (!(c = getmem(sizeof(*c) + CHUNK * sizeof(struct Note)))) return 0;
            c->prev = m->now; c->next = 0; m->now->next = c;
        }
        m->now = c; n = c->n; m->end = n + CHUNK;
    }
    n->kind = kind; n->p = p; n->s = s; n->rep = rep; n->not = not; m->top = n + 1;
    return n;
}

LONG o_MatchPattern(STRPTR p, STRPTR s, BOOL fold)
{
    struct { struct Notes n; struct Note more[FIRST - 1]; } first;
    struct Match m; struct Note *r = 0, *n; struct Notes *q; UBYTE c, x; WORD not = 0; LONG y = 0, err = 0;      /* not: how many ~ we are trying the inside of */
    m.now = &first.n; first.n.prev = first.n.next = 0; m.top = first.n.n; m.end = m.top + FIRST;
    for (;;) {
        c = *p++; x = *s;
        if ((UBYTE)(c - P_ANY) > P_REPEND - P_ANY) {            /* a character, or the end */
            if (!c) {
                if (x) goto back;
                if (!not) { y = 1; break; }
                do { if (m.top == m.now->n) { m.now = m.now->prev; m.top = m.end = m.now->n + (m.now->prev ? CHUNK : FIRST); } n = --m.top; } while (n->kind != N_NOT);
                not = n->not; goto back;                        /* what must not match did */
            }
            if (fold && x >= 'a') x = up(x);
            if (c != x) goto back;
            s++; continue;
        }
        switch (c) {
        case P_ANY: {
            UBYTE *t;
            while (*p == P_ANY) p++;
            for (t = p; *t && ((UBYTE)(*t - P_ANY) > P_REPEND - P_ANY || *t == P_SINGLE); t++) ;
            if (!*t) {                                          /* only characters behind it: they are the end of the text or nothing is */
                LONG k = len(s) - (t - p);
                if (k < 0) goto back;
                s += k; continue;
            }
any:        c = *p;
            if (c && (UBYTE)(c - P_ANY) > P_REPEND - P_ANY) {   /* go to the next place where it can go on */
                while ((x = *s) && x != c && !(fold && x >= 'a' && up(x) == c)) s++;
                if (!x) goto back;
            }
            if (*s && !note(&m, N_ANY, p, s, r, not)) goto full;
            continue; }
        case P_SINGLE: if (!x) goto back; s++; continue;
        case P_ORSTART: {
            UBYTE *t;
alt:        if ((t = over(p, 1)) && !note(&m, N_OR, t, s, r, not)) goto full;
            continue; }
        case P_ORNEXT: p = over(p, 0); continue;                /* the end of an alternative: go on behind the bracket */
        case P_OREND: case P_NOTEND: continue;
        case P_NOT:                                             /* what is behind ~ and the rest must not match, but the rest somewhere further on must */
            if (!note(&m, N_NOT, p, s, r, not)) goto full;
            not++; continue;
        case P_REPBEG:
            if (!(n = note(&m, N_REP, p, s, 0, not))) goto full;
            n->up = r; if (!note(&m, N_ALT, p, s, n, not)) goto full;
            p = over(p, 0); continue;
        case P_REPEND:
            if (!r || s == r->s) goto back;                     /* a round without a character leads nowhere */
            if (r->not == not) {                                /* 3.1 starts no other round of a # from inside a ~ that is in it */
                if (!(n = note(&m, N_REP, r->p, s, 0, not))) goto full;
                n->up = r->up; if (!note(&m, N_ALT, r->p, s, n, not)) goto full;
            }
            r = r->up; continue;
        default: {                                              /* P_CLASS, P_NOTCLASS */
            BOOL in = 0; if (fold) x = up(x);
            while (*p && *p != P_CLASS) {
                UBYTE lo = *p++;
                if (*p == '-') { UBYTE hi = p[1]; if (x == lo || (x >= lo && x <= hi)) in = 1; p++; if (*p && *p != P_CLASS) p++; } else if (x == lo) in = 1;
            }
            if (*p) p++;
            if (!x || in == (c == P_NOTCLASS)) goto back;
            s++; continue; }
        }
back:   do {
            if (m.top == m.now->n) {
                if (!m.now->prev) goto out;
                m.now = m.now->prev; m.top = m.end = m.now->n + (m.now->prev ? CHUNK : FIRST);
            }
            n = --m.top;
        } while (n->kind == N_REP);
        p = n->p; s = n->s; r = n->rep; not = n->not;
        switch (n->kind) {
        case N_OR: goto alt;
        case N_ANY: s++; goto any;
        case N_NOT: p = over(p, 0); goto any;
        }
    }
out:
    for (q = first.n.next; q; ) { struct Notes *t = q->next; freemem(q); q = t; }
    if (err >= 0) seterr(err);
    return y;
full:
    err = ERROR_NO_FREE_STORE; y = 0; goto out;
}

/* ---- dates ---- */

#define LASTIN 24836                            /* 31-Dec-2045, the last one that StrToDate() takes */
#define LASTOUT 36499                           /* DateToStr() goes on to 6-Dec-2077 */
static const char days[7][10] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
static const UBYTE mlen[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

LONG o_CompareDates(struct DateStamp *a, struct DateStamp *b)
{
    LONG d = b->ds_Days - a->ds_Days; if (d) return d;
    d = b->ds_Minute - a->ds_Minute; if (d) return d;
    return b->ds_Tick - a->ds_Tick;
}

static UWORD mod7(ULONG v) { return udiv(&v, 7); }
static void two(UBYTE *p, UWORD n) { UBYTE a = '0'; if (n >= 100) n -= 100; while (n >= 10) { n -= 10; a++; } p[0] = a; p[1] = '0' + n; }
static void copy(UBYTE *d, const char *s) { while ((*d++ = *s++)) ; }

LONG o_DateToStr(struct DateTime *t, struct DosLibrary *dos)
{
    LONG day = t->dat_Stamp.ds_Days, min = t->dat_Stamp.ds_Minute, tick = t->dat_Stamp.ds_Tick; UBYTE *p; LONG i;
    if ((p = t->dat_StrDate)) {
        LONG d = day; UWORD y = 78, m = 0;
        if (t->dat_Flags & DTF_SUBST) {
            struct DateStamp now; const char *w = 0; o_now(&now, dos); d = day - now.ds_Days;
            if (d > 1) w = "Future"; else if (d == 1) w = "Tomorrow"; else if (!d) w = "Today"; else if (d == -1) w = "Yesterday"; else if (d >= -7 && day >= 0) w = days[mod7(day)];
            if (w) { copy(p, w); goto time; }
            d = day;
        }
        for (i = 0; i < 10; i++) p[i] = i < 7 ? '-' : 0;
        if (day < 0 || day > LASTOUT) return 0;
        { ULONG k = d + 731; d = udiv(&k, 1461); y = 76 + (UWORD)k * 4; }           /* from 1-Jan-76, in steps of four years */
        for (;; y++) { WORD n = y & 3 ? 365 : 366; if (d < n) break; d -= n; }
        for (;; m++) { WORD n = mlen[m] + (m == 1 && !(y & 3)); if (d < n) break; d -= n; }
        d++; m++;
        if (t->dat_Format == FORMAT_INT) { two(p, y); two(p + 3, m); two(p + 6, d); p[2] = p[5] = '-'; }
        else if (t->dat_Format == FORMAT_USA || t->dat_Format == FORMAT_CDN) { BOOL u = t->dat_Format == FORMAT_USA; two(p, u ? m : d); two(p + 3, u ? d : m); two(p + 6, y); p[2] = p[5] = '-'; }
        else { two(p, d); p[2] = p[6] = '-'; for (i = 0; i < 3; i++) p[3 + i] = months[m * 3 - 3 + i]; two(p + 7, y); }
    }
time:
    if ((p = t->dat_StrTime)) {
        if (min < 0 || min >= 1440) return 0;
        two(p, (UWORD)min / 60); p[2] = ':'; two(p + 3, (UWORD)min % 60); p[5] = ':';
        if (tick < 0 || tick >= 3000) return 0;
        two(p + 6, (UWORD)tick / 50); p[8] = 0;
    }
    if ((p = t->dat_StrDay)) { if (day < 0) return 0; copy(p, days[mod7(day)]); }
    return DOSTRUE;
}

/* a number up to most; -1: not one. No digits at all count as 0, as in 3.1 */
static LONG num(UBYTE **s, WORD most) { WORD v = 0; while (**s >= '0' && **s <= '9') { v = v * 10 + *(*s)++ - '0'; if (v > most) return -1; } return v; }

static LONG month(UBYTE **s)
{
    LONG i; UBYTE *p = *s;
    if (up(*p) < 'A' || up(*p) > 'Z') return num(s, 12);
    for (i = 0; i < 12; i++) if (up(p[0]) == months[i * 3] && up(p[1]) == up(months[i * 3 + 1]) && up(p[2]) == up(months[i * 3 + 2])) { for (p += 3; up(*p) >= 'A' && up(*p) <= 'Z'; p++) ; *s = p; return i + 1; }
    return -1;
}

static LONG datein(UBYTE *s, LONG format, UBYTE flags, struct DosLibrary *dos)
{
    struct DateStamp now; LONG i, d, m, y, a, n; WORD k;
    o_now(&now, dos);
    if (same(s, "Today")) return now.ds_Days;
    if (same(s, "Tomorrow")) return now.ds_Days + 1;
    if (same(s, "Yesterday")) return now.ds_Days - 1;
    for (i = 0; i < 7; i++) if (same(s, (STRPTR)days[i])) {
        n = mod7(now.ds_Days + 7 - i);
        if (flags & DTF_FUTURE) return now.ds_Days + 7 - n;
        return now.ds_Days - (n ? n : 7);
    }
    a = format == FORMAT_USA ? month(&s) : num(&s, 99); if (a < 0 || *s++ != '-') return -1;
    m = format == FORMAT_USA ? num(&s, 99) : month(&s); if (m < 0 || *s++ != '-') return -1;
    if (!*s) return -1;
    y = num(&s, 99); if (y < 0 || *s) return -1;
    d = a;                                      /* month 0 has no days, but day 0 of it is the last one of the year before, as day 0 of any month */
    if (format == FORMAT_INT) { d = y; y = a; } else if (format == FORMAT_USA) { d = m; m = a; }
    if (y < 78) y += 100;
    if (!m ? d : d > mlen[m - 1] + (m == 2 && !(y & 3))) return -1;
    for (n = d - 1, k = 78; k < y; k++) n += k & 3 ? 365 : 366;
    for (k = 1; k < m; k++) n += mlen[k - 1] + (k == 2 && !(y & 3));
    return n > LASTIN ? -1 : n;
}

LONG o_StrToDate(struct DateTime *t, struct DosLibrary *dos)
{
    UBYTE *s;
    if ((s = t->dat_StrDate)) { LONG d = datein(s, t->dat_Format, t->dat_Flags, dos); if (d < 0) return 0; t->dat_Stamp.ds_Days = d; }
    if ((s = t->dat_StrTime)) {
        LONG h, m, k = 0;
        h = num(&s, 23); if (h < 0 || *s++ != ':' || !*s) return 0;
        m = num(&s, 59); if (m < 0) return 0;
        if (*s == ':') { if (!*++s) return 0; k = num(&s, 59); if (k < 0) return 0; }
        if (*s) return 0;
        t->dat_Stamp.ds_Minute = (UWORD)h * 60 + m; t->dat_Stamp.ds_Tick = (UWORD)k * 50;
    }
    return DOSTRUE;
}

/* ---- errors ---- */

/* the code less 100, then the text; the wording is 3.1's, programs and people look for it */
static const char texts[] =
    "\3not enough memory available\0" "\5process table full\0" "\16bad template\0" "\17bad number\0" "\20required argument missing\0" "\21value after keyword missing\0"
    "\22wrong number of arguments\0" "\23unmatched quotes\0" "\24argument line invalid or too long\0" "\25file is not executable\0" "\26invalid resident library\0"
    "\146object is in use\0" "\147object already exists\0" "\150directory not found\0" "\151object not found\0" "\152invalid window description\0" "\153object too large\0"
    "\155packet request type unknown\0" "\156object name invalid\0" "\157invalid object lock\0" "\160object is not of required type\0" "\161disk not validated\0"
    "\162disk is write-protected\0" "\163rename across devices attempted\0" "\164directory not empty\0" "\165too many levels\0" "\166device (or volume) is not mounted\0"
    "\167seek failure\0" "\170comment is too long\0" "\171disk is full\0" "\172object is protected from deletion\0" "\173file is write protected\0" "\174file is read protected\0"
    "\175not a valid DOS disk\0" "\176no disk in drive\0" "\204no more entries in directory\0" "\205object is soft link\0" "\206object is linked\0" "\207bad loadfile hunk\0"
    "\210function not implemented\0" "\214record not locked\0" "\215record lock collision\0" "\216record lock timeout\0" "\217record unlock error\0"
    "\313buffer overflow\0" "\314***Break\0" "\315file not executable\0";

static const char *errortext(LONG code)
{
    const char *p = texts;
    for (; *p; p += len((STRPTR)p) + 1) if ((UBYTE)*p == code - 100) return p + 1;
    return 0;
}

/* the Shell's, the commands' and the requesters', from -100 down */
static const char systexts[] =
    "Volume\0" "is not validated\0" "is write protected\0" "is full\0" "Please insert volume\0" "Please replace volume\0" "in any drive\0" "Not a DOS disk\0"
    "No disk present\0" "has a read/write error\0" "You MUST replace volume\0" "in unit %ld%s\0" "in device %s%s\0" "Wait for disk activity to finish.\0"
    "Program failed (error #\0" "Disk corrupt - task stopped\0" "\0" "Error \0" "unable to open redirection file\0" "syntax error\0" "Unable to load\0"
    "Unknown command\0" "Error in command name\0" "Shell error:\0" "Command too long\0" "No room for bitmap\0" "Retry|Cancel\0" "Suspend|Reboot\0"
    "Cannot open FROM file %s\n\0" "New Shell process %ld\n\0" "Unable to create process\n\0" "has a read error\0" "has a write error\0" "has a checksum error\0"
    "on disk block %ld\0" "Error validating %b\0" "Block %ld used twice\0" "Block %ld out of range\0" "Block %ld bad header type\0" "Block %ld corrupt file\0"
    "Block %ld corrupt directory\0" "Can't set %s\n\0" "More than one directory matches\0" "Must be in a command file\0" "Missing ELSE or ENDIF\0" "NewShell failed\0"
    "Current stack size is %ld bytes\n\0" "Requested size too large\0" "Requested size too small\0" "Process %N ending\0" "Last command failed because \0"
    "The last command did not set a return code\0" "Current_directory\0" "Bad return code specified\0" "Fail limit: %ld\n\0" "Fault %3ld\0" "%TH SYSTEM\n\0"
    "%TH INTERNAL\n\0" "%TH DISABLED\n\0" "NAME\0" "%TH USE COUNT\n\n\0" "%s failed returncode %ld\n\0" "Software Failure\0";

/* DosGetLocalizedString(), private: all of them. locale.library puts its own in the place of this one, with the texts of the user's language: so everybody asks through systext() */
const char *o_GetText(LONG code)
{
    const char *p = systexts;
    if (code > -100) return errortext(code);
    for (; code < -100 && p < systexts + sizeof(systexts) - 1; code++) p += len((STRPTR)p) + 1;
    return p < systexts + sizeof(systexts) - 1 ? p : 0;
}

/* every piece takes its length and a zero from the size, although the next one starts on that zero: so 3.1 cuts early and answers with too much */
LONG o_Fault(LONG code, STRPTR header, STRPTR buf, LONG size, struct DosLibrary *dos)
{
    const char *piece[4], *p; UBYTE number[12], *q = number + 11, *b = buf; LONG n = 0, room = size, i;
    if (!code) return 0;
    if (header) { piece[n++] = header; piece[n++] = ": "; }
    if ((p = systext(code, dos))) piece[n++] = p;
    else {
        ULONG v = code < 0 ? -code : code;
        *q = 0; do { *--q = '0' + udiv(&v, 10); } while (v);
        if (code < 0) *--q = '-';
        piece[n++] = systext(-117, dos); if (!piece[n - 1]) n--; piece[n++] = q;
    }
    if (size > 0) *b = 0;
    for (i = 0; i < n && room > 0; i++) {
        for (p = piece[i]; *p && room > 1; p++) { *b++ = *p; room--; }
        *b = 0; room--;
    }
    return size - room;
}
