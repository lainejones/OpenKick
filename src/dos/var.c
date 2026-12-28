/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: variables. The local ones hang on the process, sorted; the global ones are files in ENV:, the kept ones in ENVARC: as well. See docs/dos.md */
#include "dos.h"
#include <dos/var.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define SysBase (*(struct ExecBase **)4)

static struct Process *self(void) { return (struct Process *)SysBase->ThisTask; }

/* <0, 0, >0; letters above 127 come first, as in 3.1 */
static LONG order(const UBYTE *a, const UBYTE *b)
{
    BYTE x, y;
    for (;;) {
        x = *a++; y = *b++;
        if (x == y) { if (!x) return 0; continue; }
        if ((x = up(x)) != (y = up(y))) return x - y;
    }
}

struct LocalVar *o_FindVar(STRPTR name, ULONG type)
{
    struct LocalVar *v;
    for (v = (struct LocalVar *)self()->pr_LocalVars.mlh_Head; v->lv_Node.ln_Succ; v = (struct LocalVar *)v->lv_Node.ln_Succ)
        if (v->lv_Node.ln_Type == (UBYTE)type && !order(name, v->lv_Node.ln_Name)) return v;
    seterr(ERROR_OBJECT_NOT_FOUND);
    return 0;
}

/* The end of a process frees these too: the node with its name is one AllocVec(), the value an AllocMem() of lv_Len */
static void freeval(struct LocalVar *v) { if (v->lv_Value) FreeMem(v->lv_Value, v->lv_Len); }

static LONG setlocal(STRPTR name, UBYTE *buf, LONG size, LONG flags)
{
    struct LocalVar *v = 0, *p; struct MinList *list = &self()->pr_LocalVars; UBYTE *val = 0; LONG old = self()->pr_Result2;
    if (size && !(val = AllocMem(size, MEMF_ANY))) { seterr(ERROR_NO_FREE_STORE); return 0; }
    if (!(v = o_FindVar(name, flags))) {
        LONG n = len(name) + 1; UBYTE *s;
        if (!(v = AllocVec(sizeof(*v) + n, MEMF_CLEAR))) { if (val) FreeMem(val, size); seterr(ERROR_NO_FREE_STORE); return 0; }
        s = (UBYTE *)(v + 1); CopyMem(name, s, n); v->lv_Node.ln_Name = s; v->lv_Node.ln_Type = flags;
        for (p = (struct LocalVar *)list->mlh_Head; p->lv_Node.ln_Succ && order(p->lv_Node.ln_Name, name) <= 0; p = (struct LocalVar *)p->lv_Node.ln_Succ) ;
        Insert((struct List *)list, &v->lv_Node, p->lv_Node.ln_Pred);
    }
    if (val) CopyMem(buf, val, size);                           /* buf may be the old value */
    freeval(v); v->lv_Value = val; v->lv_Len = size; v->lv_Flags = flags & GVF_BINARY_VAR;
    seterr(old);
    return DOSTRUE;
}

/* ---- global ones ---- */
#define FAILED 0                /* not even opened */
#define BAD 1
#define GOOD 2

/* the directory for a name with slashes, the deepest one that can be made */
static BOOL makedir(struct DosLibrary *DOSBase, STRPTR name)
{
    LONG i = len(name); UBYTE *c = getmem(i + 1); BPTR d = 0;
    if (!c) return 0;
    CopyMem(name, c, i + 1);
    while (!d && --i > 0) if (c[i] == '/') { c[i] = 0; d = CreateDir(c); }
    freemem(c);
    if (d) UnLock(d);
    return d != 0;
}

static LONG write(struct DosLibrary *DOSBase, STRPTR name, UBYTE *buf, LONG size)
{
    BPTR h; LONG i = 0, r, e = 0;
    while (!(h = Open(name, MODE_READWRITE))) if (IoErr() != ERROR_OBJECT_NOT_FOUND || i++ == 20 || !makedir(DOSBase, name)) return FAILED;
    r = GOOD;
    if (Write(h, buf, size) != size) { r = BAD; e = IoErr(); } else SetFileSize(h, 0, OFFSET_CURRENT);
    if (!Close(h) && r == GOOD) r = BAD; else seterr(e);
    return r;
}

/* the value and what lies behind it; a text ends with its first line */
static LONG get(UBYTE *buf, ULONG size, LONG n, LONG flags)
{
    LONG i;
    if (flags & GVF_BINARY_VAR && flags & GVF_DONT_NULL_TERM) return n;
    if (n >= size) n = size - 1;
    buf[n] = 0;
    if (flags & GVF_BINARY_VAR) return n;
    for (i = 0; buf[i] && buf[i] != '\n'; i++) ;
    buf[i] = 0;
    return i;
}

static LONG read(struct DosLibrary *DOSBase, STRPTR name, UBYTE *buf, ULONG size, LONG flags)
{
    BPTR h = Open(name, MODE_OLDFILE); LONG n, e;
    if (!h) return -1;
    n = Read(h, buf, size);
    if (n < 0) { e = IoErr(); buf[0] = 0; }
    else {
        if (bufset.fast && n < size) e = n;                     /* that was all of it */
        else { Seek(h, 0, OFFSET_END); e = Seek(h, 0, OFFSET_END); }
        n = get(buf, size, n, flags);
    }
    Close(h); seterr(e);                                        /* IoErr() is the size of the variable */
    return n;
}

/* buf 0 deletes it */
static LONG setglobal(struct DosLibrary *DOSBase, const char *dir, STRPTR name, UBYTE *buf, LONG size)
{
    BPTR l = Lock((STRPTR)dir, SHARED_LOCK), old; LONG r, e;
    if (!l) return FAILED;
    old = CurrentDir(l);
    if (buf) r = write(DOSBase, name, buf, size); else r = DeleteFile(name) ? GOOD : BAD;
    e = r == GOOD ? 0 : IoErr();
    CurrentDir(old); UnLock(l); seterr(e);
    return r;
}

static LONG setboth(struct DosLibrary *DOSBase, STRPTR name, UBYTE *buf, LONG size, LONG flags)
{
    LONG r, s, e;
    if (flags & GVF_LOCAL_ONLY || (UBYTE)flags) { seterr(ERROR_OBJECT_NOT_FOUND); return 0; }
    r = setglobal(DOSBase, "ENV:", name, buf, size);
    if (flags & GVF_SAVE_VAR && r != FAILED) {
        e = IoErr(); s = setglobal(DOSBase, "ENVARC:", name, buf, size);
        if (!buf && s == GOOD) r = GOOD;
        if (r != GOOD) seterr(e);                               /* else IoErr() tells of a failure in ENVARC: */
    }
    return r == GOOD ? DOSTRUE : 0;
}

/* ---- the calls ---- */

LONG o_DeleteVar(STRPTR name, LONG flags, struct DosLibrary *dos)
{
    struct LocalVar *v;
    if (!(flags & GVF_GLOBAL_ONLY)) {
        LONG old = self()->pr_Result2;
        if ((v = o_FindVar(name, flags))) { Remove(&v->lv_Node); freeval(v); FreeVec(v); seterr(old); return DOSTRUE; }
        if (flags & GVF_LOCAL_ONLY) return 0;
    }
    return setboth(dos, name, 0, 0, flags);
}

LONG o_SetVar(STRPTR name, UBYTE *buf, LONG size, LONG flags, struct DosLibrary *dos)
{
    if (!name) name = "";
    if (!buf) return o_DeleteVar(name, flags & GVF_GLOBAL_ONLY ? flags : flags | GVF_LOCAL_ONLY, dos);
    if (size == -1) size = len(buf);
    return flags & GVF_GLOBAL_ONLY ? setboth(dos, name, buf, size, flags) : setlocal(name, buf, size, flags);
}

LONG o_GetVar(STRPTR name, UBYTE *buf, ULONG size, LONG flags, struct DosLibrary *DOSBase)
{
    struct LocalVar *v; BPTR l, old; LONG n, e;
    if (!size) { seterr(ERROR_BAD_NUMBER); return -1; }
    if (!(flags & GVF_GLOBAL_ONLY)) {
        if ((v = o_FindVar(name, flags))) {
            n = v->lv_Len; if (n > size) n = size;
            if (!(flags & GVF_BINARY_VAR)) for (e = 0; e < n; e++) if (!v->lv_Value[e] || v->lv_Value[e] == '\n') n = e;       /* no more than the first line */
            CopyMem(v->lv_Value, buf, n); seterr(v->lv_Len); return get(buf, size, n, flags); }
        if (flags & GVF_LOCAL_ONLY || (UBYTE)flags) return -1;
    }
    if (!(l = Lock("ENV:", SHARED_LOCK))) return -1;
    old = CurrentDir(l); n = read(DOSBase, name, buf, size, flags); e = IoErr(); CurrentDir(old); UnLock(l); seterr(e);
    return n;
}
