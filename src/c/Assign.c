/* SPDX-License-Identifier: MPL-2.0 */
#define EXTRA struct Text *text, **end; LONG found;
#include "cmd.h"
COMMAND("assign", "NAME,TARGET/M,LIST/S,EXISTS/S,DISMOUNT/S,DEFER/S,PATH/S,ADD/S,REMOVE/S,VOLS/S,DIRS/S,DEVICES/S")
enum { NAME, TARGET, LIST_, EXISTS, DISMOUNT, DEFER, PATH, ADD, REMOVE, VOLS, DIRS, DEVICES };
/* What is to be written is put together first and written when the list of devices is free again: a window that stands still must not stop the system. */
struct Text { struct Text *next; char s[1]; };
static void add(struct Cmd *b, const char *front, const char *name, LONG bstr, LONG width, const char *back)
{
    LONG n = bstr ? *(UBYTE *)name++ : c_len(name), k = c_len(front) + (n > width ? n : width) + c_len(back); struct Text *t = AllocVec(sizeof *t + k, MEMF_PUBLIC); char *o;
    if (!t) return;
    o = t->s; t->next = NULL;
    while (*front) *o++ = *front++;
    for (k = 0; k < n; k++) *o++ = *name++;
    for (; k < width; k++) *o++ = ' ';
    while ((*o++ = *back++)) ;
    *b->end = t; b->end = &t->next;
}
static void write(struct Cmd *b) { struct Text *t, *n; for (t = b->text; t; t = n) { n = t->next; PutStr(t->s); FreeVec(t); } b->text = NULL; b->end = &b->text; }
static void place(struct Cmd *b, BPTR l) { char path[256]; if (!NameFromLock(l, path, 256)) Fault(IoErr(), NULL, path, 256); add(b, "", path, 0, 0, "\n"); }
static void node(struct Cmd *b, struct DosList *d)
{
    char *name = BADDR(d->dol_Name); struct AssignList *a;
    switch (d->dol_Type) {
    case DLT_DEVICE: add(b, "", name, 1, 0, ""); break;
    case DLT_VOLUME: add(b, "", name, 1, 0, d->dol_Task ? " [Mounted]\n" : "\n"); break;
    case DLT_LATE: add(b, "", name, 1, 14, " <"); add(b, "", d->dol_misc.dol_assign.dol_AssignName, 0, 0, ">\n"); break;
    case DLT_NONBINDING: add(b, "", name, 1, 14, " ["); add(b, "", d->dol_misc.dol_assign.dol_AssignName, 0, 0, "]\n"); break;
    case DLT_DIRECTORY:
        add(b, "", name, 1, 14, " "); place(b, d->dol_Lock);
        for (a = d->dol_misc.dol_assign.dol_List; a; a = a->al_Next) { add(b, "             + ", "", 0, 0, ""); place(b, a->al_Lock); }
    }
}
static void part(struct Cmd *b, ULONG kind, const char *title)
{
    struct DosList *d; WORD n = 0;
    add(b, title, "", 0, 0, "");
    d = LockDosList(kind | LDF_READ);
    while ((d = NextDosEntry(d, kind))) { node(b, d); if (kind == LDF_DEVICES) add(b, ++n % 5 ? " " : "\n", "", 0, 0, ""); }
    UnLockDosList(kind | LDF_READ);
    if (n % 5) add(b, "\n", "", 0, 0, "");
    write(b);
}
static LONG lists(struct Cmd *b)
{
    LONG all = !b->a[VOLS] && !b->a[DIRS] && !b->a[DEVICES];
    if (all || b->a[VOLS]) part(b, LDF_VOLUMES, "Volumes:\n");
    if (all || b->a[DIRS]) part(b, LDF_ASSIGNS, "\nDirectories:\n");
    if (all || b->a[DEVICES]) part(b, LDF_DEVICES, "\nDevices:\n");
    return 0;
}
static LONG start(struct Cmd *b)
{
    char *name = STR(NAME), **t = LIST(TARGET), *p; LONG n, how = 0, i, ok; struct DosList *d;
    b->end = &b->text;
    if (!name) return lists(b);
    for (i = DEFER; i <= REMOVE; i++) how += b->a[i] != 0;
    if (how > 1) { PutStr("Only one of ADD, SUB, PATH, or DEFER allowed\n"); return FAIL; }
    n = c_len(name);
    for (p = name; *p && *p != ':'; p++) ;
    if (n < 2 || p != name + n - 1) { say("Invalid device name %s\n", name); return FAIL; }
    *p = 0;
    if (b->a[EXISTS]) {
        d = LockDosList(LDF_ALL | LDF_READ);
        if ((d = FindDosEntry(d, name, LDF_ALL))) { node(b, d); if (d->dol_Type == DLT_DEVICE) add(b, "\n", "", 0, 0, ""); }
        UnLockDosList(LDF_ALL | LDF_READ);
        if (d) { write(b); return 0; }
        say("%s: not assigned\n", name);
        return 5;
    }
    if (b->a[DISMOUNT]) {
        d = LockDosList(LDF_ALL | LDF_WRITE); d = FindDosEntry(d, name, LDF_ALL); i = 0;
        if (d && (d->dol_Type == DLT_DEVICE || d->dol_Type == DLT_VOLUME)) { RemDosEntry(d); i = 1; }      /* its handler may still use it: not freed */
        UnLockDosList(LDF_ALL | LDF_WRITE);
        if (!i) AssignLock(name, 0);
    } else if (!t || !*t) {
        if (!AssignLock(name, 0) && IoErr() == ERROR_OBJECT_EXISTS) { b->err = IoErr(); say("Can't cancel %s\n", name); return FAIL; }
    } else for (i = 0; t[i]; i++) {
        BPTR l;
        if (b->a[DEFER] || b->a[PATH]) { if (!(b->a[DEFER] ? AssignLate(name, t[i]) : AssignPath(name, t[i]))) { b->err = IoErr(); say("Can't cancel %s\n", name); return FAIL; } continue; }
        if (!(l = Lock(t[i], SHARED_LOCK))) { b->err = IoErr(); say("Can't find %s\n", t[i]); return FAIL; }
        if (b->a[REMOVE]) { ok = RemAssignList(name, l); UnLock(l); if (!ok) { say("Can't subtract %s from %s\n", t[i], name); break; } continue; }
        if (b->a[ADD] || i) {
            struct DosList *x = LockDosList(LDF_ALL | LDF_READ); LONG there = FindDosEntry(x, name, LDF_ALL) != NULL;
            UnLockDosList(LDF_ALL | LDF_READ);
            if (there) { if (!AssignAdd(name, l)) { UnLock(l); say("Can't add %s to %s\n", t[i], name); break; } continue; }
        }
        if (!AssignLock(name, l)) { b->err = IoErr(); UnLock(l); say("Can't cancel %s\n", name); return FAIL; }
    }
    if (b->a[LIST_] || b->a[VOLS] || b->a[DIRS] || b->a[DEVICES]) return lists(b);
    return 0;
}
