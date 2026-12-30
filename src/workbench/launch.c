/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: starting programs */
#include "workbench.h"

static BOOL drawer(struct Ico *i) { return i->type == WBDISK || i->type == WBDRAWER || i->type == WBGARBAGE; }
/* a drive's icon ("DF0:NDOS", its disk has no volume): what is behind the colon, otherwise NULL. No volume has a colon in its name */
char *w_nodisk(struct Ico *i) { char *s = i->name; if (i->type == WBDISK && !i->app) while (*s) if (*s++ == ':') return s; return NULL; }
static char *copy(const char *s) { LONG n = 0; char *t; while (s[n]) n++; if ((t = AllocVec(n + 1, MEMF_PUBLIC))) CopyMem((APTR)s, t, n + 1); return t; }

void w_freeargs(W, struct WBArg *a, LONG n) { for (; n-- > 0; a++) { if (a->wa_Lock) UnLock(a->wa_Lock); if (a->wa_Name) FreeVec(a->wa_Name); } }
/* icons as arguments for a program: a file as the lock of its drawer and its name, a drawer or volume as its own lock and no name, a program's icon as the text below it */
void w_args(W, struct WBArg *a, struct Ico **l, LONG n)
{
    for (; n-- > 0; a++, l++) {
        struct Ico *c = *l;
        if (c->app) { a->wa_Lock = 0; a->wa_Name = copy(c->name); }
        else if (w_nodisk(c)) { a->wa_Lock = 0; if ((a->wa_Name = copy(c->name))) a->wa_Name[w_nodisk(c) - c->name] = 0; }      /* "DF0:" is what Format gets */
        else if (drawer(c)) { if (c->type == WBDISK) { char b[44]; w_print(b, 44, "%s:", c->name); a->wa_Lock = Lock(b, ACCESS_READ); } else { BPTR o = CurrentDir(w_home(c)); a->wa_Lock = Lock(c->name, ACCESS_READ); CurrentDir(o); } a->wa_Name = copy(""); }
        else { a->wa_Lock = DupLock(w_home(c)); a->wa_Name = copy(c->name); }
    }
}
/* the selected icons of all windows, in the order they were selected; the caller frees the list. NULL: none */
struct Ico **w_selected(W, LONG *n)
{
    struct Dir *d; struct Ico *i, **l; LONG c = 0, k; *n = 0; EACH(d, &wb->dirs) EACH(i, &d->icons) if (i->sel) c++;
    if (!c || !(l = AllocVec(c * 4, MEMF_PUBLIC))) return NULL;
    c = 0; EACH(d, &wb->dirs) EACH(i, &d->icons) if (i->sel) { for (k = c; k > 0 && l[k - 1]->sel > i->sel; k--) l[k] = l[k - 1]; l[k] = i; c++; }
    *n = c; return l;
}

/* a program has ended, or could not be started */
static void discard(W, struct Run *r)
{
    if (r->m.sm_Segment) UnLoadSeg(r->m.sm_Segment); if (r->dir) UnLock(r->dir); if (r->in) Close(r->in); if (r->out) Close(r->out);
    w_freeargs(wb, r->m.sm_ArgList, r->m.sm_NumArgs);
    FreeVec(r);
}
void w_ended(W, struct Run *r) { wb->running--; discard(wb, r); if (wb->mem) w_memory(wb); }

/* the tool's file: as it is from the current directory, then along the search path, then C: */
static BPTR find(W, const char *name)
{
    BPTR l = Lock(name, ACCESS_READ), old, *p; const char *s; struct CommandLineInterface *c; if (l) return l;
    for (s = name; *s; s++) if (*s == ':' || *s == '/') return 0;
    if ((c = BADDR(wb->proc->pr_CLI))) for (p = BADDR(c->cli_CommandDir); p && !l; p = BADDR(p[0])) { old = CurrentDir(p[1]); l = Lock(name, ACCESS_READ); CurrentDir(old); }
    if (!l) { char b[120]; w_print(b, 120, "C:%s", name); l = Lock(b, ACCESS_READ); }
    return l;
}

/* o: the icon that says how (stack, tool types). i, n: the icons that come as arguments, behind the tool. dir: where `tool' is looked for */
static struct Run *start(W, struct DiskObject *o, const char *tool, BPTR dir, struct Ico **i, LONG n)
{
    struct Run *r = NULL; BPTR file, old; LONG stack = o->do_StackSize, pri = 0; char *v, *nm; struct Process *p = NULL; struct WBArg *a; struct FileInfoBlock *f = NULL;
    old = CurrentDir(dir); w_say(wb, w_text(wb, 175), tool);
    for (;;) {
        BOOL dead = FALSE;
        if ((file = find(wb, tool))) {
            if (!(r = AllocVec(sizeof(*r) + n * sizeof(struct WBArg), MEMF_PUBLIC | MEMF_CLEAR))) goto out;
            r->m.sm_ArgList = a = r->a; r->m.sm_NumArgs = n + 1; a[0].wa_Lock = ParentDir(file);
            /* the name as the disk has it */
            if ((f = AllocDosObject(DOS_FIB, NULL)) && Examine(file, f)) { dead = f->fib_DirEntryType > 0; a[0].wa_Name = copy(f->fib_FileName); } else a[0].wa_Name = copy(FilePart(tool));
            if (f) FreeDosObject(DOS_FIB, f); f = NULL; UnLock(file);
            if (!dead && a[0].wa_Lock && a[0].wa_Name) { BPTR o2 = CurrentDir(a[0].wa_Lock); r->m.sm_Segment = LoadSeg(a[0].wa_Name); CurrentDir(o2); }
            if (r->m.sm_Segment) break;
            discard(wb, r); r = NULL;
        }
        if (!w_ask(wb, w_wbname, w_text(wb, 13), w_text(wb, 33), tool)) goto out;
    }
    w_args(wb, a + 1, i, n);
    if ((v = (char *)FindToolType((APTR)o->do_ToolTypes, "TOOLPRI"))) StrToLong(v, &pri); if (pri < -128 || pri > 127) pri = 0;
    if (stack < 4096) stack = 4096; stack = (stack + 3) & ~3;       /* 3.1 takes what the icon says, however little that is */

    r->in = Open("NIL:", MODE_OLDFILE); r->out = Open("NIL:", MODE_NEWFILE); r->dir = DupLock(a[0].wa_Lock); nm = (char *)tool;
    p = CreateNewProc(T(NP_Seglist, r->m.sm_Segment, NP_FreeSeglist, FALSE, NP_Name, (ULONG)nm, NP_StackSize, stack, NP_Priority, pri, NP_CurrentDir, r->dir, NP_HomeDir, DupLock(a[0].wa_Lock), NP_Input, r->in, NP_Output, r->out, NP_CloseInput, FALSE, NP_CloseOutput, FALSE, NP_WindowPtr, 0, NP_ConsoleTask, 0));
    if (!p) { discard(wb, r); r = NULL; w_say(wb, w_text(wb, 12), tool); goto out2; }
    r->m.sm_Message.mn_ReplyPort = wb->port; r->m.sm_Process = &p->pr_MsgPort; p->pr_Flags &= ~PRF_FREECURRDIR;    /* a program may leave with an argument's lock as its directory, so DOS must not free it: that is done here, when the message comes back */
    wb->running++; PutMsg(&p->pr_MsgPort, &r->m.sm_Message);
out:w_memory(wb);
out2:CurrentDir(old); return r;
}

/* Open: the first tool among the selected icons gets the others as arguments; without a tool the first project's default tool gets all; and drawers alone open */
void w_open(W, struct Ico *hit)
{
    struct Ico *i, **l; LONG n, k, j, t = -1, p = -1, a = -1; if (!(l = w_selected(wb, &n))) return;
    if (hit && w_nodisk(hit) && n == 1) { w_say(wb, w_text(wb, 10)); goto out; }
    if (hit && drawer(hit) && n == 1) { w_opendir(wb, hit, 0); goto out; }
    for (k = n - 1; k >= 0; k--) { if (l[k]->type == WBTOOL) t = k; if (l[k]->type == WBPROJECT) p = k; if (l[k]->app) a = k; }
    if (t >= 0) { i = l[t]; for (j = t; j < n - 1; j++) l[j] = l[j + 1]; start(wb, i->d, i->name, w_home(i), l, n - 1); }
    else if (p >= 0) { char *tool = (char *)l[p]->d->do_DefaultTool; if (tool && *tool) start(wb, l[p]->d, tool, w_home(l[p]), l, n); else w_say(wb, w_text(wb, 10)); }
    else if (a >= 0) w_send(wb, l[a]->app, NULL, 0, 0, 0);        /* only the first one, as in 3.1 */
    else for (k = 0; k < n; k++) if (w_nodisk(l[k])) w_say(wb, w_text(wb, 10)); else w_opendir(wb, l[k], 0);
out:FreeVec(l);
}

/* volumes are copied by a program */
void w_diskprog(W, const char *prog, struct Ico *from, struct Ico *to)
{
    struct Ico *l[2]; struct DiskObject *o = GetDiskObjectNew((char *)prog); if (!o) return; l[0] = from; l[1] = to; start(wb, o, prog, 0, l, to ? 2 : 1); FreeDiskObject(o);
}
void w_diskcopy(W, struct Ico *from, struct Ico *to) { if (w_nodisk(from)) w_say(wb, w_text(wb, 6)); else w_diskprog(wb, "SYS:System/Diskcopy", from, to); }

/* SYS:WBStartup, highest STARTPRI first. Unlike 3.1, which goes on when any program ends, this waits for the one it has started */
void w_startup(W)
{
    struct Dir *d; struct Ico *i, *best, *arg; char *v; LONG pri, bp; BPTR l = Lock("SYS:WBStartup", ACCESS_READ); if (!l) return;
    if (!(d = AllocVec(sizeof(*d), MEMF_PUBLIC | MEMF_CLEAR))) { UnLock(l); return; }
    NEWLIST((struct List *)&d->icons); d->lock = l; d->up = d; w_read(wb, d);
    EACH(i, &d->icons) { pri = 0; if ((v = (char *)FindToolType((APTR)i->d->do_ToolTypes, "STARTPRI"))) StrToLong(v, &pri); i->x = pri < -128 ? -128 : pri > 127 ? 127 : pri; }
    for (;;) {
        struct Run *r = NULL; best = NULL; bp = -200; EACH(i, &d->icons) if (i->x > bp && (i->type == WBTOOL || i->type == WBPROJECT)) best = i, bp = i->x;
        if (!best) break; best->x = -1000; arg = best;
        if (best->type == WBTOOL) r = start(wb, best->d, best->name, l, NULL, 0); else if (best->d->do_DefaultTool && best->d->do_DefaultTool[0]) r = start(wb, best->d, best->d->do_DefaultTool, l, &arg, 1);
        if (r && !FindToolType((APTR)best->d->do_ToolTypes, "DONOTWAIT")) {      /* after WAIT seconds, or 5, it asks; the question goes away when the program returns */
            LONG t = 0, secs = 5; struct Window *q = NULL; struct EasyStruct e; char *nm = best->name;
            if ((v = (char *)FindToolType((APTR)best->d->do_ToolTypes, "WAIT"))) StrToLong(v, &secs);
            e.es_StructSize = sizeof(e); e.es_Flags = 0; e.es_Title = (UBYTE *)w_wbname; e.es_TextFormat = (UBYTE *)w_text(wb, 176); e.es_GadgetFormat = (UBYTE *)w_text(wb, 32);
            for (;;) {      /* its memory is gone once w_poll has seen it: look for it in the port before */
                struct Node *n; BOOL back = FALSE; LONG k; Forbid(); for (n = wb->port->mp_MsgList.lh_Head; n->ln_Succ; n = n->ln_Succ) if (n == (struct Node *)r) back = TRUE; Permit();
                w_poll(wb); if (back || wb->quit) break;
                if (q) { if ((k = SysReqHandler(q, NULL, FALSE)) >= 0) { FreeSysRequest(q); q = NULL; t = 0; if (!k) break; } }
                else if (t >= secs * 10) { q = BuildEasyRequestArgs(NULL, &e, 0, &nm); if (q == (struct Window *)1 || !q) { q = NULL; break; } }
                Delay(5); t++;
            }
            if (q) FreeSysRequest(q);
        }
    }
    w_freeicons(wb, d); UnLock(l); FreeVec(d);
}
