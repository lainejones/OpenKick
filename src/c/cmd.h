/* SPDX-License-Identifier: MPL-2.0 */
/* A command for C: - each .c file here is one, small, pure (nothing is written outside the stack) and without startup code.
 * Written from the NDK headers, the autodocs, the AmigaDOS manual and what 3.1's commands answer in tests/ccmd; not from their code. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/rdargs.h>
#include <dos/stdio.h>
#include <dos/dosasl.h>
#include <dos/datetime.h>
#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/dos.h>
#define SysBase (b->sys)
#define DOSBase (b->dos)

/* start(b) gets the arguments in b->a and gives the return code; the second result is what it leaves in b->err */
struct Cmd { struct ExecBase *sys; struct DosLibrary *dos; struct Process *me; LONG a[20]; LONG err;
#ifdef EXTRA
    EXTRA
#endif
};
#define STR(n) ((char *)b->a[n])
#define LIST(n) ((char **)b->a[n])
#define NUM(n) (*(LONG *)b->a[n])
#define FAIL 20
#ifndef BADARGS
#define BADARGS 20                               /* return code when ReadArgs() does not like the line */
#endif
#ifndef HEAD
#define HEAD NULL                                /* what stands before that message */
#endif
#define COMMAND(name, template) \
    const char c_version[] __attribute__((section(".text"))) = "\0$VER: " name " 40.100 (24.12.2026) OpenKick\r\n"; \
    static LONG start(struct Cmd *b); \
    LONG c_main(void) { return begin(template); }
static LONG start(struct Cmd *b);

#define say(...) c_say(b, __VA_ARGS__)
static __attribute__((unused, noinline, stkparm)) void c_say(struct Cmd *b, const char *f, ...) { __builtin_va_list a; __builtin_va_start(a, f); VPrintf(f, (LONG *)a); __builtin_va_end(a); }
/* tells the last error and keeps it: always FAIL */
static __attribute__((unused, noinline)) LONG fault(struct Cmd *b, const char *head) { b->err = IoErr(); PrintFault(b->err, head); return FAIL; }
static __attribute__((unused)) LONG c_len(const char *s) { const char *p = s; while (*p) p++; return p - s; }

static inline __attribute__((always_inline)) LONG begin(const char *template)
{
    struct Cmd c, *b = &c; struct RDArgs *r; LONG rc = FAIL; UBYTE *p = (UBYTE *)&c + sizeof c;
    while (p > (UBYTE *)&c) *--p = 0;
    SysBase = *(struct ExecBase **)4; b->me = (struct Process *)FindTask(NULL);
    if (!b->me->pr_CLI) {                        /* from an icon: these are for the Shell */
        struct Message *m;
        WaitPort(&b->me->pr_MsgPort); m = GetMsg(&b->me->pr_MsgPort); Forbid(); ReplyMsg(m);
        return FAIL;
    }
    if (!(DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 37))) return FAIL;
    if ((r = ReadArgs(template, b->a, NULL))) { rc = start(b); FreeArgs(r); }
    else { fault(b, HEAD); rc = BADARGS; }
    SetIoErr(b->err);
    CloseLibrary((struct Library *)DOSBase);
    b->me->pr_Result2 = b->err;
    return rc;
}

static __attribute__((unused)) UBYTE c_up(UBYTE c) { return (c >= 'a' && c <= 'z') || (c >= 0xe0 && c != 0xf7 && c != 0xff) ? c - 32 : c; }
static __attribute__((unused)) LONG c_same(const char *x, const char *y) { while (c_up(*x) == c_up(*y)) { if (!*x++) return 1; y++; } return 0; }
/* a fresh anchor for MatchFirst(); one that was used has to be cleaned first. 0: no memory */
static __attribute__((unused)) struct AnchorPath *c_anchor(struct Cmd *b, struct AnchorPath *ap)
{
    UBYTE *p;
    if (!ap && !(ap = AllocVec(sizeof *ap + 512, MEMF_PUBLIC))) { SetIoErr(ERROR_NO_FREE_STORE); return NULL; }
    for (p = (UBYTE *)ap + sizeof *ap; p > (UBYTE *)ap; ) *--p = 0;
    ap->ap_BreakBits = SIGBREAKF_CTRL_C; ap->ap_Strlen = 512;
    return ap;
}

#ifdef WALK
/* every file that 'name' fits, with 'all' also what is in the drawers. fn gives 0 for a failure, which ends it; drawers are done when
 * they are left if 'after'. 'show': the lines "name...Done" that FileNote and Protect write. Gives 0, or the error; -1: fn's */
static LONG walk(struct Cmd *b, char *name, LONG all, LONG show, LONG after, LONG (*fn)(struct Cmd *, char *, struct FileInfoBlock *))
{
    struct AnchorPath *ap = c_anchor(b, NULL); LONG e, level = 0, any = 0;
    if (!ap) return ERROR_NO_FREE_STORE;
    for (e = MatchFirst(name, ap); !e; e = MatchNext(ap)) {
        LONG dir = ap->ap_Info.fib_DirEntryType > 0, out = show && (all || (ap->ap_Flags & APF_ITSWILD)), i;
        any = 1;
        if (ap->ap_Flags & APF_DIDDIR) {
            ap->ap_Flags &= ~APF_DIDDIR; level--;
            if (after && !fn(b, ap->ap_Buf, &ap->ap_Info)) { e = -1; break; }
            continue;
        }
        if (dir && all) { ap->ap_Flags |= APF_DODIR; level++; }
        if (!dir && !fn(b, ap->ap_Buf, &ap->ap_Info)) { e = -1; break; }
        if (out) { for (i = dir ? 0 : -1; i < level; i++) PutStr(i < 0 ? "   " : "     "); say("%s%s...Done\n", FilePart(ap->ap_Buf), dir ? " (dir)" : ""); }
        if (dir && !(all && after) && !fn(b, ap->ap_Buf, &ap->ap_Info)) { e = -1; break; }
    }
    MatchEnd(ap); FreeVec(ap);
    return e == ERROR_NO_MORE_ENTRIES && any ? 0 : e;
}
#endif

#ifdef DATES
static LONG has(const char *s, char c) { while (*s) if (*s++ == c) return 1; return 0; }
/* date and time from the words of a line, in any order: what is not given stays as it is in d. 0: one of them is wrong; 1: wrong beside a right one */
static LONG when(struct Cmd *b, char **w, LONG n, struct DateStamp *d)
{
    struct DateTime t; LONG i, bad = 0, good = 0;
    for (i = 0; i < n; i++) if (w[i]) {
        LONG time = has(w[i], ':');
        t.dat_Stamp = *d; t.dat_Format = FORMAT_DOS; t.dat_Flags = DTF_FUTURE; t.dat_StrDay = NULL; t.dat_StrDate = time ? NULL : w[i]; t.dat_StrTime = time ? w[i] : NULL;
        if (!StrToDate(&t)) { bad++; continue; }
        good++;
        if (time) { d->ds_Minute = t.dat_Stamp.ds_Minute; d->ds_Tick = t.dat_Stamp.ds_Tick; }
        else d->ds_Days = t.dat_Stamp.ds_Days;     /* the last one counts */
    }
    return bad ? good != 0 : 2;
}
#endif

#ifdef PROCS
#define NOPROC(n) (say("Process %ld does not exist\n", n), FAIL)
#endif
