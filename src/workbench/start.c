/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: the library, the start, the process and its messages */
#include "workbench.h"

struct WB *w_init(register struct WB *wb R(d0), register BPTR seg R(a0))
{
    const char *n = w_names; struct Library **l = &wb->dos;
    for (; *n; n++) { if (!(*l++ = OpenLibrary(n, 0))) return NULL; while (*n) n++; }
    NEWLIST((struct List *)&wb->dirs); NEWLIST((struct List *)&wb->apps); InitSemaphore(&wb->sem); w_backs(wb); ((struct Library *)wb)->lib_Revision = 100; return wb;
}

/* what a process does with its messages: IDCMP of all windows, intuition's when the screen opens or closes, and those of programs that end, come to one port */
static BOOL openall(W)
{
    struct Dir *d; struct Kept *k;
    if (!(wb->scr = LockPubScreen(w_wbname))) return FALSE;
    wb->di = GetScreenDrawInfo(wb->scr); wb->font = wb->gfx->DefaultFont; w_menus(wb);
    d = w_opendir(wb, NULL, 0); UnlockPubScreen(NULL, wb->scr); if (!d) return FALSE;
    while ((k = wb->kept)) {
        wb->kept = k->next; if ((d = w_opendir(wb, NULL, k->lock)) && d->w && k->x + k->w <= wb->scr->Width && k->y + k->h <= wb->scr->Height) ChangeWindowBox(d->w, k->x, k->y, k->w, k->h);
        if (d && d->w && (d->view != k->view || d->all != k->all)) { d->view = k->view; d->all = k->all; w_update(wb, d); } if (d) d->setview = k->setview, d->setshow = k->setshow;
        FreeVec(k);
    }
    return TRUE;
}
static void closeall(W)
{
    struct Dir *d; struct Kept *k, **last = &wb->kept;
    if (!wb->quit) EACH(d, &wb->dirs) if (d->lock && (k = AllocVec(sizeof(*k), MEMF_PUBLIC | MEMF_CLEAR))) { k->lock = DupLock(d->lock); k->x = d->w->LeftEdge; k->y = d->w->TopEdge; k->w = d->w->Width; k->h = d->w->Height; k->view = d->view; k->all = d->all; k->setview = d->setview; k->setshow = d->setshow; *last = k; last = &k->next; }
    while ((d = (struct Dir *)wb->dirs.mlh_TailPred) != (struct Dir *)&wb->dirs) w_closedir(wb, d);
    FreeMenus(wb->menu); wb->menu = NULL; if (wb->vi) FreeVisualInfo(wb->vi); wb->vi = NULL;
    if (wb->di) FreeScreenDrawInfo(wb->scr, wb->di); wb->di = NULL; wb->scr = NULL;
}
/* menu Tools, ResetWB: the windows only, as 3.1. Closing and opening the screen in one go hangs 3.1's intuition with IPrefs (tests/wbcycle.c 3 0) */
void w_reset(W) { closeall(wb); openall(wb); }

void w_poll(W)
{
    struct IntuiMessage *m, c; struct Dir *d; w_replies(wb);
    while (!wb->quit && (m = (struct IntuiMessage *)GetMsg(wb->port))) {
        if (m->ExecMessage.mn_Node.ln_Type == NT_REPLYMSG) { w_ended(wb, (struct Run *)m); continue; }
        c = *m;
        if (c.Class == IDCMP_MOUSEMOVE) { ReplyMsg((struct Message *)m); w_dragto(wb, c.IDCMPWindow->LeftEdge + c.MouseX, c.IDCMPWindow->TopEdge + c.MouseY); continue; }       /* drawn when no more has come */
        w_dragshow(wb, FALSE);
        if (c.Class == IDCMP_WBENCHMESSAGE) {       /* the answer lets intuition go on */
            if (c.Code == WBENCHCLOSE) closeall(wb);
            ReplyMsg((struct Message *)m); if (c.Code == WBENCHOPEN && !wb->scr) openall(wb); continue;
        }
        if (c.Class == IDCMP_IDCMPUPDATE) { ULONG id = GetTagData(GA_ID, 0, c.IAddress), v = GetTagData(PGA_Top, ~0, c.IAddress); c.Code = id; c.IAddress = (APTR)v; }
        ReplyMsg((struct Message *)m);
        EACH(d, &wb->dirs) if (d->w == c.IDCMPWindow) { w_message(wb, d, &c); break; }
    }
    if (wb->changed && !wb->quit) { w_dragshow(wb, FALSE); w_apps(wb, TRUE); }
    if (!wb->quit) w_dragshow(wb, TRUE);
}

void w_main(void)
{
    struct WB *wb = (struct WB *)OpenLibrary(w_wblib, 0); struct Message *m; struct Kept *k; struct MsgPort *p;
    if (!wb) return;
    if (!(p = CreateMsgPort())) goto out; if (!(wb->replies = CreateMsgPort())) { DeleteMsgPort(p); goto out; } wb->port = p;
    w_language(wb); w_config(wb, NULL); AlohaWorkbench((ULONG)wb->port); openall(wb); w_startup(wb);
    while (!wb->quit) { w_poll(wb); if (!wb->quit) Wait(1UL << p->mp_SigBit | 1UL << wb->replies->mp_SigBit); }
    AlohaWorkbench(0UL); closeall(wb); while ((k = wb->kept)) { wb->kept = k->next; UnLock(k->lock); FreeVec(k); } ObtainSemaphore(&wb->sem); wb->port = NULL; ReleaseSemaphore(&wb->sem); while ((m = GetMsg(p))) ReplyMsg(m); DeleteMsgPort(p); DeleteMsgPort(wb->replies); w_nolanguage(wb);
out:Forbid(); wb->proc = NULL; CloseLibrary(&wb->lib);
}

/* -42, for LoadWB */
/* LoadWB's path is ours when the Workbench has started, but its nodes are not of AllocVec, and DOS frees a process's path with FreeVec: the locks
   move to new nodes. The old ones (8 bytes for a drawer) stay, as nobody says how they were made */
static BPTR newpath(BPTR path)
{
    BPTR first = 0, *o, *n, *last = &first;
    for (o = BADDR(path); o; o = BADDR(o[0])) { if (!(n = AllocVec(8, MEMF_PUBLIC))) break; n[0] = 0; n[1] = o[1]; *last = MKBADDR(n); last = n; }
    return first;
}
BOOL w_StartWorkbench(register ULONG flags R(d0), register BPTR path R(d1), BASE)
{
    BOOL r = FALSE; Forbid();
    if (!wb->proc) { wb->quit = FALSE; path = newpath(path); r = (wb->proc = CreateNewProc(T(NP_Entry, (ULONG)w_main, NP_Name, (ULONG)w_wbname, NP_CommandName, (ULONG)w_wbname, NP_Cli, TRUE, NP_Priority, 1, NP_StackSize, 8192, NP_Path, path, NP_WindowPtr, 0))) != NULL; }
    Permit(); return r;
}

/* ---- text ---- */
char *w_prints(W, char *to, LONG size, const char *fmt, ...) { char *p[2]; p[0] = to; p[1] = to + size - 1; w_format(wb, p, fmt, (LONG *)(&fmt + 1)); *p[0] = 0; return p[0]; }
/* 8135272 as 8,135,272 */
char *w_number(W, char *to, ULONG n)
{
    char b[16], *p = b + 15, *t = to; LONG i = 0; *p = 0;
    do { ULONG q = n / 10; if (i && !(i % 3) && !wb->nosep) *--p = wb->sep ? wb->sep : ','; if (p > b) *--p = '0' + (n - q * 10); n = q; i++; } while (n && p > b);
    while ((*t++ = *p++)) ; return to;
}
