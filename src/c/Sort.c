/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("sort", "FROM/A,TO/A,COLSTART/K,CASE/S,NUMERIC/S")
struct Line { struct Line *next; UBYTE *s; };
/* lines end with 0 in memory. The sort is stable: equal lines stay in their order, which 3.1 mixes */
static LONG number(UBYTE *s)
{
    LONG n = 0, neg = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { neg = 1; s++; }
    for (; *s >= '0' && *s <= '9'; s++) n = (n << 3) + (n << 1) + *s - '0';
    return neg ? -n : n;
}
static LONG after(struct Cmd *b, UBYTE *x, UBYTE *y)
{
    LONG i;
    for (i = b->a[2]; i > 1 && *x; i--) x++;
    for (i = b->a[2]; i > 1 && *y; i--) y++;
    if (b->a[4]) return number(x) > number(y);
    for (; ; x++, y++) {
        UBYTE c = *x, d = *y;
        if (!b->a[3]) { c = c_up(c); d = c_up(d); }
        if (c != d) return c > d;
        if (!c) return 0;
    }
}
static struct Line *merge(struct Cmd *b, struct Line *x, struct Line *y)
{
    struct Line *first = NULL, **end = &first;
    while (x && y) { struct Line **from = after(b, x->s, y->s) ? &y : &x; *end = *from; *from = (*from)->next; end = &(*end)->next; }
    *end = x ? x : y;
    return first;
}
static LONG cant(struct Cmd *b, LONG n) { b->err = IoErr(); say("Can't open %s\n", STR(n)); return 10; }
static LONG start(struct Cmd *b)
{
    BPTR f = Open(STR(0), MODE_OLDFILE); LONG size, n, i, lines = 1, rc = 0; UBYTE *t = NULL, *p; struct Line *l = NULL, *pile[32], *x; char *c;
    for (n = 0, c = STR(2); c && *c >= '0' && *c <= '9'; c++) n = (n << 3) + (n << 1) + *c - '0';
    b->a[2] = n;
    if (!f) return cant(b, 0);
    if (Seek(f, 0, OFFSET_END) < 0 || (size = Seek(f, 0, OFFSET_BEGINNING)) < 0) { n = cant(b, 0); Close(f); return n; }
    if (!size) { Close(f); PutStr("Input file is empty\n"); return 10; }
    if (!(t = AllocVec(size + 1, MEMF_PUBLIC))) SetIoErr(ERROR_NO_FREE_STORE);
    n = t ? Read(f, t, size) : -1;
    if (n != size) { if (t && n >= 0) SetIoErr(ERROR_SEEK_ERROR); fault(b, STR(0)); Close(f); FreeVec(t); return 10; }
    Close(f);
    if (t[size - 1] != '\n') t[size++] = '\n';
    for (i = 0; i < size; i++) if (t[i] == '\n') { t[i] = 0; lines++; } 
    if (!(l = AllocVec(lines * 8, MEMF_PUBLIC))) { FreeVec(t); SetIoErr(ERROR_NO_FREE_STORE); fault(b, NULL); return 10; }
    for (i = 0; i < 32; i++) pile[i] = NULL;
    for (n = 0, p = t; p < t + size; n++) {
        x = &l[n]; x->next = NULL; x->s = p;
        while (*p++) ;
        for (i = 0; pile[i]; i++) { x = merge(b, pile[i], x); pile[i] = NULL; }
        pile[i] = x;
        if (CheckSignal(SIGBREAKF_CTRL_C)) { SetIoErr(ERROR_BREAK); fault(b, NULL); rc = 10; goto end; }
    }
    for (x = NULL, i = 0; i < 32; i++) if (pile[i]) x = merge(b, pile[i], x);
    if (!(f = Open(STR(1), MODE_NEWFILE))) rc = cant(b, 1);
    else {
        SetIoErr(0);
        for (; x; x = x->next) if (FPuts(f, x->s) || FPutC(f, '\n') < 0) { fault(b, STR(1)); rc = 10; break; }
        if (!Close(f) && !rc) { fault(b, STR(1)); rc = 10; }
    }
end:
    FreeVec(l); FreeVec(t);
    return rc;
}
