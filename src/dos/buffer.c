/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: files with a buffer. Written from the autodocs and from the packets that 3.1's library sends (tests/dosfile.c), see docs/dos.md
 *
 * The buffer is either being read or being written. Reading: fh_Buf[fh_Pos] to fh_Buf[fh_End - 1] have been read from the file and not been asked for;
 * nothing there: fh_Pos -1, after the end of the file -2, and -3 if that end has been put back with UnGetC(). Writing: fh_Pos characters wait for the file,
 * fh_End is the size of the buffer. A program (EndCLI) sets fh_End to 0 while reading: nothing more is read then.
 * Which of the two is told by fh_Func3, see bufset in dos.h. */
#include "dos.h"
#include <dos/stdio.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define SysBase (*(struct ExecBase **)4)

struct handle { struct FileHandle h; LONG size; BPTR mem; };    /* what is really behind a file handle */
#define pos h.fh_Pos
#define end h.fh_End
#define FULL 2                  /* in fh_Link, as SetVBuf() */
#define NONE 4
#define MINE 0x80               /* the buffer is the program's */
#define MINSIZE 196

#define WRITING(f) ((f)->h.fh_Func3 == bufset.writing)
/* a buffer of its own, from setbuf(). The Shell also makes handles where fh_Buf is a command line: that is the Shell's, to be read and nothing else */
#define HASBUF(f) ((f)->h.fh_Buf && (f)->h.fh_Func1 == bufset.func1)
#define BUF(f) ((UBYTE *)BADDR((f)->h.fh_Buf))

static LONG ioerr(void) { return ((struct Process *)SysBase->ThisTask)->pr_Result2; }
static void copy(UBYTE *to, const UBYTE *from, LONG n) { if (n > 24) CopyMem((APTR)from, to, n); else while (--n >= 0) *to++ = *from++; }

static BOOL setbuf(struct handle *f, APTR mem, LONG size)
{
    if (mem) f->h.fh_Link = (struct Message *)((ULONG)f->h.fh_Link | MINE);
    else { if (!(mem = getmem(size))) { seterr(ERROR_NO_FREE_STORE); return 0; } f->h.fh_Link = (struct Message *)((ULONG)f->h.fh_Link & ~MINE); }
    f->h.fh_Buf = f->mem = MKBADDR(mem); f->size = size; f->h.fh_Func1 = bufset.func1; f->h.fh_Func2 = bufset.func2;
    return DOSTRUE;
}

/* writes the first n characters out. IoErr() is left alone if it works; what could not be written stays */
static BOOL out(struct handle *f, LONG n, struct DosLibrary *dos)
{
    LONG e = ioerr(), done = 0, r; UBYTE *b = BUF(f);
    while (done < n) { r = o_Write(&f->h, b + done, n - done, dos); if (r <= 0) break; done += r; }
    if (done) { if (f->pos > done) copy(b, b + done, f->pos - done); f->pos -= done; }
    if (done < n) return 0;
    seterr(e);
    return DOSTRUE;
}

static void idle(struct handle *f) { f->h.fh_Func3 = bufset.reading; f->pos = f->end = -1; }

/* what was read too far is given back to the file */
static void unread(struct handle *f, struct DosLibrary *dos) { if (f->pos >= 0 && f->end >= f->pos + bufset.fast) o_SeekFile(&f->h, f->pos - f->end, OFFSET_CURRENT, dos); }

static BOOL towrite(struct handle *f, struct DosLibrary *dos)
{
    if (WRITING(f)) return DOSTRUE;
    unread(f, dos);
    if (!HASBUF(f) && !setbuf(f, 0, f->size)) return 0;
    f->h.fh_Func3 = bufset.writing; f->pos = 0; f->end = f->size;
    return DOSTRUE;
}

/* is there a character to read? Gets some */
static BOOL more(struct handle *f, struct DosLibrary *dos)
{
    LONG r;
    if (WRITING(f)) { if (f->pos > 0) out(f, f->pos, dos); idle(f); }
    else {
        if (f->pos >= 0 && f->pos < f->end) return DOSTRUE;
        if (f->pos == -3) { f->pos = -2; return 0; }
        if (!f->end) return 0;
        if (!f->h.fh_Type) { f->pos = -2; return 0; }
        f->h.fh_Func3 = bufset.reading;
    }
    if (!HASBUF(f) && !setbuf(f, 0, f->size)) return 0;
    r = o_Read(&f->h, BUF(f), f->size, dos);
    if (r <= 0) { f->pos = -2; if (r < 0) f->end = -1; return 0; }
    f->pos = 0; f->end = r;
    return DOSTRUE;
}

/* FGetC() and FPutC() come here only if the buffer is empty or full, see glue.S */
LONG o_FGetC(struct handle *f, struct DosLibrary *dos)
{
    if (!f || !more(f, dos)) return -1;
    return BUF(f)[f->pos++];
}

LONG o_UnGetC(struct handle *f, LONG c, struct DosLibrary *dos)
{
    if (!f) return 0;
    if (WRITING(f)) { if (f->pos > 0) out(f, f->pos, dos); idle(f); return 0; }
    if (f->pos == -2) {
        if (c == -1) { f->pos = -3; return 0; }
        if (!f->h.fh_Buf) return 0;
        f->pos = 1; f->end = 1;                                 /* 3.1 writes in front of the buffer */
    }
    if (f->pos <= 0) return f->end || f->pos == -3 ? 0 : -1;
    f->pos--;
    if (c == -1) return -1;
    return BUF(f)[f->pos] = c;
}

STRPTR o_FGets(struct handle *f, STRPTR buf, LONG size, struct DosLibrary *dos)
{
    UBYTE *b = buf, *s, c = 0; LONG n, i;
    if (!f) return 0;
    if (size <= 0) return buf;
    for (size--; size > 0; size -= n) {
        if (!more(f, dos)) { if (b == buf) return 0; break; }
        n = f->end - f->pos; if (n > size) n = size;
        for (s = BUF(f) + f->pos, i = n; i > 0; ) { i--; if ((*b++ = c = *s++) == '\n') break; }
        f->pos += n - i;
        if (c == '\n') break;
    }
    *b = 0;
    return buf;
}

static inline ULONG mulu(UWORD a, UWORD b) { ULONG r = a; __asm("mulu.w %1,%0" : "+d"(r) : "d"(b) : "cc"); return r; }
static LONG times(ULONG a, ULONG b) { return (mulu(a >> 16, b) + mulu(a, b >> 16) << 16) + mulu(a, b); }
static LONG blocks(LONG done, LONG all, LONG size, LONG n) { LONG k = 0; if (done >= all) return n; while (done >= size) { done -= size; k++; } return k; }

LONG o_FRead(struct handle *f, UBYTE *b, LONG size, LONG n, struct DosLibrary *dos)
{
    LONG all, left, k;
    if (!f) return 0;
    if (!size) return n;
    for (all = left = times(size, n); left > 0; left -= k, b += k) {
        if (f->h.fh_Type && bufset.fast && left >= f->size && (WRITING(f) || f->pos != -3 && (f->pos < 0 || f->pos >= f->end))) {       /* much: straight to its place */
            if (WRITING(f) && f->pos > 0) out(f, f->pos, dos);
            idle(f);
            if ((k = o_Read(&f->h, b, left, dos)) <= 0) { f->pos = -2; break; }
            continue;
        }
        if (!more(f, dos)) break;
        k = f->end - f->pos; if (k > left) k = left;
        copy(b, BUF(f) + f->pos, k); f->pos += k;
    }
    return blocks(all - left, all, size, n);
}

/* how many of them got through */
static LONG put(struct handle *f, const UBYTE *s, LONG n, struct DosLibrary *dos)
{
    LONG k, i, left = n, lines, r;
    if (!f) return 0;
    if (!f->h.fh_Type) return n;
    if (!towrite(f, dos)) return 0;
    lines = (ULONG)f->h.fh_Link & NONE ? NONE : f->h.fh_Port && !((ULONG)f->h.fh_Link & FULL);
    while (left > 0) {
        if (f->pos >= f->end && !out(f, f->pos, dos)) break;
        if (bufset.fast && left >= f->size && !lines) {         /* much: straight from its place */
            LONG e = ioerr();
            if (f->pos > 0 && !out(f, f->pos, dos)) break;
            if ((r = o_Write(&f->h, (APTR)s, left, dos)) <= 0) break;
            seterr(e); s += r; left -= r; continue;
        }
        k = f->end - f->pos; if (k > left) k = left;
        i = 0;                                                  /* so many of the buffer must go at once */
        if (lines) {
            if (bufset.fast) { if (lines == NONE) i = k; else for (i = k; i > 0 && s[i - 1] != '\n'; i--) ; }
            else if (lines == NONE) i = k = 1; else { for (i = 0; i < k && s[i] != '\n'; i++) ; if (i < k) k = ++i; else i = 0; }
        }
        copy(BUF(f) + f->pos, s, k); if (i) i += f->pos; f->pos += k;
        if (i && !out(f, i, dos)) break;
        s += k; left -= k;
    }
    return n - left;
}

LONG o_FPutC(struct handle *f, LONG c, struct DosLibrary *dos)
{
    UBYTE b = c;
    return put(f, &b, 1, dos) == 1 ? c : -1;
}
LONG o_FPuts(struct handle *f, STRPTR s, struct DosLibrary *dos) { LONG n = len(s); if (!f) return -1; return put(f, s, n, dos) == n ? 0 : -1; }
LONG o_FWrite(struct handle *f, UBYTE *b, LONG size, LONG n, struct DosLibrary *dos) { LONG all; if (!f) return 0; if (!size) return n; all = times(size, n); return blocks(put(f, b, all, dos), all, size, n); }

LONG o_Flush(struct handle *f, struct DosLibrary *dos)
{
    if (!f) return -1;
    if (!f->h.fh_Type) return DOSTRUE;
    if (WRITING(f)) { if (f->pos > 0) out(f, f->pos, dos); }
    else if (f->pos != -1 || !f->end) { unread(f, dos); idle(f); }
    return DOSTRUE;                                             /* always, so say the autodocs */
}

LONG o_Seek(struct handle *f, LONG to, LONG mode, struct DosLibrary *dos)
{
    if (!f) { seterr(ERROR_INVALID_LOCK); return -1; }
    if (!f->h.fh_Type) return 0;
    o_Flush(f, dos);
    return o_SeekFile(&f->h, to, mode, dos);
}

static void freebuf(struct handle *f) { if (HASBUF(f) && !((ULONG)f->h.fh_Link & MINE)) freemem(BADDR(f->mem)); f->h.fh_Buf = 0; }

/* the handle is gone afterwards, whatever the answer is */
LONG o_Close(struct handle *f, struct DosLibrary *dos)
{
    LONG r = DOSTRUE, e = ioerr();
    if (!f) return 0;
    if (f->h.fh_Type) {
        if (WRITING(f) && f->pos > 0 && !out(f, f->pos, dos)) { r = 0; e = ioerr(); }
        if (!o_EndFile(&f->h, dos)) { if (r) e = ioerr(); r = 0; }
    }
    freebuf(f); o_FreeDosObject(DOS_FILEHANDLE, f); seterr(e);
    return r;
}

LONG o_SetVBuf(struct handle *f, UBYTE *mem, LONG type, LONG size, struct DosLibrary *dos)
{
    APTR old; LONG free;
    if (!f || type < BUF_LINE || type > BUF_NONE) return 1;
    if (size != -1 && f->h.fh_Type) {
        if (mem) { LONG skip = -(LONG)mem & 3; mem += skip; size -= skip; if (size <= 0) return 1; }
        else if (size < MINSIZE) size = MINSIZE;
        o_Flush(f, dos);
        old = HASBUF(f) ? BADDR(f->mem) : 0; free = !((ULONG)f->h.fh_Link & MINE);
        if (!setbuf(f, mem, size)) return -1;
        if (old && free) freemem(old);
        f->h.fh_Func3 = bufset.writing; f->pos = 0; f->end = size;
    }
    f->h.fh_Link = (struct Message *)((ULONG)f->h.fh_Link & ~(FULL | NONE) | type << 1);
    return 0;
}

/* ---- text with values in it ---- */

struct Fmt { UBYTE *p, *stop; struct handle *f; struct DosLibrary *dos; LONG n; UBYTE b[128]; };       /* p and stop: glue.S knows them */
void fmtfull(struct Fmt *t) { LONG k = t->p - t->b; if (t->n >= 0) t->n = put(t->f, t->b, k, t->dos) == k ? t->n + k : -1; t->p = t->b; }
extern void fmtput(void);

LONG o_VFPrintf(struct handle *f, STRPTR s, LONG *a, struct DosLibrary *dos)
{
    struct Fmt t; t.p = t.b; t.stop = t.b + sizeof(t.b); t.f = f; t.dos = dos; t.n = 0;
    RawDoFmt(s, a, fmtput, &t);
    if (t.p == t.b) return t.n;
    t.p--; fmtfull(&t);                                         /* without the zero at the end */
    return t.n;
}

static void one(struct Fmt *t, UBYTE c) { *t->p++ = c; if (t->p == t->stop) fmtfull(t); }
static void number(struct Fmt *t, ULONG v, UWORD base, LONG width, UBYTE fill, BOOL sign)
{
    UBYTE b[12]; LONG n = 0, i;
    do { UWORD r = udiv(&v, base); b[n++] = r < 10 ? r + '0' : r - 10 + 'A'; } while (v);
    if (sign) b[n++] = '-';
    if (fill == '0' && n > width) n = width;                    /* octal and hexadecimal: the last digits */
    for (i = n; i < width; i++) one(t, fill);
    while (n > 0) one(t, b[--n]);
}

/* the formats of BCPL */
LONG o_VFWritef(struct handle *f, UBYTE *s, LONG *a, struct DosLibrary *dos)
{
    struct Fmt t; UBYTE c, *q; LONG w; t.p = t.b; t.stop = t.b + sizeof(t.b); t.f = f; t.dos = dos; t.n = 0;
    while ((c = *s++)) {
        if (c != '%') { one(&t, c); continue; }
        if (!(c = up(*s++))) break;
        w = 0;
        if (c == 'T' || c == 'O' || c == 'X' || c == 'I' || c == 'U') { if (!*s) break; w = *s++; w -= w <= '9' ? '0' : 'A' - 10; }
        switch (c) {
        case 'S': case 'T': for (q = (UBYTE *)*a++; *q; w--) one(&t, *q++); for (; c == 'T' && w > 0; w--) one(&t, ' '); break;
        case 'C': one(&t, *a++); break;
        case 'O': number(&t, *a++, 8, w, '0', 0); break;
        case 'X': number(&t, *a++, 16, w, '0', 0); break;
        case 'U': number(&t, *a++, 10, w, ' ', 0); break;
        case 'I': case 'N': { LONG v = *a++; number(&t, v < 0 ? -v : v, 10, w, ' ', v < 0); } break;
        case '$': a++; break;
        default: one(&t, s[-1]);
        }
    }
    fmtfull(&t);
    return t.n;
}

LONG o_PrintFault(LONG code, STRPTR head, struct DosLibrary *DOSBase)
{
    struct handle *f = BADDR(Output()); UBYTE b[128];
    if (!code) return DOSTRUE;
    if (head) { o_FPuts(f, head, DOSBase); o_FPuts(f, ": ", DOSBase); }
    o_Fault(code, 0, b, sizeof(b), DOSBase); o_FPuts(f, b, DOSBase); o_FPuts(f, "\n", DOSBase);
    seterr(code);
    return systext(code, DOSBase) ? DOSTRUE : 0;
}
