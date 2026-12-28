/* SPDX-License-Identifier: MPL-2.0 */
#define EXTRA struct Library *util; UBYTE *p; LONG open;
#include "cmd.h"
#include <utility/utility.h>
#include <proto/utility.h>
#define UtilityBase (b->util)
COMMAND("eval", "VALUE1/A,OP,VALUE2/M,TO/K,LFORMAT/K")
/* from left to right, brackets first; what is not understood ends it */
static LONG calc(struct Cmd *b);
static void blanks(struct Cmd *b) { while (*b->p == ' ' || *b->p == '\t') b->p++; }
static LONG value(struct Cmd *b)
{
    LONG n = 0, d; UBYTE c; WORD base = 10;
    blanks(b); c = *b->p;
    if (c == '-') { b->p++; return -value(b); }
    if (c == '+') { b->p++; return value(b); }
    if (c == '~') { b->p++; return ~value(b); }
    if (c == '(') {
        b->p++; n = calc(b); blanks(b);
        if (*b->p == ')') b->p++; else PutStr("Mismatched parenthesis\n");
        return n;
    }
    if (c == '\'') { if (b->p[1]) { n = b->p[1]; b->p += 2; } return n; }
    if (c == '#' || c == '0') { base = 8; b->p++; if ((*b->p | 32) == 'x') { base = 16; b->p++; } }
    for (;; b->p++) {
        c = *b->p | 32; d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99;
        if (*b->p < '0' || d >= base) return n;
        n = SMult32(n, base) + d;
    }
}
static LONG calc(struct Cmd *b)
{
    static const char ops[] = "mod\0lsh\0rsh\0xor\0eqv"; LONG n = value(b), m; WORD op, i, k;
    for (;;) {
        blanks(b); op = *b->p;
        for (i = 0; i < 20; i += 4) { for (k = 0; k < 3 && (b->p[k] | 32) == ops[i + k]; k++) ; if (k == 3) { op = i; b->p += 2; break; } }
        if (i == 20 && op != '+' && op != '-' && op != '*' && op != '/' && op != '%' && op != '&' && op != '|') return n;
        b->p++; m = value(b);
        switch (op) {
        case '+': n += m; break;
        case '-': n -= m; break;
        case '*': n = SMult32(n, m); break;
        case '/': n = m ? SDivMod32(n, m) : 0; break;
        case '%': case 0: if (m) { LONG q = SDivMod32(n, m); n -= SMult32(q, m); } else n = 0; break;
        case '&': n &= m; break;
        case '|': n |= m; break;
        case 4: n = m > 31 ? 0 : n << m; break;
        case 8: n >>= m > 31 ? 31 : m; break;
        case 12: n ^= m; break;
        case 16: n = ~(n ^ m); break;
        }
    }
}
static LONG start(struct Cmd *b)
{
    char *t, *o, **l = LIST(2), *f = STR(4) ? STR(4) : "%n\n"; LONG n, len = c_len(STR(0)) + 2; BPTR out = Output();
    if (!(UtilityBase = OpenLibrary("utility.library", 37))) return FAIL;
    if (STR(1)) len += c_len(STR(1));
    if (l) for (; *l; l++) len += c_len(*l) + 1;
    if (!(t = AllocVec(len, MEMF_PUBLIC))) { CloseLibrary(UtilityBase); SetIoErr(ERROR_NO_FREE_STORE); return fault(b, NULL); }
    o = t;
#define ADD(s) { char *s_ = s; while (*s_) *o++ = *s_++; }
    ADD(STR(0)) if (STR(1)) ADD(STR(1))
    if ((l = LIST(2))) for (; *l; l++) { ADD(*l) *o++ = ' '; }
    *o = 0; b->p = t; n = calc(b);
    FreeVec(t); CloseLibrary(UtilityBase);
    for (o = f; *o; o++) if (*o == '%') { o++; if (!*o || !((*o | 32) == 'n' || (*o | 32) == 'x' || (*o | 32) == 'o' || (*o | 32) == 'c' || *o == '%')) { PutStr("Invalid LFORMAT string\n"); return 0; } }
    if (STR(3) && !(out = Open(STR(3), MODE_NEWFILE))) { b->err = IoErr(); say("Cannot open output file %s\n", STR(3)); return FAIL; }
    for (o = f; *o; o++) {
        UBYTE c = o[0] == '%' ? o[1] | 32 : 0;
        if (!c) { FPutC(out, (UBYTE)*o); continue; }
        o++;
        if (*o == '%') FPutC(out, '%');
        else if (c == 'c') FPutC(out, (UBYTE)n);
        else if (c == 'n') VFPrintf(out, "%ld", &n);
        else {                                   /* the number of digits; without one, as many as it takes (3.1: one, and the next character is lost) */
            WORD bits = c == 'x' ? 4 : 3, k = 0, sh = 0;
            if (o[1] >= '1' && o[1] <= '9') k = *++o - '0';
            else do { k++; sh += bits; } while (sh < 32 && (ULONG)n >> sh);
            { WORD j; for (sh = 0, j = 1; j < k; j++) sh += bits; }
            for (; k--; sh -= bits) { UBYTE d = sh > 31 ? 0 : ((ULONG)n >> sh) & ((1 << bits) - 1); FPutC(out, d + (d > 9 ? 'A' - 10 : '0')); }
        }
    }
    if (STR(3)) Close(out);
    return 0;
}
