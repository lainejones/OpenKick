/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: what it says and asks */
#include "workbench.h"

/* a message in the place of the memory numbers; menu Last Message brings it back */
void w_say(W, const char *fmt, ...)
{
    struct Dir *d; char *p[2]; char *b = wb->say; if (fmt[0] != '%' || fmt[1] != 's' || fmt[2]) b = wb->lastsay;
    p[0] = b; p[1] = b + 127; w_format(wb, p, fmt, (LONG *)(&fmt + 1)); *p[0] = 0; if (b != wb->say) CopyMem(b, wb->say, 128);
    wb->mem = 0; EACH(d, &wb->dirs) SetWindowTitles(d->w, (char *)-1, wb->say); CurrentTime(&wb->says, &wb->saym);
}
LONG w_ask(W, const char *title, const char *text, const char *gads, ...)
{
    struct EasyStruct e; struct Dir *r = (struct Dir *)wb->dirs.mlh_Head; char *p[2], *b = AllocVec(512, MEMF_PUBLIC); LONG k; if (!b) return 0; p[0] = b; p[1] = b + 511; w_format(wb, p, text, (LONG *)(&gads + 1)); e.es_StructSize = sizeof(e); e.es_Flags = 0; e.es_Title = (UBYTE *)title; e.es_TextFormat = (UBYTE *)"%s"; e.es_GadgetFormat = (UBYTE *)gads;
    k = EasyRequestArgs(r->n.mln_Succ ? r->w : NULL, &e, NULL, &b); FreeVec(b); return k;
}

/* one line of text with Ok and Cancel; the Workbench waits meanwhile */
BOOL w_asktext(W, const char *title, const char *text, const char *label, char *buf, LONG size)
{
    struct NewGadget n; struct Gadget *list = NULL, *g, *s; struct Window *w = NULL; struct IntuiMessage *m; BOOL done = FALSE, ok = FALSE; LONG fh = wb->scr->Font->ta_YSize, k, lw, top = wb->scr->WBorTop + fh + 1; struct IntuiText t; struct RastPort *rp;
    LONG tw, bw;
    t.FrontPen = 1; t.BackPen = 0; t.DrawMode = JAM1; t.LeftEdge = t.TopEdge = 0; t.ITextFont = wb->scr->Font; t.IText = (UBYTE *)label; t.NextText = NULL; lw = IntuiTextLength(&t); t.IText = (UBYTE *)text; tw = IntuiTextLength(&t);
    t.IText = (UBYTE *)w_text(wb, 29); bw = IntuiTextLength(&t) + 12; t.IText = (UBYTE *)w_text(wb, 30); k = IntuiTextLength(&t) + 12; if (bw < k) bw = k; if (bw < 60) bw = 60;
    for (k = 0; k < sizeof(n); k++) ((UBYTE *)&n)[k] = 0;
    if ((g = CreateContext(&list))) {
        n.ng_TextAttr = wb->scr->Font; n.ng_VisualInfo = wb->vi; n.ng_Flags = PLACETEXT_LEFT;
        n.ng_LeftEdge = lw + 18; n.ng_TopEdge = top + fh + 10; n.ng_Width = 400 - 8 - n.ng_LeftEdge; n.ng_Height = fh + 6; n.ng_GadgetText = (UBYTE *)label; n.ng_GadgetID = 1; s = g = CreateGadgetA(STRING_KIND, g, &n, T(GTST_String, (ULONG)buf, GTST_MaxChars, size - 1));
        n.ng_Flags = 0; n.ng_LeftEdge = 8; n.ng_TopEdge += fh + 10; n.ng_Width = bw; n.ng_Height = fh + 6; n.ng_GadgetText = (UBYTE *)w_text(wb, 30); n.ng_GadgetID = 2; g = CreateGadgetA(BUTTON_KIND, g, &n, NULL);
        n.ng_LeftEdge = 400 - 8 - bw; n.ng_GadgetText = (UBYTE *)w_text(wb, 29); n.ng_GadgetID = 3; g = CreateGadgetA(BUTTON_KIND, g, &n, NULL);
        for (k = 0; buf[k]; k++) ; if (g) ((struct StringInfo *)s->SpecialInfo)->BufferPos = k;      /* what is typed goes behind it */
        if (g) w = OpenWindowTagList(NULL, T(WA_Left, 0, WA_Top, wb->scr->BarHeight + 1, WA_Width, 400, WA_Height, n.ng_TopEdge + fh + 6 + 4, WA_Title, (ULONG)title, WA_PubScreen, (ULONG)wb->scr, WA_AutoAdjust, TRUE, WA_Gadgets, (ULONG)list,
            WA_IDCMP, IDCMP_GADGETUP | IDCMP_ACTIVEWINDOW | IDCMP_REFRESHWINDOW, WA_Flags, WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_SIMPLE_REFRESH | WFLG_ACTIVATE | WFLG_RMBTRAP));
        if (w) {
            rp = w->RPort; GT_RefreshWindow(w, NULL); t.IText = (UBYTE *)text; t.FrontPen = wb->di->dri_Pens[TEXTPEN]; PrintIText(rp, &t, (400 - tw) / 2, top + 6); ActivateGadget(s, w, NULL);
            while (!done) {
                WaitPort(w->UserPort);
                while (!done && (m = GT_GetIMsg(w->UserPort))) {
                    ULONG c = m->Class; UWORD id = c == IDCMP_GADGETUP ? ((struct Gadget *)m->IAddress)->GadgetID : 0; GT_ReplyIMsg(m);
                    if (c == IDCMP_ACTIVEWINDOW) ActivateGadget(s, w, NULL);
                    if (c == IDCMP_REFRESHWINDOW) { GT_BeginRefresh(w); PrintIText(rp, &t, (400 - tw) / 2, top + 6); GT_EndRefresh(w, TRUE); }
                    if (id) { done = TRUE; ok = id != 3; }
                }
            }
            if (ok) { UBYTE *b = ((struct StringInfo *)s->SpecialInfo)->Buffer; for (k = 0; k < size - 1 && b[k]; k++) buf[k] = b[k]; buf[k] = 0; }
            CloseWindow(w);
        }
        FreeGadgets(list);
    }
    if (!w) DisplayBeep(wb->scr);
    return ok;
}

/* About is a process of its own, so the Workbench goes on; its open library keeps Quit away */
static void about(void)
{
    struct WB *wb = (struct WB *)OpenLibrary(w_wblib, 0); struct Library *v; struct EasyStruct e; LONG a[4]; const UWORD *rom = (const UWORD *)0xf8000c; if (!wb) return;
    a[0] = rom[0]; a[1] = rom[1]; a[2] = a[3] = 0; if ((v = OpenLibrary("version.library", 0))) { a[2] = v->lib_Version; a[3] = v->lib_Revision; CloseLibrary(v); }
    e.es_StructSize = sizeof(e); e.es_Flags = 0; e.es_Title = (UBYTE *)"OpenKick"; e.es_GadgetFormat = (UBYTE *)"Ok"; e.es_TextFormat = (UBYTE *)(v ? "Kickstart version %ld.%ld\nWorkbench version %ld.%ld\n\nOpenKick is open source,\nMozilla Public License 2.0" : "Kickstart version %ld.%ld\n\nOpenKick is open source,\nMozilla Public License 2.0");
    EasyRequestArgs(NULL, &e, NULL, a); Forbid(); CloseLibrary(&wb->lib);
}
void w_about(W) { CreateNewProc(T(NP_Entry, (ULONG)about, NP_Name, (ULONG)"About...", NP_StackSize, 4096, NP_WindowPtr, 0)); }
