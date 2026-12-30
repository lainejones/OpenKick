/* SPDX-License-Identifier: MPL-2.0 */
/* keymap.library for OpenKick: raw keys to characters and back.
   Called from entry.S, arguments on the stack. */
#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <devices/inputevent.h>
#include <devices/keymap.h>

struct Base {
    struct Library lib;
    UWORD pad;
    struct KeyMap *def;                 /* 36: used in entry.S */
    struct KeyMapResource res;
    struct KeyMapNode usa[2];           /* the same map as "usa" and as "usa1", the default: Prefs and SetKeyboard look for that name */
};
typedef char size_as_in_entry[sizeof(struct Base) == 160 ? 1 : -1];

extern const char k_resname[], k_usa[], k_usa1[];
extern const struct KeyMap k_usamap;

#define ALTQ  0x10                      /* what MapANSI reports: left Alt, left Shift, Ctrl */
#define SHQ   0x01
#define CTQ   0x08

static void addresource(struct ExecBase *sys, APTR r)
{
    register struct ExecBase *a6 __asm("a6") = sys;
    register APTR a1 __asm("a1") = r;
    __asm volatile("jsr a6@(-486)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory");
}

void k_init(struct Base *b, struct ExecBase *sys)
{
    ((struct Library *)b)->lib_Revision = 100;
    struct List *l = &b->res.kr_List;
    struct Node *n = &b->usa[0].kn_Node, *m = &b->usa[1].kn_Node;

    b->usa[0].kn_KeyMap = b->usa[1].kn_KeyMap = k_usamap;
    b->def = &b->usa[1].kn_KeyMap;
    n->ln_Name = (char *)k_usa;
    m->ln_Name = (char *)k_usa1;
    b->res.kr_Node.ln_Type = NT_RESOURCE;
    b->res.kr_Node.ln_Name = (char *)k_resname;
    l->lh_Head = n;
    l->lh_TailPred = m;
    n->ln_Succ = m;
    n->ln_Pred = (struct Node *)&l->lh_Head;
    m->ln_Succ = (struct Node *)&l->lh_Tail;
    m->ln_Pred = n;
    addresource(sys, &b->res);
}

struct Key {
    const UBYTE *map;                   /* the four bytes of this key's entry */
    UBYTE type, caps;
};

/* the entry of a key, 0 if the keymap has none */
static int getkey(const struct KeyMap *km, UWORD code, struct Key *k)
{
    UBYTE *const *t = (UBYTE *const *)km;       /* types, map, capsable, repeatable; low half, high half */

    if (code >= 0x78)
        return 0;
    if (code >= 0x40) {
        code -= 0x40;
        t += 4;
    }
    k->type = t[0][code];
    k->map = t[1] + 4 * code;
    k->caps = (t[2][code >> 3] >> (code & 7)) & 1;
    return !(k->type & KCF_NOP);
}

/* the qualifiers (KCF_ bits) a key type looks at, packed together */
static UWORD pack(UBYTE type, UBYTE q)
{
    UWORD i, bit = 1, r = 0;

    for (i = 1; i <= KCF_DOWNUP; i <<= 1)
        if (type & i) {
            if (q & i)
                r |= bit;
            bit <<= 1;
        }
    return r;
}

static UBYTE quals(const struct Key *k, UWORD code, UWORD qual)
{
    UBYTE q = 0;

    if (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))
        q = KCF_SHIFT;
    if ((qual & IEQUALIFIER_CAPSLOCK) && k->caps)
        q = KCF_SHIFT;
    if (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT))
        q |= KCF_ALT;
    if (qual & IEQUALIFIER_CONTROL)
        q |= KCF_CONTROL;
    if (code & IECODE_UP_PREFIX)
        q |= KCF_DOWNUP;
    return q;
}

#define HASCTRL(c) ((c) >= 0x40 && (c) < 0x80)
#define TABLE(k) (*(const UBYTE *const *)(k)->map)

/* the dead key number a former key stands for (low 4 bits; above: the factor), 0 if it is no dead key */
static UBYTE dead(const struct KeyMap *km, UBYTE code, UBYTE qual)
{
    struct Key k;
    const UBYTE *e;

    if (!getkey(km, code, &k) || !(k.type & KCF_DEAD))
        return 0;
    e = TABLE(&k) + 2 * pack(k.type, quals(&k, code, qual));
    return e[0] & DPF_DEAD ? e[1] : 0;
}

/* where a character stands in its table after the dead keys d1 (the last one) and d2 (the one before, or 0) */
static UWORD deadindex(UBYTE d1, UBYTE d2)
{
    UWORD d = d1 & DP_2DINDEXMASK, factor = d1 >> DP_2DFACSHIFT;

    return factor ? d * factor + (d2 & DP_2DINDEXMASK) : d;
}

/* what the key gives (offsets in its table are signed, as in 3.1): length, *p = the characters. d = index of the dead keys before it. one = room for one */
static UWORD chars(const struct Key *k, UBYTE q, UWORD d, const UBYTE **p, UBYTE *one)
{
    UWORD i = pack(k->type, q);
    const UBYTE *t;

    if (k->type & KCF_STRING) {
        t = TABLE(k);
        *p = t + (BYTE)t[2 * i + 1];
        return t[2 * i];
    }
    *p = one;
    if (k->type & KCF_DEAD) {
        t = TABLE(k);
        if (t[2 * i] & DPF_DEAD)
            return 0;
        *one = t[2 * i] & DPF_MOD ? t[(BYTE)t[2 * i + 1] + d] : t[2 * i + 1];
        return 1;
    }
    *one = k->map[3 - (i & 3)];
    if ((k->type & KC_VANILLA) == KC_VANILLA && (q & KCF_CONTROL)) {
        /* Ctrl: this combination's character, or the next one round that has a control code (Ctrl-2 is Ctrl-@) */
        for (d = 0; d < 4; d++, i++) {
            UBYTE c = k->map[3 - (i & 3)];

            if (HASCTRL(c)) {
                *one = (c & 0x1F) | (q & KCF_ALT ? 0x80 : 0);
                break;
            }
        }
    }
    return 1;
}

LONG k_mapraw(const struct InputEvent *e, UBYTE *buf, LONG len, const struct KeyMap *km)
{
    struct Key k;
    UWORD code = e->ie_Code, n, i, d = 0;
    const UBYTE *p;
    UBYTE one, d1, d2;

    if (e->ie_Class != IECLASS_RAWKEY || !getkey(km, code & ~IECODE_UP_PREFIX, &k))
        return 0;
    if ((code & IECODE_UP_PREFIX) && !(k.type & KCF_DOWNUP))
        return 0;
    if ((k.type & KCF_DEAD) && (d1 = dead(km, e->ie_Prev1DownCode, e->ie_Prev1DownQual))) {
        d2 = d1 >> DP_2DFACSHIFT ? dead(km, e->ie_Prev2DownCode, e->ie_Prev2DownQual) : 0;
        d = deadindex(d1, d2);
    }
    n = chars(&k, quals(&k, code, e->ie_Qualifier), d, &p, &one);
    if (n > len)
        return -1;
    for (i = 0; i < n; i++)
        buf[i] = p[i];
    return n;
}

static UBYTE qualof(UBYTE q)
{
    return (q & KCF_SHIFT ? SHQ : 0) | (q & KCF_ALT ? ALTQ : 0) | (q & KCF_CONTROL ? CTQ : 0);
}

static const UBYTE bits[16] = { 0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4 };

/* 3.1's order for keys that give the same: the fewest qualifiers, then the lowest code, then Shift, Alt, Ctrl, release.
   The searches go through the codes once and keep the best so far. */

/* the qualifiers of combination i of a key type: pack() backwards */
static UBYTE unpack(UBYTE type, UWORD i)
{
    UBYTE q = 0, b;

    for (b = 1; b <= KCF_DOWNUP; b <<= 1)
        if (type & b) {
            if (i & 1)
                q |= b;
            i >>= 1;
        }
    return q;
}

static void put(UBYTE *out, UWORD code, UBYTE q)
{
    out[0] = q & KCF_DOWNUP ? code | IECODE_UP_PREFIX : code;
    out[1] = qualof(q);
}

/* does Ctrl (with Alt for $80-$9F) and the combination i name c? As in 3.1 only where i's own character has that control
   code (Ctrl-6 gives $1E but is not named), and unlike 3.1 only if the keys really give c */
static int ctrlgives(const struct Key *k, UBYTE i, UBYTE c)
{
    const UBYTE *p;
    UBYTE one = k->map[3 - i];

    return HASCTRL(one) && (one & 0x1F) == (c & 0x1F)
        && chars(k, i | KCF_CONTROL | (c & 0x80 ? KCF_ALT : 0), 0, &p, &one) && one == c;
}

/* the best single key for the start of s: the longest text, then the order above */
static UWORD single(const UBYTE *s, LONG left, const struct KeyMap *km, UBYTE *out)
{
    UWORD best = 0, code, i, j, n;
    UBYTE rank = 5, c = *s, count, type;
    const UBYTE *t, *p;
    struct Key k;

    for (code = 0; code < 0x78; code++) {
        if (!getkey(km, code, &k))
            continue;
        type = k.type;
        count = 1 << bits[type & 15];
        if (type & KCF_STRING) {
            t = TABLE(&k);
            for (i = 0; i < count; i++) {
                n = t[2 * i];
                if (!n || n < best || (n == best && bits[i] >= rank) || n > left)
                    continue;
                p = t + (BYTE)t[2 * i + 1];
                for (j = 0; j < n && p[j] == s[j]; j++)
                    ;
                if (j == n) {
                    best = n;
                    rank = bits[i];
                    put(out, code, unpack(type, i));
                }
            }
            continue;
        }
        if (best > 1 || (best && !rank))
            continue;
        j = 16;                                         /* the best combination of this key */
        if (type & KCF_DEAD) {
            t = TABLE(&k);
            for (i = 0; i < count; i++)
                if (!(t[2 * i] & DPF_DEAD) && bits[i] < rank
                    && (t[2 * i] & DPF_MOD ? t[(BYTE)t[2 * i + 1]] : t[2 * i + 1]) == c) {
                    j = i;
                    rank = bits[i];
                }
        } else {
            if ((type & KC_VANILLA) == KC_VANILLA) {
                count = 4;
                if (!(c & 0x60)) {
                    /* 3.1 counts Alt twice for $80-$9F when it compares, and once afterwards */
                    n = c & 0x80 ? KCF_CONTROL | KCF_ALT : KCF_CONTROL;
                    for (i = 0; i < 4; i++)
                        if (bits[i] + bits[n] < rank && ctrlgives(&k, i, c)) {
                            j = i | n;
                            rank = bits[j];
                        }
                }
            }
            for (i = 0; i < count; i++)
                if (k.map[3 - (i & 3)] == c && bits[i] < rank) {
                    j = i;
                    rank = bits[i];
                }
        }
        if (j < 16) {
            best = 1;
            put(out, code, unpack(type, j));
        }
    }
    return best;
}

#define ALONE 0                         /* a dead key straight before the character */
#define PAIR  1                         /* the second one of a pair, after one with index d2 */
#define FIRST 2                         /* the first one of a pair: its own index is d2 */

/* the best dead key in that role (the lowest index, then 3.1's order) with which the character table t gives c: 0 if there is none */
static int deadkey(const struct KeyMap *km, const UBYTE *t, UBYTE c, UBYTE d2, int role, UBYTE *out)
{
    UWORD code, i;
    UBYTE rank = 5, v;
    UWORD d, low = 0x7FFF;
    const UBYTE *e;
    struct Key k;

    for (code = 0; code < 0x78; code++) {
        if (!getkey(km, code, &k) || (k.type & (KCF_DEAD | KCF_STRING)) != KCF_DEAD)
            continue;
        e = TABLE(&k);
        for (i = 1 << bits[k.type & 7]; i--;) {         /* pressed, not released; 3.1 starts at the end here */
            if (!(e[2 * i] & DPF_DEAD))
                continue;
            v = e[2 * i + 1];
            d = role == FIRST ? v & DP_2DINDEXMASK : deadindex(v, d2);
            if (d > low || (d == low && bits[i] >= rank))
                continue;
            if (role == FIRST ? d != d2 : t[d] != c || (role == PAIR && !(v >> DP_2DFACSHIFT)))
                continue;
            low = d;
            rank = bits[i];
            put(out, code, unpack(k.type, i));
        }
    }
    return rank < 5;
}

/* dead keys and a key for the character c: number of keys, 0 if there are none. step 0: one dead key, tables that have c
   near the start (quick, enough for most keymaps); 1: one dead key; 2: a pair */
static UWORD withdead(UBYTE c, const struct KeyMap *km, UBYTE *out, int step)
{
    UWORD code, i, count;
    UBYTE rank = 5, d, one[2], two[2];
    const UBYTE *t;
    struct Key k;

    for (code = 0; code < 0x78; code++) {
        if (!getkey(km, code, &k) || (k.type & (KCF_DEAD | KCF_STRING)) != KCF_DEAD)
            continue;
        count = 1 << bits[k.type & 15];
        for (i = 0; i < count; i++) {
            t = TABLE(&k);
            if (bits[i] >= rank || !(t[2 * i] & DPF_MOD))
                continue;
            t += (BYTE)t[2 * i + 1];
            if (step == 2) {
                for (d = 1; d < 16; d++)
                    if (deadkey(km, t, c, d, PAIR, two) && deadkey(km, t, c, d, FIRST, one))
                        break;
                if (d == 16)
                    continue;
                out[2] = two[0];
                out[3] = two[1];
            } else {
                if (!step) {
                    for (d = 1; d < 16 && t[d] != c; d++)
                        ;
                    if (d == 16)
                        continue;
                }
                if (!deadkey(km, t, c, 0, ALONE, one))
                    continue;
            }
            out[0] = one[0];
            out[1] = one[1];
            rank = bits[i];
            put(out + (step == 2 ? 4 : 2), code, unpack(k.type, i));
        }
    }
    return rank < 5 ? (step == 2 ? 3 : 2) : 0;
}

LONG k_mapansi(const UBYTE *s, LONG count, UBYTE *buf, LONG len, const struct KeyMap *km)
{
    LONG total = 0;
    UBYTE keys[6];
    UWORD n, used, i;

    while (count > 0) {
        used = single(s, count, km, keys);
        n = 1;
        if (!used) {
            used = 1;
            for (i = n = 0; i < 3 && !n; i++)
                n = withdead(*s, km, keys, i);
            if (!n)
                return 0;
        }
        if (total + n > len)
            return -1;
        for (i = 0; i < 2 * n; i++)
            *buf++ = keys[i];
        total += n;
        s += used;
        count -= used;
    }
    return total;
}
