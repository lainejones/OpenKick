/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("type", "FROM/A/M,TO/K,OPT/K,HEX/S,NUMBER/S")
#define SIZE 4096
static LONG cant(struct Cmd *b, const char *name) { LONG e = IoErr(); say("TYPE can't open %s\n", name); if (e) { SetIoErr(e); fault(b, NULL); } return 10; }
static LONG stopped(struct Cmd *b) { if (!CheckSignal(SIGBREAKF_CTRL_C)) return 0; Flush(Output()); SetIoErr(ERROR_BREAK); fault(b, NULL); return 10; }
static LONG hex(struct Cmd *b, BPTR in, BPTR out, UBYTE *buf)
{
    static const char digit[] = "0123456789ABCDEF"; ULONG at = 0; LONG n, i, k;
    while ((n = FRead(in, buf, 1, 16)) > 0) {
        char line[80]; char *p = line;
        for (i = at > 0xffff ? 28 : 12; i >= 0; i -= 4) *p++ = digit[at >> i & 15];
        *p++ = ':'; *p++ = ' ';
        for (i = 0; i < 16; i++) {
            if (i < n) { *p++ = digit[buf[i] >> 4]; *p++ = digit[buf[i] & 15]; } else { *p++ = ' '; *p++ = ' '; }
            if ((i & 3) == 3) *p++ = ' ';
        }
        for (k = 0; k < 3; k++) *p++ = ' ';
        for (i = 0; i < 21; i++) *p++ = i >= n ? ' ' : (buf[i] & 127) < 32 || (buf[i] & 127) == 127 ? '.' : buf[i];
        *p++ = '\n'; at += n;
        if (FWrite(out, line, 1, p - line) != p - line) return cant(b, STR(1) ? STR(1) : "*");
        if ((i = stopped(b))) return i;
    }
    return 0;
}
static LONG text(struct Cmd *b, BPTR in, BPTR out, UBYTE *buf, LONG number)
{
    LONG n, i, from, last = '\n', line = 0, rc;
    while ((n = Read(in, buf, SIZE)) > 0) {
        for (from = 0; from < n; from = i) {
            if (number && last == '\n') { line++; VFPrintf(out, "%5ld ", &line); }
            for (i = from; i < n && buf[i] != '\n'; i++) ;
            if (i < n) i++;
            if (FWrite(out, buf + from, 1, i - from) != i - from) return cant(b, STR(1) ? STR(1) : "*");
            last = buf[i - 1];
            if ((rc = stopped(b))) return rc;
        }
    }
    if (last != '\n') FPutC(out, '\n');
    return 0;
}
static LONG start(struct Cmd *b)
{
    char **from, *o; struct AnchorPath *ap = NULL; LONG rc = 0, e; BPTR in, out = Output(); UBYTE *buf = NULL;
    for (o = STR(2); o && *o; o++) if ((*o | 32) == 'h') b->a[3] = 1; else if ((*o | 32) == 'n') b->a[4] = 1; else say("Option '%lc' ignored\n", (LONG)*o);
    if (b->a[3] && b->a[4]) { PutStr("Type can't do both HEX and NUMBER\n"); return 5; }
    if (!(buf = AllocVec(SIZE, MEMF_PUBLIC)) || !(ap = c_anchor(b, NULL))) { FreeVec(buf); SetIoErr(ERROR_NO_FREE_STORE); return fault(b, NULL); }
    for (from = LIST(0); *from && !rc; from++) {
        c_anchor(b, ap);
        e = MatchFirst(*from, ap);
        if (e) { SetIoErr(e == ERROR_NO_MORE_ENTRIES ? 0 : e); rc = cant(b, *from); if (e == ERROR_NO_MORE_ENTRIES) rc = 0; }
        for (; !e && !rc; e = MatchNext(ap)) {
            char *name = *ap->ap_Buf ? (char *)ap->ap_Buf : *from;
            if (!(in = Open(name, MODE_OLDFILE))) { rc = cant(b, name); break; }
            if (STR(1) && out == Output() && !(out = Open(STR(1), MODE_NEWFILE))) { out = Output(); rc = cant(b, STR(1)); }
            else rc = b->a[3] ? hex(b, in, out, buf) : text(b, in, out, buf, b->a[4]);
            Close(in);
        }
        MatchEnd(ap);
    }
    if (out != Output()) Close(out);
    FreeVec(ap); FreeVec(buf);
    return rc;
}
