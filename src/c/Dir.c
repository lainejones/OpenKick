/* SPDX-License-Identifier: MPL-2.0 */
#define EXTRA LONG stop, wild;
#include "cmd.h"
COMMAND("dir", "DIR,OPT/K,ALL/S,DIRS/S,FILES/S,INTER/S")
enum { DIR_, OPT, ALL, DIRS, FILES, INTER };
struct Item { struct Item *next; BYTE dir; char name[1]; };      /* its own size */
enum { GO, BACK, QUIT };

static LONG broken(struct Cmd *b) { if (b->stop || !CheckSignal(SIGBREAKF_CTRL_C)) return b->stop; SetIoErr(ERROR_BREAK); fault(b, NULL); return b->stop = 10; }
static void put(struct Cmd *b, struct Item **list, char *name, LONG dir)
{
    struct Item *i = AllocVec(sizeof *i + c_len(name), MEMF_PUBLIC); char *t; UBYTE *x, *y;
    if (!i) { SetIoErr(ERROR_NO_FREE_STORE); b->stop = fault(b, NULL); return; }
    for (t = i->name, i->dir = dir; (*t++ = *name++); ) ;
    for (; *list; list = &(*list)->next) {
        if ((*list)->dir != i->dir) { if (i->dir) break; continue; }
        for (x = (*list)->name, y = i->name; *x && c_up(*x) == c_up(*y); x++, y++) ;
        if (c_up(*x) > c_up(*y)) break;
    }
    i->next = *list; *list = i;
}
static void line(struct Cmd *b, struct Item *i, LONG level)
{
    LONG k;
    for (k = i->dir ? -1 : 0; k < level; k++) PutStr("     ");
    say(i->dir ? "%s (dir)" : "  %s", i->name);
}
static void show(struct Cmd *b, struct Item *list, LONG level);
static void enter(struct Cmd *b, char *name, LONG level)
{
    BPTR l = Lock(name, SHARED_LOCK), old; struct FileInfoBlock *f = NULL; struct Item *list = NULL, *n;
    if ((UBYTE *)&f - (UBYTE *)b->me->pr_Task.tc_SPLower < 1200 || !(f = AllocDosObject(DOS_FIB, NULL))) { SetIoErr(ERROR_NO_FREE_STORE); b->stop = fault(b, NULL); }
    else if (!l || !Examine(l, f)) { LONG e = IoErr(); say("Could not get information for %s\n", name); SetIoErr(e); b->stop = fault(b, NULL); }
    else if (f->fib_DirEntryType < 0) { say("%s is not a directory\n", name); SetIoErr(ERROR_DIR_NOT_FOUND); b->stop = fault(b, NULL); }
    else {
        while (!broken(b) && ExNext(l, f)) put(b, &list, f->fib_FileName, f->fib_DirEntryType > 0);
        if (!b->stop && IoErr() != ERROR_NO_MORE_ENTRIES) b->stop = fault(b, name);
    }
    if (f) FreeDosObject(DOS_FIB, f);
    old = CurrentDir(l);
    if (!b->stop) show(b, list, level);
    CurrentDir(old); UnLock(l);
    for (; list; list = n) { n = list->next; FreeVec(list); }
}
/* INTER: asks what to do with an entry */
static LONG ask(struct Cmd *b, struct Item *i, LONG level)
{
    static const char answers[] = "E=ENTER/S,B=BACK/S,DEL=DELETE/S,Q=QUIT/S,C=COM/S,COMMAND"; LONG help = 0;
    for (;;) {
        LONG a[6], k, r; struct RDArgs *d; char t[256];
        if (!help) { line(b, i, level); PutStr(" ? "); } else say("%s: ", answers);
        help = 0; Flush(Output());
        if (!FGets(Input(), t, 255)) return QUIT;
        if (t[0] == '\n') return GO;
        if (t[0] == '?' && t[1] == '\n') { help = 1; continue; }
        for (k = 0; k < 6; k++) a[k] = 0;
        if (!(d = AllocDosObject(DOS_RDARGS, NULL))) return QUIT;
        d->RDA_Source.CS_Buffer = t; d->RDA_Source.CS_Length = c_len(t); d->RDA_Flags = RDAF_NOPROMPT;
        r = -1;
        if (ReadArgs(answers, a, d)) {
            char *name = i->name;
            if (a[3]) r = QUIT;
            else if (a[1]) r = BACK;
            else if (a[0] && i->dir) { enter(b, name, level + 1); r = GO; }
            else if (a[2]) { if (DeleteFile(name)) PutStr("Deleted\n"); else PrintFault(IoErr(), name); r = GO; }
            else if (a[4]) {
                if (a[5]) Execute((char *)a[5], 0, Output());
                else { PutStr("Command ? "); Flush(Output()); if (FGets(Input(), t, 255)) Execute(t, 0, Output()); }
                PutStr("\n"); r = GO;
            }
            FreeArgs(d);
        }
        FreeDosObject(DOS_RDARGS, d);
        if (r >= 0) return r;
        PutStr("Invalid response - try again\n");
    }
}
/* what is in the current directory; at the top of a pattern: what it found */
static void show(struct Cmd *b, struct Item *list, LONG level)
{
    LONG column = 0, r = GO, both = !b->a[DIRS] == !b->a[FILES], wild = b->wild;
    b->wild = 0;
    for (; list && list->dir; list = list->next) {
        if (broken(b)) return;
        if (r == BACK) continue;
        if (both || b->a[DIRS]) { if (b->a[INTER]) { if ((r = ask(b, list, level)) == QUIT) { b->stop = -1; return; } if (r == BACK) continue; } else { line(b, list, level); PutStr("\n"); } }
        if (b->stop) return;
        if (b->a[ALL]) enter(b, list->name, level + 1);
    }
    if (!both && !b->a[FILES]) return;
    for (; list && !broken(b); list = list->next) {
        if (b->a[INTER]) { if ((r = ask(b, list, level)) == QUIT) { b->stop = -1; return; } if (r == BACK) return; continue; }
        if (!column) { LONG k; for (k = 0; k < level; k++) PutStr("     "); say("  %-32s ", wild ? (char *)FilePart(list->name) : list->name); }
        else say("%s\n", wild ? (char *)FilePart(list->name) : list->name);
        column ^= 1;
    }
    if (column) PutStr("\n");
}
static LONG start(struct Cmd *b)
{
    char *o, *name = STR(DIR_) ? STR(DIR_) : ""; struct AnchorPath *ap; LONG e; struct Item *list = NULL, *n;
    for (o = STR(OPT); o && *o; o++) switch (*o | 32) {
        case 'a': b->a[ALL] = 1; break;
        case 'd': b->a[DIRS] = 1; break;
        case 'f': b->a[FILES] = 1; break;
        case 'i': b->a[INTER] = 1; break;
        default: say("%lc option ignored\n", (LONG)*o);
    }
    if (!(ap = c_anchor(b, NULL))) return fault(b, NULL);
    e = MatchFirst(name, ap);
    if (!(ap->ap_Flags & APF_ITSWILD)) { MatchEnd(ap); FreeVec(ap); enter(b, name, 0); return b->stop > 0 ? b->stop : 0; }
    if (e == ERROR_NO_MORE_ENTRIES) b->stop = FAIL;
    b->wild = 1;
    for (; !e && !b->stop; e = MatchNext(ap)) {
        LONG dir = ap->ap_Info.fib_DirEntryType > 0; char *f = ap->ap_Buf, whole[256]; BPTR l;
        if (dir && (l = Lock(f, SHARED_LOCK))) { if (NameFromLock(l, whole, 256)) f = whole; UnLock(l); }
        put(b, &list, f, dir);
    }
    MatchEnd(ap); FreeVec(ap);
    if (!b->stop && e != ERROR_NO_MORE_ENTRIES) { SetIoErr(e); b->stop = fault(b, NULL); if (e == ERROR_BREAK) b->stop = 10; }
    if (!b->stop) show(b, list, 0);
    for (; list; list = n) { n = list->next; FreeVec(list); }
    return b->stop > 0 ? b->stop : 0;
}
