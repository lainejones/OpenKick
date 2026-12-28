/* SPDX-License-Identifier: MPL-2.0 */
/* The line editor: keys and drawing. Moves on the screen are all relative, so it does not matter where the window scrolls. */
#include "edit.h"

static LONG len(const char *s) { const char *p = s; while (*p) p++; return p - s; }
static void move(char *to, const char *from, LONG n)
{
    if (to < from) while (n-- > 0) *to++ = *from++;
    else for (to += n, from += n; n-- > 0; ) *--to = *--from;
}
static UBYTE low(UBYTE c) { return c >= 'A' && c <= 'Z' ? c | 32 : c; }

void ed_flush(struct Ed *b) { if (b->nout) ed_write(b, b->outbuf, b->nout); b->nout = 0; }
static void put(struct Ed *b, char c) { if (b->nout == sizeof b->outbuf) ed_flush(b); b->outbuf[b->nout++] = c; }
void ed_out(struct Ed *b, const char *s, LONG n) { while (n-- > 0) put(b, *s++); }
static void csi(struct Ed *b, UWORD n, char c)
{
    char t[6]; WORD i = 0;
    put(b, (char)0x9b);
    if (n != 1) { do t[i++] = '0' + n % 10; while (n /= 10); while (i) put(b, t[--i]); }
    put(b, c);
}

static void go(struct Ed *b, LONG to)            /* the cursor to a place in the line that is on the screen already */
{
    UWORD p = b->col + b->at, q = b->col + to, w = b->width; WORD d = q / w - p / w;
    if (d) {
        if (d < 0) csi(b, -d, 'A'); else csi(b, d, 'B');
        put(b, '\r');
        if (q % w) csi(b, q % w, 'C');
    } else if (q > p) csi(b, q - p, 'C');
    else if (q < p) csi(b, p - q, 'D');
    b->at = to;
}
/* the text from 'from' on is new; then the cursor goes to 'cur' */
static void draw(struct Ed *b, const char *text, LONG n, LONG from, LONG cur)
{
    if (from > b->shown) from = b->shown;
    if (from > n) from = n;
    if (from < n || n < b->shown) {
        go(b, from);
        ed_out(b, text + from, n - from);
        /* at the right edge consoles do not agree where the cursor is: one more character says it */
        if (n > from && !((UWORD)(b->col + n) % b->width)) { put(b, ' '); put(b, '\r'); }
        b->at = n;
        if (n < b->shown) { put(b, (char)0x9b); put(b, 'J'); }
        b->shown = n;
    }
    go(b, cur);
}
static LONG ask(struct Ed *b);
void ed_redraw(struct Ed *b)                     /* on a new screen line: the prompt and all of the line */
{
    UWORD w = b->width, c = b->col;
    if (b->call->prompt) ed_out(b, b->call->prompt, len(b->call->prompt));
    ed_flush(b);
    if (!ask(b)) b->width = w, b->col = c;
    b->at = b->shown = 0;
    draw(b, b->line, b->len, 0, b->cur);
}

/* gone characters at pos make way for n new ones, the cursor goes behind them */
void ed_change(struct Ed *b, LONG pos, LONG gone, const char *text, LONG n, WORD kind)
{
    if (b->len - gone + n > b->room - 1) { put(b, 7); return; }
    if (kind != b->kind || kind == K_OTHER) { move(b->undo, b->line, b->ulen = b->len); b->ucur = b->cur; }
    b->kind = kind;
    move(b->line + pos + n, b->line + pos + gone, b->len - pos - gone);
    move(b->line + pos, text, n);
    b->len += n - gone; b->cur = pos + n;
    draw(b, b->line, b->len, pos, b->cur);
}
static void whole(struct Ed *b, const char *text, LONG n) { ed_change(b, 0, b->len, text, n < b->room ? n : b->room - 1, K_OTHER); }
static void cut(struct Ed *b, LONG from, LONG to)
{
    LONG n = to - from;
    if (n <= 0) return;
    if (n > (LONG)sizeof b->cut - 1) n = sizeof b->cut - 1;
    move(b->cut, b->line + from, n); b->cut[n] = 0;
    ed_change(b, from, to - from, "", 0, K_OTHER);
}

/* ------------------------------------------------------------------ history: lines with a \n behind each, the newest at the end */

static LONG back(struct Ed *b, LONG p) { if (p > 0) for (p--; p > 0 && b->hist[p - 1] != '\n'; ) p--; return p; }
static LONG hsize(struct Ed *b, LONG p) { LONG n = 0; while (p + n < b->hlen && b->hist[p + n] != '\n') n++; return n; }
static void remember(struct Ed *b)
{
    LONG n = b->len, p = back(b, b->hlen), k;
    for (k = 0; k < n && b->line[k] == ' '; k++) ;
    if (k == n || n > HIST / 4) return;
    if (hsize(b, p) == n && b->hlen) { for (k = 0; k < n && b->hist[p + k] == b->line[k]; k++) ; if (k == n) return; }
    while (b->hlen + n + 1 > HIST) {             /* the oldest goes */
        k = hsize(b, 0) + 1;
        move(b->hist, b->hist + k, b->hlen -= k); b->hold = b->hold > k ? b->hold - k : 0;
    }
    move(b->hist + b->hlen, b->line, n); b->hlen += n; b->hist[b->hlen++] = '\n';
}
static void show(struct Ed *b, LONG p)
{
    if (b->hpos == b->hlen) move(b->was, b->line, b->wlen = b->len);            /* what was being typed comes back at the bottom */
    b->hpos = p;
    if (p == b->hlen) whole(b, b->was, b->wlen); else whole(b, b->hist + p, hsize(b, p));
}
static void older(struct Ed *b, LONG same)       /* same: only lines that start with what stands before the cursor */
{
    LONG p = b->hpos, k, n = b->cur;
    while (p > 0) {
        p = back(b, p);
        if (same) { for (k = 0; k < n && low(b->hist[p + k]) == low(b->line[k]); k++) ; if (k < n) continue; }
        show(b, p);
        if (same) { b->cur = n < b->len ? n : b->len; go(b, b->cur); }
        return;
    }
    put(b, 7);
}
static void newer(struct Ed *b)
{
    if (b->hpos >= b->hlen) { put(b, 7); return; }
    show(b, b->hpos + hsize(b, b->hpos) + 1);
}

static LONG key(struct Ed *b);
/* Ctrl-R: letters are looked for anywhere in the older lines. Gives back the key that ended it, 0: none */
static LONG search(struct Ed *b)
{
    char pat[32]; LONG n = 0, p = b->hlen, q, k, i, c, m, len0;
    pat[0] = 0;
    for (;;) {
        char *t = b->tmp; const char *s = "(find ";
        while (*s) *t++ = *s++;
        for (i = 0; i < n; i++) *t++ = pat[i];
        *t++ = ')'; *t++ = ' ';
        len0 = t - b->tmp; m = p < b->hlen ? hsize(b, p) : 0;
        if (len0 + m > b->room - 1) m = b->room - 1 - len0;
        move(t, b->hist + p, m);
        draw(b, b->tmp, len0 + m, 0, len0 - 2);
        ed_flush(b);
        c = key(b);
        if (c == 18 || (c >= ' ' && c < 256 && c != 127) || c == 8) {
            if (c == 8) { if (n) n--; p = b->hlen; }
            else if (c != 18) { if (n < (LONG)sizeof pat) pat[n++] = c; if (p < b->hlen) p += hsize(b, p) + 1; }
            for (q = p; n && q > 0; ) {
                LONG z;
                q = back(b, q); z = hsize(b, q);
                for (i = 0; i + n <= z; i++) { for (k = 0; k < n && low(b->hist[q + i + k]) == low(pat[k]); k++) ; if (k == n) break; }
                if (i + n <= z) { p = q; break; }
                if (!q) { put(b, 7); if (c != 18) p = b->hlen; }
            }
            continue;
        }
        if (c == 3 || c == 7 || p == b->hlen) { draw(b, b->line, b->len, 0, b->cur); return c == 3 || c == 7 ? 0 : c; }
        m = hsize(b, p); b->hpos = p;            /* taken over */
        move(b->undo, b->line, b->ulen = b->len); b->ucur = b->cur; b->kind = K_OTHER;
        if (m > b->room - 1) m = b->room - 1;
        move(b->line, b->hist + p, b->len = m); b->cur = m;
        draw(b, b->line, b->len, 0, b->cur);
        return c == 27 ? 0 : c;
    }
}

/* ------------------------------------------------------------------ keys */

enum { UP = 256, DOWN, RIGHT, LEFT, SUP, SDOWN, SRIGHT, SLEFT, STAB, PASTE, CLOSE, SIZE, OTHER };

static LONG next(struct Ed *b, LONG wait)
{
    while (b->pleft > 0) { UBYTE c = *b->pasted++; b->pleft--; if (c == '\t') c = ' '; if (c == '\n' || (c >= 32 && c < 127) || c >= 160) return c; }
    if (b->qout < b->qin) return b->queue[b->qout++];
    b->qin = b->qout = 0;
    return ed_read(b, wait);
}

/* a sequence behind CSI: its last character, the ones before in t */
static LONG sequence(struct Ed *b, UBYTE *t, LONG room)
{
    LONG c, n = 0;
    while ((c = ed_read(b, 1)) >= 0 && c < 64) if (n < room - 1) t[n++] = c;
    t[n] = 0;
    return c;
}
static LONG key(struct Ed *b)
{
    LONG c = next(b, 0), last = 0, no = 0, first = 1;
    if (c == 27) { c = next(b, 1); if (c != '[') return c < 0 ? 27 : OTHER; c = 0x9b; }
    if (c != 0x9b) return c < 0 ? -1 : c;
    while ((c = next(b, 1)) >= 0 && c < 64) {
        last = c;
        if (c == ';') first = 0; else if (first && c >= '0' && c <= '9') no = (no << 3) + no + no + c - '0';
    }
    switch (c) {
    case 'A': return last == ' ' ? SLEFT : UP;
    case '@': return last == ' ' ? SRIGHT : OTHER;
    case 'B': return DOWN;
    case 'C': return RIGHT;
    case 'D': return LEFT;
    case 'T': return SUP;
    case 'S': return SDOWN;
    case 'Z': return STAB;
    case '|': return no == 11 ? CLOSE : no == 12 ? SIZE : OTHER;          /* the window: closed, another size */
    case 'v': return PASTE;                                              /* CSI 0 v: ConClip says that there is something to paste */
    }
    return OTHER;
}
static LONG number(UBYTE **p) { LONG n = 0; while (**p >= '0' && **p <= '9') n = (n << 3) + n + n + *(*p)++ - '0'; if (**p == ';') (*p)++; return n; }

/* where the cursor is and how wide the window: the console says it. What was typed meanwhile is kept */
static LONG ask(struct Ed *b)
{
    UBYTE t[20], *p; LONG c, got = 0;
    ed_write(b, "\2336n\2330 q", 7);
    b->width = 0;
    while (got < 2) {
        if ((c = ed_read(b, 1)) < 0) return 0;
        if (c == 27) { if ((c = ed_read(b, 1)) != '[') continue; c = 0x9b; }
        if (c == 0x9b) {
            c = sequence(b, t, sizeof t); p = t;
            if (c == 'R') { number(&p); b->col = number(&p) - 1; got++; continue; }
            if (c == 'r') { number(&p); number(&p); number(&p); b->width = number(&p); got++; continue; }
            if (c < 0) return 0;
            if (b->qin < 40) { b->queue[b->qin++] = 0x9b; for (p = t; *p; ) b->queue[b->qin++] = *p++; b->queue[b->qin++] = c; }
            continue;
        }
        if (b->qin < (WORD)sizeof b->queue) b->queue[b->qin++] = c;
    }
    return b->width > 1 && b->col < b->width;
}

static LONG wordleft(struct Ed *b)
{
    LONG p = b->cur;
    while (p > 0 && b->line[p - 1] == ' ') p--;
    while (p > 0 && b->line[p - 1] != ' ' && (b->line[p - 1] != '/' || p == b->cur) && (b->line[p - 1] != ':' || p == b->cur)) p--;
    return p;
}
static LONG wordright(struct Ed *b)
{
    LONG p = b->cur;
    while (p < b->len && b->line[p] == ' ') p++;
    while (p < b->len && b->line[p] != ' ') if (b->line[p++] == '/' || b->line[p - 1] == ':') break;
    return p;
}

LONG ed_line(struct Ed *b)
{
    LONG c, p; char ch;
    b->len = b->cur = b->at = b->shown = 0; b->kind = K_NONE; b->ulen = b->ucur = 0; b->tabs = 0; b->hpos = b->hlen; b->nout = 0;
    if (!ask(b)) return -3;
    for (;;) {
        ed_flush(b);
        c = key(b);
again:
        if (c != 9) b->tabs = 0;
        switch (c) {
        case CLOSE: case -1: go(b, b->len); ed_flush(b); return -1;
        case 28: if (b->len) break; ed_flush(b); return -1;                                             /* Ctrl-\ */
        case 13: case 10:
            go(b, b->len); put(b, '\n'); ed_flush(b); remember(b); b->line[b->len] = 0; return b->len;
        case 3: go(b, b->len); put(b, '\n'); ed_flush(b); b->line[0] = 0; return 0;                      /* Ctrl-C: the line is dropped */
        case 8: if (b->cur) ed_change(b, b->cur - 1, 1, "", 0, K_DEL); break;
        case 127: if (b->cur < b->len) ed_change(b, b->cur, 1, "", 0, K_DEL); break;
        case LEFT: if (b->cur) go(b, --b->cur); b->kind = K_NONE; break;
        case RIGHT: if (b->cur < b->len) go(b, ++b->cur); b->kind = K_NONE; break;
        case SLEFT: case 1: go(b, b->cur = 0); b->kind = K_NONE; break;                                  /* Ctrl-A */
        case SRIGHT: case 26: go(b, b->cur = b->len); b->kind = K_NONE; break;                           /* Ctrl-Z */
        case 15: go(b, b->cur = wordleft(b)); b->kind = K_NONE; break;                                   /* Ctrl-O */
        case 16: go(b, b->cur = wordright(b)); b->kind = K_NONE; break;                                  /* Ctrl-P */
        case UP: older(b, 0); break;
        case SUP: older(b, 1); break;
        case DOWN: newer(b); break;
        case SDOWN: if (b->hpos < b->hlen) show(b, b->hlen); break;
        case 23: p = wordleft(b); cut(b, p, b->cur); break;                                              /* Ctrl-W */
        case 11: cut(b, b->cur, b->len); break;                                                          /* Ctrl-K */
        case 21: cut(b, 0, b->cur); break;                                                               /* Ctrl-U */
        case 2: case 24: cut(b, 0, b->len); break;                                                       /* Ctrl-B, Ctrl-X */
        case 25: if ((p = len(b->cut))) ed_change(b, b->cur, 0, b->cut, p, K_OTHER); break;              /* Ctrl-Y */
        case 20:                                                                                         /* Ctrl-T: undo, and again */
            p = b->ucur; move(b->tmp, b->undo, c = b->ulen);
            ed_change(b, 0, b->len, b->tmp, c, K_OTHER); go(b, b->cur = p); break;
        case 12: put(b, 12); ed_redraw(b); break;                                                        /* Ctrl-L */
        case 18: if ((c = search(b))) goto again; break;                                                 /* Ctrl-R */
        case SIZE: go(b, b->len); put(b, '\n'); ed_redraw(b); break;
        case PASTE: ed_paste(b); break;
        case 9: ed_complete(b, b->tabs++); break;
        default:
            if ((c >= 32 && c < 127) || (c >= 160 && c < 256)) { ch = c; ed_change(b, b->cur, 0, &ch, 1, K_TYPE); }
        }
    }
}
