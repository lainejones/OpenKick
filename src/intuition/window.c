/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: opening and closing windows, their borders, IDCMP ports and messages */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "gadget.h"
#include "input.h"

/* ---- borders ---- */
static void band(struct IntBase *ib, struct RastPort *rp, struct Window *w, WORD x, WORD y, WORD x2, WORD y2) { if (x < 0) x = 0; if (y < 0) y = 0; if (x2 >= w->Width) x2 = w->Width - 1; if (y2 >= w->Height) y2 = w->Height - 1; if (x2 >= x && y2 >= y) RectFill(rp, x, y, x2, y2); }
static void frame(struct IntBase *ib, struct Window *w, WORD how)
{
    BOOL title = how == TITLE;
    struct scr *s = SCR(w->WScreen); struct RastPort rp = GZZ(w) ? *w->BorderRPort : *w->RPort; struct Layer *l = rp.Layer; struct Region *clip; const UWORD *p = s->pens; BOOL on = (w->Flags & WFLG_WINDOWACTIVE) != 0, inner = w->Width - w->BorderRight >= w->BorderLeft - 1 && w->Height - w->BorderBottom >= w->BorderTop - 1, titled = TITLED(w); struct Gadget *g;
    WORD W = w->Width, H = w->Height, L = w->BorderLeft, T = w->BorderTop, R = w->BorderRight, B = w->BorderBottom, x = 4, end = W - 6, free = W - 2; UWORD fill = p[on ? FILLPEN : BACKGROUNDPEN];
    LockLayerRom(l); clip = l->ClipRegion ? InstallClipRegion(l, NULL) : NULL; rp.Mask = 0xff; SetAfPt(&rp, NULL, 0); SetDrMd(&rp, JAM1);
    if (titled) for (g = w->FirstGadget; g; g = g->NextGadget) if (g->GadgetType & GTYP_SYSGADGET) { WORD k = g->GadgetType & GTYP_SYSTYPEMASK; if (k == GTYP_CLOSE) x = s->s.Flags & SCREENHIRES ? 30 : 16; else if (k == GTYP_WDEPTH || k == GTYP_WZOOM) { k = W - 1 + g->LeftEdge; if (k - 5 < end) end = k - 5; if (k - 2 < free) free = k - 2; } }
    SetAPen(&rp, fill); if (title) band(ib, &rp, w, x > 4 ? x > 16 ? 20 : 15 : 1, 1, free, T - 2); else { band(ib, &rp, w, 1, 1, W - 2, T - 2); band(ib, &rp, w, 1, T - 1, L - 2, H - 2); band(ib, &rp, w, W - R + 1, T - 1, W - 2, H - 2); band(ib, &rp, w, 1, H - B + 1, W - 2, H - 2); }
    if (titled && w->Title) {
        struct TextExtent te; const char *t = (const char *)w->Title, *e = t; LONG n; while (*e) e++; SetFont(&rp, s->di.dri_Font); SetSoftStyle(&rp, s->s.Font->ta_Style, 0xff); SetAPen(&rp, p[on ? FILLTEXTPEN : TEXTPEN]); SetBPen(&rp, fill); SetDrMd(&rp, JAM2);
        if (e > t && end >= x && (n = TextFit(&rp, (STRPTR)t, e - t, &te, NULL, 1, end - x + 1, 0x7fff))) { Move(&rp, x, 1 + rp.TxBaseline); Text(&rp, (STRPTR)t, n); } SetDrMd(&rp, JAM1);
    }
    if (!title) {
        i_glist(ib, w, NULL, w->FirstGadget, USERS, how == STATE ? GACT_BORDERSNIFF : 0);
        if (!(w->Flags & WFLG_BORDERLESS)) {     /* light from the upper left, outside and, the other way round, inside: over the program's gadgets, as in 3.1 */
            SetAPen(&rp, p[SHINEPEN]); band(ib, &rp, w, 0, 0, W - 1, 0); band(ib, &rp, w, 0, 1, 0, H - 1);
            SetAPen(&rp, p[SHADOWPEN]); band(ib, &rp, w, W - 1, 1, W - 1, H - 1); band(ib, &rp, w, 1, H - 1, W - 1, H - 1); if (inner) { band(ib, &rp, w, L - 1, T - 1, W - R, T - 1); band(ib, &rp, w, L - 1, T, L - 1, H - B); }
        }
        for (g = w->FirstGadget; g; g = g->NextGadget) if (g->GadgetType & GTYP_SYSGADGET) i_system(ib, w, &rp, g);         /* these from the first to the last: in a narrow window they overlap */
        if (inner && !(w->Flags & WFLG_BORDERLESS)) { SetAPen(&rp, p[SHINEPEN]); band(ib, &rp, w, W - R, T, W - R, H - B); band(ib, &rp, w, L, H - B, W - R, H - B); }           /* over the size gadget's edges */
    }
    else i_glist(ib, w, NULL, w->FirstGadget, -1, GACT_TOPBORDER);
    if (clip) InstallClipRegion(l, clip); UnlockLayerRom(l);
}
void i_border(struct IntBase *ib, struct Window *w, WORD how) { if (w->BorderLeft | w->BorderTop | w->BorderRight | w->BorderBottom) frame(ib, w, how); else i_glist(ib, w, NULL, w->FirstGadget, -1, how == STATE ? GACT_BORDERSNIFF : how == TITLE ? GACT_TOPBORDER : 0); }
/* a borderless window has no line below the title: the last row of the old letters goes here, as far as they reach */
static void i_wipe(struct IntBase *ib, struct Window *w)
{
    struct scr *s = SCR(w->WScreen); struct RastPort rp = GZZ(w) ? *w->BorderRPort : *w->RPort; struct Layer *l = rp.Layer; struct Region *clip; struct Gadget *g; const char *t = (const char *)w->Title, *e = t; WORD x = 4, end; while (*e) e++; if (e == t) return;
    for (g = w->FirstGadget; g; g = g->NextGadget) if (g->GadgetType & GTYP_SYSGADGET && (g->GadgetType & GTYP_SYSTYPEMASK) == GTYP_CLOSE) x = s->s.Flags & SCREENHIRES ? 30 : 16;
    LockLayerRom(l); clip = l->ClipRegion ? InstallClipRegion(l, NULL) : NULL; rp.Mask = 0xff; SetAfPt(&rp, NULL, 0); SetDrMd(&rp, JAM1); SetFont(&rp, s->di.dri_Font); SetSoftStyle(&rp, s->s.Font->ta_Style, 0xff);
    end = x + TextLength(&rp, (STRPTR)t, e - t) - 1; if (end > w->Width - 1) end = w->Width - 1; SetAPen(&rp, s->pens[w->Flags & WFLG_WINDOWACTIVE ? FILLPEN : BACKGROUNDPEN]); band(ib, &rp, w, x, w->BorderTop - 1, end, w->BorderTop - 1);
    if (clip) InstallClipRegion(l, clip); UnlockLayerRom(l);
}

void i_RefreshWindowFrame(register struct Window *w R(a0), IB) { LOCK; i_border(ib, w, FALSE); UNLOCK; }
/* a screen shows the title that its active window wants, its own without one */
static void screentitle(struct IntBase *ib, struct Screen *s, UBYTE *t) { if (s->Title != t) { s->Title = t; i_title(ib, SCR(s)); } }
void i_SetWindowTitles(register struct Window *w R(a0), register UBYTE *t R(a1), register UBYTE *st R(a2), IB)
{
    LOCK; if (t != (UBYTE *)-1) { BOOL was = TITLED(w); if (was && w->Flags & WFLG_BORDERLESS && w->Title) i_wipe(ib, w); w->Title = t; if (was) i_border(ib, w, TITLE); } if (st != (UBYTE *)-1) { w->ScreenTitle = st; if (w->Flags & WFLG_WINDOWACTIVE) { w->WScreen->Title = st; i_title(ib, SCR(w->WScreen)); } } UNLOCK;
}

/* ---- messages: they are kept with the window and used again when they come back ---- */
/* the list of an IDCMP_IDCMPUPDATE is ours */
static void forget(struct IntBase *ib, struct IntuiMessage *m) { if (m->Class == IDCMP_IDCMPUPDATE && m->IAddress) FreeTagItems(m->IAddress); m->Class = 0; }
/* what the window doesn't want goes on as an event, to the console for one */
static BOOL pass(struct IntBase *ib, ULONG cls, UWORD code, APTR addr)
{
    static const struct { ULONG cls; UWORD ev; } k[] = { { IDCMP_NEWSIZE, IECLASS_SIZEWINDOW }, { IDCMP_REFRESHWINDOW, IECLASS_REFRESHWINDOW }, { IDCMP_GADGETDOWN, IECLASS_GADGETDOWN }, { IDCMP_GADGETUP, IECLASS_GADGETUP }, { IDCMP_MENUPICK, IECLASS_MENULIST }, { IDCMP_CLOSEWINDOW, IECLASS_CLOSEWINDOW }, { IDCMP_ACTIVEWINDOW, IECLASS_ACTIVEWINDOW }, { IDCMP_INACTIVEWINDOW, IECLASS_INACTIVEWINDOW }, { IDCMP_CHANGEWINDOW, IECLASS_CHANGEWINDOW } };
    LONG i; for (i = 0; i < 9; i++) if (k[i].cls == cls) i_event(ib, k[i].ev, 0, code, addr); return FALSE;
}
LONG i_post(struct IntBase *ib, struct Window *w, ULONG cls, UWORD code, APTR addr)
{
    struct ext *x; struct IntuiMessage *m; struct inp *in = ib->in; if (!(w->IDCMPFlags & cls) || !w->UserPort || !w->WindowPort) return pass(ib, cls, code, addr);
    if (!(m = (struct IntuiMessage *)GetMsg(w->WindowPort))) { if (!(x = AllocMem(sizeof(*x), MEMF_PUBLIC | MEMF_CLEAR))) return FALSE; m = &x->m.eim_IntuiMessage; m->SpecialLink = WIN(w)->msgs; WIN(w)->msgs = m; m->ExecMessage.mn_Length = sizeof(*m) - sizeof(struct Message); } else forget(ib, m);
    m->ExecMessage.mn_ReplyPort = w->WindowPort; m->Class = cls; m->Code = code; m->Qualifier = in ? in->qual : 0; m->IAddress = addr; m->IDCMPWindow = w; m->MouseX = w->MouseX; m->MouseY = w->MouseY; if (cls == IDCMP_RAWKEY) { x = (struct ext *)m; x->dead = (ULONG)addr; m->IAddress = &x->dead; } if (in && in->moved) { m->MouseX = in->dx; m->MouseY = in->dy; } m->Seconds = ib->pub.Seconds; m->Micros = ib->pub.Micros; ((struct ExtIntuiMessage *)m)->eim_TabletData = NULL; w->MessageKey = m; PutMsg(w->UserPort, &m->ExecMessage); return TRUE;
}
static struct MsgPort *port(struct IntBase *ib, BOOL reply)
{
    struct MsgPort *p = AllocMem(sizeof(*p), MEMF_PUBLIC | MEMF_CLEAR); BYTE sig; if (!p) return NULL; p->mp_Node.ln_Type = NT_MSGPORT; p->mp_MsgList.lh_Head = (struct Node *)&p->mp_MsgList.lh_Tail; p->mp_MsgList.lh_TailPred = (struct Node *)&p->mp_MsgList.lh_Head;
    if (reply) { p->mp_Flags = PA_IGNORE; return p; } if ((sig = AllocSignal(-1)) == -1) { FreeMem(p, sizeof(*p)); return NULL; } p->mp_SigBit = sig; p->mp_SigTask = FindTask(NULL); p->mp_Flags = PA_SIGNAL; return p;
}
/* no messages any more: those that a program still has go too. A port the program brought itself stays its own */
void i_drain(struct IntBase *ib, struct win *w)
{
    struct IntuiMessage *m, *n; struct Node *k, *next; Forbid(); w->w.IDCMPFlags = 0; if (w->w.UserPort && w->w.UserPort != w->port) for (k = w->w.UserPort->mp_MsgList.lh_Head; (next = k->ln_Succ); k = next) if (((struct Message *)k)->mn_ReplyPort == w->w.WindowPort) Remove(k);
    if (w->port && w->w.UserPort == w->port) { if (w->port->mp_SigTask == FindTask(NULL)) FreeSignal(w->port->mp_SigBit); FreeMem(w->port, sizeof(*w->port)); } w->port = NULL; w->w.UserPort = NULL; if (w->w.WindowPort) FreeMem(w->w.WindowPort, sizeof(struct MsgPort)); w->w.WindowPort = NULL; for (m = w->msgs; m; m = n) { n = m->SpecialLink; forget(ib, m); FreeMem(m, sizeof(struct ext)); } w->msgs = NULL; w->w.MessageKey = NULL; Permit();
}
LONG i_ModifyIDCMP(register struct win *w R(a0), register ULONG flags R(d0), IB)
{
    LONG ok = TRUE; LOCK; if (!flags) i_drain(ib, w); else { if (!w->w.WindowPort) w->w.WindowPort = port(ib, TRUE); if (!w->w.UserPort) w->w.UserPort = w->port = port(ib, FALSE); if (w->w.WindowPort && w->w.UserPort) w->w.IDCMPFlags = flags; else { i_drain(ib, w); ok = FALSE; } } UNLOCK; return ok;
}

/* ---- the active window ---- */
static void activate(struct IntBase *ib, struct Window *w, WORD how)
{
    struct Window *old = ib->pub.ActiveWindow; if (old == w) return; ib->pub.ActiveWindow = w; i_pshow(ib);
    if (old) { old->Flags &= ~WFLG_WINDOWACTIVE; i_border(ib, old, STATE); i_post(ib, old, IDCMP_INACTIVEWINDOW, 0, old); } i_event(ib, IECLASS_EVENT, 0, IECODE_NEWACTIVE, w); if (old) { if (!w || w->WScreen != old->WScreen) screentitle(ib, old->WScreen, old->WScreen->DefaultTitle); }
    if (w) { w->Flags |= WFLG_WINDOWACTIVE; ib->pub.ActiveScreen = w->WScreen; i_border(ib, w, how); screentitle(ib, w->WScreen, w->ScreenTitle); i_post(ib, w, IDCMP_ACTIVEWINDOW, 0, w); }
}
void i_activate(struct IntBase *ib, struct Window *w) { activate(ib, w, STATE); }
LONG i_ActivateWindow(register struct Window *w R(a0), IB) { LOCK; if (w && w == ib->pub.ActiveWindow) i_post(ib, w, IDCMP_ACTIVEWINDOW, 0, w); else if (w) i_want(ib, w); UNLOCK; return 0; }

/* ---- opening and closing ---- */
LONG i_WindowLimits(register struct Window *w R(a0), register LONG minw R(d0), register LONG minh R(d1), register ULONG maxw R(d2), register ULONG maxh R(d3), IB)
{
    LONG ok = TRUE; WORD a = minw, b = minh; UWORD c = maxw, d = maxh; LOCK;               /* each on its own: 0 leaves it, and what the window does not fit into now is left out */
    if (a) { if (a > w->Width) ok = FALSE; else w->MinWidth = a; } if (b) { if (b > w->Height) ok = FALSE; else w->MinHeight = b; } if (c) { if (c < (UWORD)w->Width) ok = FALSE; else w->MaxWidth = c; } if (d) { if (d < (UWORD)w->Height) ok = FALSE; else w->MaxHeight = d; } UNLOCK; return ok;
}
static void drop(struct IntBase *ib, struct win *w)
{
    struct Layer *b = GZZ(&w->w) && w->w.BorderRPort ? w->w.BorderRPort->Layer : NULL; i_drain(ib, w); i_rclose(ib, &w->w); if (w->w.WLayer) { struct Region *r = InstallClipRegion(w->w.WLayer, NULL); (void)r; DeleteLayer(0, w->w.WLayer); } if (b) DeleteLayer(0, b);
    if (w->w.Flags & WFLG_VISITOR) i_UnlockPubScreen(NULL, SCR(w->w.WScreen), ib); FreeMem(w, w->size);
}
static const struct { UBYTE tag; ULONG flag; } bools[] = { { 0x1e, WFLG_SIZEGADGET }, { 0x1f, WFLG_DRAGBAR }, { 0x20, WFLG_DEPTHGADGET }, { 0x21, WFLG_CLOSEGADGET }, { 0x22, WFLG_BACKDROP }, { 0x23, WFLG_REPORTMOUSE }, { 0x24, WFLG_NOCAREREFRESH }, { 0x25, WFLG_BORDERLESS }, { 0x26, WFLG_ACTIVATE }, { 0x27, WFLG_RMBTRAP }, { 0x28, WFLG_WBENCHWINDOW }, { 0x29, WFLG_SIMPLE_REFRESH }, { 0x2b, WFLG_SIZEBRIGHT }, { 0x2c, WFLG_SIZEBBOTTOM }, { 0x2e, WFLG_GIMMEZEROZERO }, { 0x30, WFLG_NEWLOOKMENUS } };
#define OURS (WFLG_WINDOWACTIVE | WFLG_INREQUEST | WFLG_MENUSTATE | WFLG_WINDOWREFRESH | WFLG_WINDOWTICKED | WFLG_VISITOR)
#define TAG(t, d) GetTagData(t, (ULONG)(d), tags)

/* the screen for it; *visit: with a lock on it that the window keeps */
static struct Screen *where(struct IntBase *ib, const struct NewWindow *nw, struct TagItem *tags, BOOL *visit)
{
    struct TagItem *t; struct Screen *s; const char *name = "Workbench"; *visit = FALSE;
    if ((t = FindTagItem(WA_CustomScreen, tags)) && t->ti_Data) return (struct Screen *)t->ti_Data;
    if ((t = FindTagItem(WA_PubScreen, tags))) { s = (struct Screen *)t->ti_Data; if (s) { if (SCR(s)->pub) { LOCK; SCR(s)->pub->psn_VisitorCount++; UNLOCK; *visit = TRUE; } return s; } name = NULL; }
    else if ((t = FindTagItem(WA_PubScreenName, tags))) { *visit = TRUE; if ((s = i_LockPubScreen((const char *)t->ti_Data, ib))) return s; if (!TAG(WA_PubScreenFallBack, FALSE)) return NULL; name = NULL; }
    else if (nw) { UWORD k = nw->Type & SCREENTYPE; if (k == CUSTOMSCREEN) return nw->Screen; if (k == PUBLICSCREEN) { if (nw->Screen) return nw->Screen; name = NULL; } }
    *visit = TRUE; return i_LockPubScreen(name, ib);
}
struct Window *i_OpenWindowTagList(register const struct NewWindow *nw R(a0), register struct TagItem *tags R(a1), IB)
{
    static const UWORD type[] = { GTYP_WDEPTH, GTYP_WZOOM, GTYP_SIZING, GTYP_CLOSE, GTYP_WDRAGGING }; static const UBYTE pic[] = { DEPTHIMAGE, ZOOMIMAGE, SIZEIMAGE, CLOSEIMAGE };
    struct Screen *s; struct win *w; struct Window *v; struct TagItem *t; struct TextFont *f; struct Gadget *user, *g, **link; struct Image **im; struct BitMap *super; struct Hook *back; const WORD *z; const char *title; ULONG flags = 0, have = 0, size, idcmp; LONG x = 0, y, W, H, i, n; WORD L, T, R, B, sw, sh, th; BOOL visit, lores, fit; UBYTE dp = 0xff, bp = 0xff;
    if (nw && nw->Flags & WFLG_NW_EXTENDED && !tags) tags = ((const struct ExtNewWindow *)nw)->Extension; if (!(s = where(ib, nw, tags, &visit))) return NULL;
    sw = s->Width; sh = s->Height; y = s->BarHeight + 1; W = sw; H = sh; if (nw) { x = nw->LeftEdge; y = nw->TopEdge; W = nw->Width; H = nw->Height; flags = nw->Flags; dp = nw->DetailPen; bp = nw->BlockPen; } fit = TAG(WA_AutoAdjust, nw == NULL) != 0;
    flags = TAG(WA_Flags, flags); for (i = 0; i < sizeof(bools) / sizeof(bools[0]); i++) if ((t = FindTagItem(WA_Dummy + bools[i].tag, tags))) { if (t->ti_Data) flags |= bools[i].flag; else flags &= ~bools[i].flag; } flags &= ~OURS;
    if (flags & WFLG_WBENCHWINDOW && visit) { visit = FALSE; i_UnlockPubScreen(NULL, SCR(s), ib); }       /* Workbench's own is no visitor, as in 3.1. ToolsDaemon looks for the flag */
    if (flags & WFLG_BACKDROP) flags &= ~(WFLG_SIZEGADGET | WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_HASZOOM);        /* it cannot be moved */
    super = nw ? nw->BitMap : NULL; if ((t = FindTagItem(WA_SuperBitMap, tags))) { super = (struct BitMap *)t->ti_Data; if (super) flags |= WFLG_SUPER_BITMAP; } if (!super) flags &= ~WFLG_SUPER_BITMAP; if (!(flags & WFLG_SUPER_BITMAP)) super = NULL; z = (const WORD *)TAG(WA_Zoom, 0); if (z && !(flags & WFLG_BACKDROP) || (flags & (WFLG_SIZEGADGET | WFLG_DEPTHGADGET)) == (WFLG_SIZEGADGET | WFLG_DEPTHGADGET)) flags |= WFLG_HASZOOM;
    title = (const char *)TAG(WA_Title, nw ? nw->Title : NULL); idcmp = TAG(WA_IDCMP, nw ? nw->IDCMPFlags : 0); user = (struct Gadget *)TAG(WA_Gadgets, nw ? nw->FirstGadget : NULL); back = (struct Hook *)TAG(WA_BackFill, LAYERS_BACKFILL);
    x = TAG(WA_Left, x); y = TAG(WA_Top, y); W = TAG(WA_Width, W); H = TAG(WA_Height, H); x = (WORD)x; y = (WORD)y; W = (WORD)W; H = (WORD)H;

    LOCK; if (flags & WFLG_DEPTHGADGET) have |= 1; if (flags & WFLG_HASZOOM) have |= 2; if (flags & WFLG_SIZEGADGET) have |= 4; if (flags & WFLG_CLOSEGADGET) have |= 8; if (flags & WFLG_DRAGBAR) have |= 16; for (n = i = 0; i < 5; i++) n += have >> i & 1;
    lores = !(s->Flags & SCREENHIRES); im = SCR(s)->wimg; for (i = 0; i < 4; i++) if (have >> i & 1 && !im[i] && !(im[i] = i_picture(ib, SCR(s), pic[i], lores))) goto none;      /* the windows of a screen share the pictures */
    size = sizeof(*w) + n * sizeof(struct ExtGadget); if (!(w = AllocMem(size, MEMF_PUBLIC | MEMF_CLEAR))) goto none; w->size = size; v = &w->w; f = SCR(s)->di.dri_Font; th = f->tf_YSize + 1; if (SCR(s)->plain) f = ib->deflt;

    /* borders: the screen's lines, room for the title and the size gadget, and the program's own gadgets in them */
    if (flags & WFLG_BORDERLESS) L = T = R = B = 0; else { L = s->WBorLeft; T = s->WBorTop; R = s->WBorRight; B = s->WBorBottom; } if (title || have & 27) T += th;
    if (have & 4) { if ((!(flags & WFLG_SIZEBBOTTOM) || flags & WFLG_SIZEBRIGHT) && R < im[2]->Width) R = im[2]->Width; if (flags & WFLG_SIZEBBOTTOM && B < im[2]->Height) B = im[2]->Height; }
    for (g = user; g; g = g->NextGadget) if (g->Activation & (GACT_RIGHTBORDER | GACT_LEFTBORDER | GACT_TOPBORDER | GACT_BOTTOMBORDER)) {
        g->Activation |= GACT_BORDERSNIFF;
        WORD gx = g->LeftEdge + (g->Flags & GFLG_RELRIGHT ? W - 1 : 0), gy = g->TopEdge + (g->Flags & GFLG_RELBOTTOM ? H - 1 : 0), k; if (g->Activation & GACT_RIGHTBORDER && (k = W - gx) > R) R = k; if (g->Activation & GACT_BOTTOMBORDER && (k = H - gy) > B) B = k;
        if (g->Activation & GACT_LEFTBORDER && (k = gx + g->Width + (g->Flags & GFLG_RELWIDTH ? W : 0)) > L) L = k; if (g->Activation & GACT_TOPBORDER && (k = gy + g->Height + (g->Flags & GFLG_RELHEIGHT ? H : 0)) > T) T = k;
    }
    if ((t = FindTagItem(WA_InnerWidth, tags))) W = (WORD)t->ti_Data + L + R; if ((t = FindTagItem(WA_InnerHeight, tags))) H = (WORD)t->ti_Data + T + B;
    if (fit) { if (W > sw) W = sw; if (H > sh) H = sh; if (x + W > sw) x = sw - W; if (y + H > sh) y = sh - H; if (x < 0) x = 0; if (y < 0) y = 0; } if (W < 0 || H < 0 || x < 0 || y < 0 || x + W > sw || y + H > sh) goto fail;

    v->LeftEdge = x; v->TopEdge = y; v->Width = W; v->Height = H; v->WScreen = s; v->Flags = flags | (visit ? WFLG_VISITOR : 0); v->Title = (UBYTE *)title; v->ScreenTitle = (UBYTE *)TAG(WA_ScreenTitle, s->DefaultTitle); v->BorderLeft = L; v->BorderTop = T; v->BorderRight = R; v->BorderBottom = B; v->GZZWidth = W - L - R; v->GZZHeight = H - T - B; v->MouseX = s->MouseX - x; v->MouseY = s->MouseY - y;
    dp = TAG(WA_DetailPen, dp); bp = TAG(WA_BlockPen, bp); v->DetailPen = dp == 0xff ? s->DetailPen : dp; v->BlockPen = bp == 0xff ? s->BlockPen : bp; if (!(v->CheckMark = (struct Image *)TAG(WA_Checkmark, nw ? nw->CheckMark : NULL))) v->CheckMark = SCR(s)->di.dri_CheckMark; if (!(WIN(v)->key = (struct Image *)TAG(WA_AmigaKey, NULL))) WIN(v)->key = SCR(s)->di.dri_AmigaKey; v->IFont = f;
    w->mouseq = TAG(WA_MouseQueue, 5); w->rptq = TAG(WA_RptQueue, 3); w->notify = TAG(WA_NotifyDepth, 0) != 0; w->menuhelp = TAG(WA_MenuHelp, 0) != 0; w->tablet = TAG(WA_TabletMessages, 0) != 0; w->pointer = (APTR)TAG(WA_Pointer, 0); w->busy = TAG(WA_BusyPointer, 0) != 0; w->delay = TAG(WA_PointerDelay, 0) != 0;

    v->MinWidth = v->MaxWidth = W; v->MinHeight = v->MaxHeight = H; i_WindowLimits(v, TAG(WA_MinWidth, nw ? nw->MinWidth : 0), TAG(WA_MinHeight, nw ? nw->MinHeight : 0), TAG(WA_MaxWidth, nw ? nw->MaxWidth : 0), TAG(WA_MaxHeight, nw ? nw->MaxHeight : 0), ib);
    if (z) { w->zx = z[0]; w->zy = z[1]; w->zw = z[2]; w->zh = z[3]; w->keeppos = z[0] == -1 && z[1] == -1; } else { BOOL small = W == v->MinWidth && H == v->MinHeight; w->zx = x; w->zy = y; w->zw = small ? v->MaxWidth > sw ? sw : v->MaxWidth : v->MinWidth; w->zh = small ? v->MaxHeight > sh ? sh : v->MaxHeight : v->MinHeight; }

    link = &v->FirstGadget; for (n = i = 0; i < 5; i++) if (have >> i & 1) {
        struct ExtGadget *e = &w->gad[n++]; struct Image *p = i < 4 ? im[i] : NULL; *link = (struct Gadget *)e; link = (struct Gadget **)&e->NextGadget; e->Flags = GFLG_EXTENDED | GFLG_GADGIMAGE; e->Activation = GACT_BORDERSNIFF | (p ? GACT_RELVERIFY : 0); e->GadgetType = GTYP_SYSGADGET | type[i] | GTYP_CUSTOMGADGET | (flags & WFLG_GIMMEZEROZERO ? GTYP_GZZGADGET : 0); e->GadgetRender = p; e->Height = T - 1;
        if (p) { e->Width = p->Width; e->Height = p->Height; } if (i < 3) { e->Flags |= GFLG_RELRIGHT; e->LeftEdge = 1 - e->Width + (i < 2 ? 1 : 0) - (i == 1 ? e->Width - 1 : 0); } if (i == 2) { e->Flags |= GFLG_RELBOTTOM; e->TopEdge = 1 - e->Height; } if (i == 4) e->Flags |= GFLG_RELWIDTH;
    } *link = user;

    if (idcmp && !i_ModifyIDCMP(w, idcmp, ib)) goto fail;
    {
        struct Layer_Info *li = &s->LayerInfo; struct BitMap *bm = s->RastPort.BitMap; struct Layer *b = NULL, *l = NULL; ULONG lf = flags & WFLG_BACKDROP ? LAYERBACKDROP : 0, kind = super ? LAYERSUPER : flags & WFLG_SIMPLE_REFRESH ? LAYERSIMPLE : LAYERSMART; WORD x2 = x + W - 1, y2 = y + H - 1, ix = x, iy = y, ix2 = x2, iy2 = y2; BOOL g0 = (flags & WFLG_GIMMEZEROZERO) != 0;
        if (x2 < x) x2 = ix2 = x; if (y2 < y) y2 = iy2 = y; if (g0) { ix += L; iy += T; ix2 -= R; iy2 -= B; if (ix2 < ix) ix2 = ix; if (iy2 < iy) iy2 = iy; }
        if (g0) b = CreateUpfrontHookLayer(li, bm, x, y, x2, y2, LAYERSIMPLE | lf, LAYERS_BACKFILL, NULL); if (b || !g0) l = CreateUpfrontHookLayer(li, bm, ix, iy, ix2, iy2, kind | lf, back, super); if (lf && s->Flags & SHOWTITLE) UpfrontLayer(0, s->BarLayer);      /* backdrops: the newest in front of the others, the title bar before or behind them all */
        if (b) { b->Window = v; v->BorderRPort = b->rp; SetFont(b->rp, f); } if (l) { l->Window = v; v->WLayer = l; v->RPort = l->rp; SetFont(l->rp, f); SetSoftStyle(l->rp, SCR(s)->plain ? 0 : s->Font->ta_Style, 0xff); } if (!l || g0 && !b) { if (b) DeleteLayer(0, b); v->BorderRPort = NULL; i_damage(ib, s, NULL); goto fail; } if (!g0) v->BorderRPort = NULL;
    }
    v->NextWindow = s->FirstWindow; s->FirstWindow = v; if ((v->Parent = ib->pub.ActiveWindow)) { struct Window *a = v->Parent; if ((v->Descendant = a->Descendant)) v->Descendant->Parent = v; a->Descendant = v; }
    i_gadded(ib, v, NULL, user, -1); if (flags & WFLG_ACTIVATE) activate(ib, v, 0); else i_border(ib, v, 0); i_damage(ib, s, v); UNLOCK; return v;
fail: v->Flags &= ~WFLG_VISITOR; drop(ib, w);
none: UNLOCK; if (visit) i_UnlockPubScreen(NULL, SCR(s), ib); return NULL;
}
struct Window *i_OpenWindow(register const struct NewWindow *nw R(a0), IB) { return i_OpenWindowTagList(nw, NULL, ib); }
void i_CloseWindow(register struct Window *w R(a0), IB)
{
    struct Window **q, *next; BOOL on; struct Screen *s; if (!w) return; LOCK; i_gone(ib, w); s = w->WScreen; for (q = &s->FirstWindow; *q && *q != w; q = &(*q)->NextWindow); if (*q) *q = w->NextWindow;
    next = w->Parent ? w->Parent : s->FirstWindow; if (w->Parent) w->Parent->Descendant = w->Descendant; if (w->Descendant) w->Descendant->Parent = w->Parent;
    if ((on = ib->pub.ActiveWindow == w)) { ib->pub.ActiveWindow = NULL; i_pshow(ib); }
    { struct Screen *k = w->Flags & WFLG_VISITOR ? s : NULL; w->Flags &= ~WFLG_VISITOR; drop(ib, WIN(w)); i_damage(ib, s, NULL); if (on) { if (!next || next->WScreen != s) screentitle(ib, s, s->DefaultTitle); if (next) i_activate(ib, next); } if (k) i_UnlockPubScreen(NULL, SCR(k), ib); } UNLOCK;
}
