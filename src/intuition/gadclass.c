/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: gadgetclass, buttongclass, frbuttonclass, propgclass, strgclass and groupgclass */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "gadget.h"
#include "input.h"

/* ---- gadgetclass ---- */
struct gad { struct ExtGadget g; APTR target; struct TagItem *map; };
#define SPEC(g) ((g)->SpecialInfo)
static void bit(UWORD *w, UWORD m, ULONG on) { if (on) *w |= m; else *w &= ~m; }
static void gadset(struct IntBase *ib, struct gad *d, const struct TagItem *l, BOOL fresh)
{
    struct TagItem *s = (struct TagItem *)l, *t; struct ExtGadget *g = &d->g;
    while ((t = NextTagItem(&s))) {
        ULONG v = t->ti_Data, k = t->ti_Tag - GA_Dummy; if (t->ti_Tag == ICA_TARGET) { d->target = (APTR)v; continue; } if (t->ti_Tag == ICA_MAP) { d->map = (struct TagItem *)v; continue; }
        if (k >= 20 && k <= 28) { static const UWORD act[] = { GACT_ENDGADGET, GACT_IMMEDIATE, GACT_RELVERIFY, GACT_FOLLOWMOUSE, GACT_RIGHTBORDER, GACT_LEFTBORDER, GACT_TOPBORDER, GACT_BOTTOMBORDER, GACT_TOGGLESELECT }; bit(&g->Activation, act[k - 20], v); continue; }
        switch (k) {
        case 1: g->LeftEdge = v; g->Flags &= ~GFLG_RELRIGHT; break; case 2: g->LeftEdge = v; g->Flags |= GFLG_RELRIGHT; break; case 3: g->TopEdge = v; g->Flags &= ~GFLG_RELBOTTOM; break; case 4: g->TopEdge = v; g->Flags |= GFLG_RELBOTTOM; break;
        case 5: g->Width = v; g->Flags &= ~GFLG_RELWIDTH; break; case 6: g->Width = v; g->Flags |= GFLG_RELWIDTH; break; case 7: g->Height = v; g->Flags &= ~GFLG_RELHEIGHT; break; case 8: g->Height = v; g->Flags |= GFLG_RELHEIGHT; break;
        case 9: case 34: case 35: g->GadgetText = (APTR)v; g->Flags = g->Flags & ~GFLG_LABELMASK | (k == 9 ? GFLG_LABELSTRING : k == 35 ? GFLG_LABELIMAGE : GFLG_LABELITEXT); break;
        case 10: case 11: g->GadgetRender = (APTR)v; bit(&g->Flags, GFLG_GADGIMAGE, k == 10 && v); break; case 12: g->SelectRender = (APTR)v; g->Flags = g->Flags & ~GFLG_GADGHIGHBITS | GFLG_GADGHIMAGE; break; case 13: g->Flags = g->Flags & ~GFLG_GADGHIGHBITS | v & GFLG_GADGHIGHBITS; break;
        case 14: bit(&g->Flags, GFLG_DISABLED, v); break; case 15: bit(&g->GadgetType, GTYP_GZZGADGET, v); break; case 16: g->GadgetID = v; break; case 17: g->UserData = (APTR)v; break; case 18: g->SpecialInfo = (APTR)v; break; case 19: bit(&g->Flags, GFLG_SELECTED, v); break;
        case 29: bit(&g->GadgetType, GTYP_SYSGADGET, v); break; case 30: g->GadgetType = g->GadgetType & ~GTYP_SYSTYPEMASK | v & GTYP_SYSTYPEMASK; break; case 31: if (fresh && v) ((struct Gadget *)v)->NextGadget = (struct Gadget *)g; break; case 36: bit(&g->Flags, GFLG_TABCYCLE, v); break;
        case 37: if (v) g->MoreFlags |= GMORE_GADGETHELP; else g->MoreFlags &= ~GMORE_GADGETHELP; break; case 38: if (v) { *(struct IBox *)&g->BoundsLeftEdge = *(struct IBox *)v; g->MoreFlags |= GMORE_BOUNDS; } break; case 39: bit(&g->Flags, GFLG_RELSPECIAL, v); break;
        }
    }
}
/* what a changed object tells: to another one, or as a message to the window. The map changes the list, as in 3.1 */
void i_tell(struct IntBase *ib, APTR target, struct TagItem *map, const struct opUpdate *u)
{
    struct opUpdate n = *u; if (!target) return; if (map) MapTags(n.opu_AttrList, map, MAP_KEEP_NOT_FOUND);
    if (target == (APTR)ICTARGET_IDCMP) { struct Window *w = n.opu_GInfo ? n.opu_GInfo->gi_Window : NULL; struct TagItem *l; if (w && w->IDCMPFlags & IDCMP_IDCMPUPDATE && (l = CloneTagItems(n.opu_AttrList))) { struct inp *in; UWORD q = 0; LOCK; if (n.opu_Flags & OPUF_INTERIM && i_count(w, IDCMP_IDCMPUPDATE, IEQUALIFIER_REPEAT) >= WIN(w)->rptq) { FreeTagItems(l); UNLOCK; return; } if ((in = ib->in)) { q = in->qual; in->qual = n.opu_Flags & OPUF_INTERIM ? IEQUALIFIER_REPEAT : 0; } if (!i_post(ib, w, IDCMP_IDCMPUPDATE, GetTagData(ICSPECIAL_CODE, 0, l), l)) FreeTagItems(l); if (in) in->qual = q; UNLOCK; } return; }
    n.MethodID = OM_UPDATE; send(target, &n);
}
struct RastPort *i_ObtainGIRPort(register struct GadgetInfo *gi R(a0), IB); void i_ReleaseGIRPort(register struct RastPort *rp R(a0), IB); LONG i_PointInImage(register ULONG at R(d0), register struct Image *im R(a0), IB);
static void redraw(struct IntBase *ib, Object *o, struct GadgetInfo *gi, LONG how)
{
    struct gpRender m; if (!gi || !(m.gpr_RPort = i_ObtainGIRPort(gi, ib))) return; m.MethodID = GM_RENDER; m.gpr_GInfo = gi; m.gpr_Redraw = how; send(o, &m); i_ReleaseGIRPort(m.gpr_RPort, ib);
}
static DISPATCHER(gadget)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct gad *d = (struct gad *)o;
    switch (m[0]) {
    case OM_NEW: cl = (Class *)o; if (!(d = (struct gad *)super(((struct IntBase *)ib)->gadgets, o, m))) return 0; d->g.Width = 80; d->g.Height = 40; d->g.Flags = GFLG_EXTENDED; d->g.GadgetType = GTYP_CUSTOMGADGET; d->g.MutualExclude = (LONG)cl; gadset(ib, d, ((struct opSet *)m)->ops_AttrList, TRUE); return (ULONG)d;
    case OM_SET: case OM_UPDATE: gadset(ib, d, ((struct opSet *)m)->ops_AttrList, FALSE); return 0;
    case OM_NOTIFY: i_tell(ib, d->target, d->map, (struct opUpdate *)m); return 0;
    case GM_HITTEST: return GMR_GADGETHIT; case GM_HELPTEST: return GMR_HELPHIT; case GM_GOACTIVE: case GM_HANDLEINPUT: return GMR_NOREUSE; case GM_RENDER: case GM_GOINACTIVE: case GM_LAYOUT: return 0;
    }
    return super(cl, o, m);
}
/* tells the others about one or two of its values */
static void news(Object *o, struct GadgetInfo *gi, BOOL interim, ULONG t1, ULONG v1, ULONG id)
{
    struct TagItem t[3]; struct opUpdate u; WORD n = 0; BOOL text = t1 == STRINGA_LongVal || t1 == STRINGA_TextVal; if (text) { t[n].ti_Tag = GA_ID; t[n++].ti_Data = id; } if (t1) { t[n].ti_Tag = t1; t[n++].ti_Data = v1; } if (!text) { t[n].ti_Tag = GA_ID; t[n++].ti_Data = id; } t[n].ti_Tag = TAG_DONE; u.MethodID = OM_NOTIFY; u.opu_AttrList = t; u.opu_GInfo = gi; u.opu_Flags = interim ? OPUF_INTERIM : 0; send(o, &u);
}
static ULONG istate(const struct Gadget *g, const struct GadgetInfo *gi)
{
    BOOL sel = (g->Flags & GFLG_SELECTED) != 0, off = g->Flags & GFLG_DISABLED && g->Flags & GFLG_IMAGEDISABLE;
    if (i_pale(g, gi)) return off ? IDS_INACTIVEDISABLED : sel ? IDS_INACTIVESELECTED : IDS_INACTIVENORMAL;
    return off ? sel ? IDS_SELECTEDDISABLED : IDS_DISABLED : sel ? IDS_SELECTED : IDS_NORMAL;
}

/* ---- buttons ---- */
static BOOL sized(struct IntBase *ib, struct Gadget *g, const struct TagItem *l) { struct Image *im; if (!FindTagItem(GA_Image, (struct TagItem *)l)) return FALSE; if ((im = g->GadgetRender)) { g->Width = im->Width; g->Height = im->Height; g->Flags &= ~(GFLG_RELWIDTH | GFLG_RELHEIGHT); } return TRUE; }
static DISPATCHER(button)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct Gadget *g = (struct Gadget *)o; struct IBox b; ULONG v;
    switch (m[0]) {
    case OM_NEW: if (!(o = (Object *)super(cl, o, m))) return 0; sized(ib, (struct Gadget *)o, ((struct opSet *)m)->ops_AttrList); return (ULONG)o;
    case OM_SET: case OM_UPDATE: v = super(cl, o, m); if (sized(ib, g, ((struct opSet *)m)->ops_AttrList)) redraw(ib, o, ((struct opSet *)m)->ops_GInfo, GREDRAW_REDRAW); return v;
    case GM_HITTEST: { struct impHitTest h; struct Image *im = g->GadgetRender; if (!im) return GMR_GADGETHIT; if (im->Depth != CUSTOMIMAGEDEPTH) return i_PointInImage(((struct gpHitTest *)m)->gpht_Mouse.X * 65536 + (UWORD)((struct gpHitTest *)m)->gpht_Mouse.Y, im, ib) ? GMR_GADGETHIT : 0; h.MethodID = IM_HITFRAME; h.imp_Point.X = ((struct gpHitTest *)m)->gpht_Mouse.X; h.imp_Point.Y = ((struct gpHitTest *)m)->gpht_Mouse.Y; h.imp_Dimensions.Width = g->Width; h.imp_Dimensions.Height = g->Height; return send(im, &h) ? GMR_GADGETHIT : 0; }
    case GM_RENDER: { struct gpRender *r = (struct gpRender *)m; if (!r->gpr_GInfo || r->gpr_Redraw == GREDRAW_TOGGLE) return 0; i_gbox(&r->gpr_GInfo->gi_Domain, g, &b); if (g->GadgetRender && g->Flags & GFLG_GADGIMAGE) i_DrawImageState(r->gpr_RPort, g->GadgetRender, b.Left, b.Top, istate(g, r->gpr_GInfo), r->gpr_GInfo->gi_DrInfo, ib); return 0; }
    case GM_GOACTIVE: case GM_HANDLEINPUT: {     /* while it is held it says so again and again, with a negative number when the pointer is not on it */
        struct gpInput *i = (struct gpInput *)m; struct InputEvent *e = i->gpi_IEvent; struct gpHitTest h; BOOL in, end; if (!e) return GMR_NOREUSE; if (e->ie_Class != IECLASS_RAWMOUSE && e->ie_Class != IECLASS_TIMER) return GMR_MEACTIVE;
        end = e->ie_Class == IECLASS_RAWMOUSE && e->ie_Code == SELECTUP; h.MethodID = GM_HITTEST; h.gpht_GInfo = i->gpi_GInfo; h.gpht_Mouse.X = i->gpi_Mouse.X; h.gpht_Mouse.Y = i->gpi_Mouse.Y; i_gbox(&i->gpi_GInfo->gi_Domain, g, &b); in = h.gpht_Mouse.X >= 0 && h.gpht_Mouse.Y >= 0 && h.gpht_Mouse.X < b.Width && h.gpht_Mouse.Y < b.Height && (UWORD)send(o, &h);
        if (!end && in != ((g->Flags & GFLG_SELECTED) != 0)) { g->Flags ^= GFLG_SELECTED; redraw(ib, o, i->gpi_GInfo, GREDRAW_REDRAW); } news(o, i->gpi_GInfo, !end, 0, 0, in ? g->GadgetID : -(LONG)g->GadgetID); return !end ? GMR_MEACTIVE : in ? GMR_NOREUSE | GMR_VERIFY : GMR_NOREUSE; }
    case GM_GOINACTIVE: if (g->Flags & GFLG_SELECTED) { g->Flags &= ~GFLG_SELECTED; redraw(ib, o, ((struct gpGoInactive *)m)->gpgi_GInfo, GREDRAW_REDRAW); } return 0;
    }
    return super(cl, o, m);
}

struct frb { WORD x, y; ULONG laid; };           /* where the label starts, from the gadget's corner */
static void contents(struct IntBase *ib, const struct Gadget *g, struct DrawInfo *di, struct IBox *c)
{
    UWORD k = g->Flags & GFLG_LABELMASK; c->Left = c->Top = c->Width = c->Height = 0;
    if (k == GFLG_LABELSTRING) { struct RastPort r; const char *s = (const char *)g->GadgetText, *e = s; while (*e) e++; if (e == s) return; InitRastPort(&r); if (di && di->dri_Font) SetFont(&r, di->dri_Font); c->Top = -r.TxBaseline; c->Width = TextLength(&r, (STRPTR)s, e - s); c->Height = r.TxHeight; }
    else if (k == GFLG_LABELIMAGE) { const struct Image *im = (struct Image *)g->GadgetText; c->Left = im->LeftEdge; c->Top = im->TopEdge; c->Width = im->Width; c->Height = im->Height; }
    else { const struct IntuiText *t = g->GadgetText; c->Left = t->LeftEdge; c->Top = t->TopEdge; c->Width = i_IntuiTextLength((struct IntuiText *)t, ib); c->Height = t->ITextFont ? t->ITextFont->ta_YSize : di && di->dri_Font ? di->dri_Font->tf_YSize : 8;
        while ((t = t->NextText)) { WORD x2 = c->Left + c->Width, y2 = c->Top + c->Height, r = t->LeftEdge + i_IntuiTextLength((struct IntuiText *)t, ib), b = t->TopEdge + (t->ITextFont ? t->ITextFont->ta_YSize : di && di->dri_Font ? di->dri_Font->tf_YSize : 8); if (t->LeftEdge < c->Left) c->Left = t->LeftEdge; if (t->TopEdge < c->Top) c->Top = t->TopEdge; if (r > x2) x2 = r; if (b > y2) y2 = b; c->Width = x2 - c->Left; c->Height = y2 - c->Top; } }
}
static void around(struct Gadget *g, struct frb *f, struct DrawInfo *di, struct IBox *c, WORD w, WORD h)       /* w: in a frame of this size, else the one that fits */
{
    struct impFrameBox m; struct IBox b; b.Left = b.Top = 0; b.Width = w; b.Height = h; m.MethodID = IM_FRAMEBOX; m.imp_ContentsBox = c; m.imp_FrameBox = &b; m.imp_DrInfo = di; m.imp_FrameFlags = w ? FRAMEF_SPECIFY : 0; if (!send(g->GadgetRender, &m)) return; f->laid = TRUE; f->x = -b.Left; f->y = -b.Top; if (!w) { g->Width = b.Width; g->Height = b.Height; }
}
static BOOL framed(const struct Gadget *g) { return g->GadgetRender && g->Flags & GFLG_GADGIMAGE && ((struct Image *)g->GadgetRender)->Depth == CUSTOMIMAGEDEPTH; }
static DISPATCHER(frbutton)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct Gadget *g = (struct Gadget *)o; struct frb *f = INST_DATA(cl, o); struct IBox b; const struct TagItem *l = ((struct opSet *)m)->ops_AttrList; ULONG v; BOOL size;
    switch (m[0]) {
    case OM_NEW: if (!(o = (Object *)super(cl, o, m))) return 0; g = (struct Gadget *)o; f = INST_DATA(cl, o);
        if (g->GadgetText && framed(g)) { struct DrawInfo *di = (struct DrawInfo *)GetTagData(GA_DrawInfo, 0, l); contents(ib, g, di, &b); around(g, f, di, &b, 0, 0); if (f->laid && (FindTagItem(GA_Width, (struct TagItem *)l) || FindTagItem(GA_Height, (struct TagItem *)l))) around(g, f, di, &b, GetTagData(GA_Width, g->Width, l), GetTagData(GA_Height, g->Height, l)); } return (ULONG)o;
    case OM_SET: case OM_UPDATE: v = super(cl, o, m); size = FindTagItem(GA_Width, (struct TagItem *)l) || FindTagItem(GA_Height, (struct TagItem *)l); if (!size) return v; { struct GadgetInfo *gi = ((struct opSet *)m)->ops_GInfo; if (f->laid && g->GadgetText && framed(g)) { contents(ib, g, gi ? gi->gi_DrInfo : NULL, &b); around(g, f, gi ? gi->gi_DrInfo : NULL, &b, g->Width, g->Height); } redraw(ib, o, gi, GREDRAW_REDRAW); } return v;
    case GM_RENDER: {
        struct gpRender *r = (struct gpRender *)m; struct RastPort *rp = r->gpr_RPort; struct DrawInfo *di; ULONG st; UWORD k = g->Flags & GFLG_LABELMASK; if (!r->gpr_GInfo || r->gpr_Redraw == GREDRAW_TOGGLE) return 0; st = istate(g, r->gpr_GInfo); di = r->gpr_GInfo->gi_DrInfo; i_gbox(&r->gpr_GInfo->gi_Domain, g, &b); if (!framed(g)) super(cl, o, m);
        else { struct impDraw d; struct RastPort c = *rp; d.MethodID = IM_DRAWFRAME; d.imp_RPort = &c; d.imp_Offset.X = b.Left; d.imp_Offset.Y = b.Top; d.imp_State = st; d.imp_DrInfo = di; d.imp_Dimensions.Width = b.Width; d.imp_Dimensions.Height = b.Height; send(g->GadgetRender, &d); }
        if (!g->GadgetText) return 0; b.Left += f->x; b.Top += f->y; v = di ? di->dri_Pens[st == IDS_SELECTED ? FILLTEXTPEN : TEXTPEN] : 1;
        if (k == GFLG_LABELIMAGE) i_DrawImageState(rp, (struct Image *)g->GadgetText, b.Left, b.Top, st, di, ib); else if (k == GFLG_LABELITEXT) i_texts(ib, rp, g->GadgetText, b.Left, b.Top, v);
        else { const char *s = (const char *)g->GadgetText, *e = s; while (*e) e++; if (di && di->dri_Font) SetFont(rp, di->dri_Font); SetAPen(rp, v); SetDrMd(rp, JAM1); Move(rp, b.Left, b.Top); if (e > s) Text(rp, (STRPTR)s, e - s); } return 0; }
    }
    return super(cl, o, m);
}

/* ---- propgclass ---- */
struct prp { struct PropInfo p; struct Image im; UWORD total, visible, top; };       /* 100, 25 and 0 at first */
static BOOL propset(struct IntBase *ib, struct Gadget *g, struct prp *d, const struct TagItem *l, BOOL made)
{
    struct TagItem *s = (struct TagItem *)l, *t; BOOL scale = FALSE, other = FALSE;
    while ((t = NextTagItem(&s))) { ULONG v = t->ti_Data; switch (t->ti_Tag) {
        case PGA_Freedom: d->p.Flags = d->p.Flags & ~(FREEHORIZ | FREEVERT) | (v & (FREEHORIZ | FREEVERT) ? v & (FREEHORIZ | FREEVERT) : FREEVERT); break; case PGA_Borderless: bit(&d->p.Flags, PROPBORDERLESS, v); break; case PGA_NewLook: bit(&d->p.Flags, PROPNEWLOOK, v); break;
        /* PGA_HorizPot, HorizBody, VertPot and VertBody do nothing in 3.1 either */
        /* drawn again when one of the numbers is another one than before, wherever the knob then is; the direction alone draws nothing, and the same numbers again leave the knob as it is (tests/propdraw.c) */
        case PGA_Total: if (d->total != (UWORD)v) other = TRUE; d->total = v; scale = TRUE; break; case PGA_Visible: if (d->visible != (UWORD)v) other = TRUE; d->visible = v; scale = TRUE; break; case PGA_Top: if (d->top != (UWORD)v) other = TRUE; d->top = v; scale = TRUE; break; case GA_Image: if (v) d->p.Flags &= ~AUTOKNOB; break; } }
    if (scale && (other || made)) { UWORD body = 0xffff, pot = 0, hidden = d->total > d->visible ? d->total - d->visible : 0; if (d->top > hidden) d->top = hidden; if (hidden) { WORD over = d->visible > 1; body = d->visible ? UDivMod32(UMult32(d->visible - over, 0xffff), d->total - over) : 0; pot = UDivMod32(UMult32(d->top, 0xffff), hidden); } if (d->p.Flags & FREEHORIZ) { d->p.HorizBody = body; d->p.HorizPot = pot; } else { d->p.VertBody = body; d->p.VertPot = pot; } }
    return other;
}
/* the first line that the knob stands for */
static UWORD topline(struct IntBase *ib, const struct prp *d) { UWORD hidden = d->total > d->visible ? d->total - d->visible : 0; return UDivMod32(UMult32(d->p.Flags & FREEHORIZ ? d->p.HorizPot : d->p.VertPot, hidden) + 0x7fff, 0xffff); }
static DISPATCHER(prop)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct Gadget *g = (struct Gadget *)o; struct prp *d = INST_DATA(cl, o); ULONG v; struct opGet *q = (struct opGet *)m;
    switch (m[0]) {
    case OM_NEW: if (!(o = (Object *)super(cl, o, m))) return 0; g = (struct Gadget *)o; d = INST_DATA(cl, o); SPEC(g) = &d->p; d->p.Flags = AUTOKNOB | FREEVERT; d->total = 100; d->visible = 25; if (!g->GadgetRender) g->GadgetRender = &d->im; g->Flags |= GFLG_GADGIMAGE; propset(ib, g, d, ((struct opSet *)m)->ops_AttrList, TRUE); return (ULONG)o;
    case OM_SET: case OM_UPDATE: v = super(cl, o, m); if (propset(ib, g, d, ((struct opSet *)m)->ops_AttrList, FALSE)) redraw(ib, o, ((struct opSet *)m)->ops_GInfo, GREDRAW_UPDATE); return v;
    case OM_GET: if (q->opg_AttrID == PGA_Top) { *q->opg_Storage = d->top; return TRUE; } if (q->opg_AttrID == PGA_Freedom) { *q->opg_Storage = d->p.Flags & (FREEHORIZ | FREEVERT); return TRUE; } break;
    case GM_RENDER: { struct gpRender *r = (struct gpRender *)m; struct IBox b; if (!r->gpr_GInfo || r->gpr_Redraw == GREDRAW_TOGGLE) return 0; i_prop(ib, r->gpr_GInfo, r->gpr_RPort, g, r->gpr_Redraw); if (g->Flags & GFLG_DISABLED && !(g->Flags & GFLG_IMAGEDISABLE)) { i_gbox(&r->gpr_GInfo->gi_Domain, g, &b); i_ghost(ib, r->gpr_GInfo, r->gpr_RPort, &b); } return 0; }
    case GM_GOACTIVE: case GM_HANDLEINPUT: {
        struct gpInput *i = (struct gpInput *)m; struct InputEvent *e = i->gpi_IEvent; UWORD t; if (!ib->in || !e) return GMR_NOREUSE; if (e->ie_Class != IECLASS_RAWMOUSE) return GMR_MEACTIVE;
        if (m[0] == GM_GOACTIVE) { if (i_knob(ib, i->gpi_GInfo, g, i->gpi_Mouse.X, i->gpi_Mouse.Y, TRUE)) return GMR_MEACTIVE; d->top = topline(ib, d); redraw(ib, o, i->gpi_GInfo, GREDRAW_UPDATE); news(o, i->gpi_GInfo, FALSE, PGA_Top, d->top, g->GadgetID); if (i->gpi_Termination) *i->gpi_Termination = d->top; return GMR_NOREUSE | GMR_VERIFY; }
        if (e->ie_Code == IECODE_NOBUTTON) { if (i_knob(ib, i->gpi_GInfo, g, i->gpi_Mouse.X, i->gpi_Mouse.Y, FALSE)) { redraw(ib, o, i->gpi_GInfo, GREDRAW_UPDATE); if ((t = topline(ib, d)) != d->top) { d->top = t; news(o, i->gpi_GInfo, TRUE, PGA_Top, t, g->GadgetID); } } return GMR_MEACTIVE; }
        if (e->ie_Code != SELECTUP) return GMR_MEACTIVE; news(o, i->gpi_GInfo, FALSE, PGA_Top, d->top, g->GadgetID); if (i->gpi_Termination) *i->gpi_Termination = d->top; return GMR_NOREUSE | GMR_VERIFY; }
    }
    return super(cl, o, m);
}

/* ---- strgclass ---- */
#define SPARE 12                                /* a number is never cut off: 3.1 writes it whatever MaxChars is */
struct str { struct StringInfo s; struct StringExtend x; UWORD own; };       /* own: which buffers are ours */
static LONG number(const UBYTE *s) { LONG v = 0; BOOL neg = FALSE; if (*s == '-' || *s == '+') neg = *s++ == '-'; for (; *s >= '0' && *s <= '9'; s++) v = v * 8 + v + v + (*s - '0'); return neg ? -v : v; }
static void digits(struct IntBase *ib, LONG n, UBYTE *to, WORD room) { UBYTE b[12]; WORD i = 0; ULONG v = n < 0 ? -n : n; if (room <= 0) return; do { b[i++] = '0' + UDivMod32(v, 10) * -10 + v; v = UDivMod32(v, 10); } while (v); if (n < 0) b[i++] = '-'; while (i && --room) *to++ = b[--i]; *to = 0; }
static void copy(UBYTE *to, const UBYTE *s, WORD room) { if (room <= 0) return; while (--room && *s) *to++ = *s++; *to = 0; }
static BOOL strset(struct IntBase *ib, struct Gadget *g, struct str *d, const struct TagItem *l)
{
    struct TagItem *s = (struct TagItem *)l, *t; BOOL draw = FALSE; WORD n; static const struct { ULONG tag, bit; } mode[] = { { STRINGA_ReplaceMode, SGM_REPLACE }, { STRINGA_FixedFieldMode, SGM_FIXEDFIELD }, { STRINGA_NoFilterMode, SGM_NOFILTER }, { STRINGA_ExitHelp, SGM_EXITHELP } };
    while ((t = NextTagItem(&s))) { ULONG v = t->ti_Data; BOOL seen = TRUE; switch (t->ti_Tag) {
        case STRINGA_BufferPos: case STRINGA_DispPos: break; case STRINGA_AltKeyMap: d->s.AltKeyMap = (APTR)v; bit(&g->Activation, GACT_ALTKEYMAP, v); seen = FALSE; break; case STRINGA_Font: d->x.Font = (APTR)v; break;
        case STRINGA_Pens: d->x.Pens[0] = v; d->x.Pens[1] = v >> 8; break; case STRINGA_ActivePens: d->x.ActivePens[0] = v; d->x.ActivePens[1] = v >> 8; break; case STRINGA_EditHook: d->x.EditHook = (APTR)v; seen = FALSE; break; case STRINGA_EditModes: d->x.InitialModes = v; seen = FALSE; break;
        case STRINGA_Justification: g->Activation = g->Activation & ~(GACT_STRINGCENTER | GACT_STRINGRIGHT) | v & (GACT_STRINGCENTER | GACT_STRINGRIGHT); break;
        case STRINGA_LongVal: g->Activation |= GACT_LONGINT; d->s.LongInt = v; digits(ib, v, d->s.Buffer, d->own & 1 ? 12 : d->s.MaxChars); break; case STRINGA_TextVal: g->Activation &= ~GACT_LONGINT; d->s.LongInt = 0; if (v) copy(d->s.Buffer, (const UBYTE *)v, d->s.MaxChars - 1); else if (d->s.MaxChars > 0) d->s.Buffer[0] = 0; break;
        default: seen = FALSE; } draw |= seen; }
    for (n = 0; n < 4; n++) if ((t = FindTagItem(mode[n].tag, (struct TagItem *)l))) { if (t->ti_Data) d->x.InitialModes |= mode[n].bit; else d->x.InitialModes &= ~mode[n].bit; }
    d->s.BufferPos = GetTagData(STRINGA_BufferPos, d->s.BufferPos, l); d->s.DispPos = GetTagData(STRINGA_DispPos, d->s.DispPos, l); return draw;      /* of these the first counts */
}
static void strfree(struct IntBase *ib, struct str *d) { if (d->own & 1) FreeMem(d->s.Buffer, d->s.MaxChars + SPARE); if (d->own & 2) FreeMem(d->s.UndoBuffer, d->s.MaxChars + SPARE); if (d->own & 4) FreeMem(d->x.WorkBuffer, d->s.MaxChars + SPARE); d->own = 0; }
static DISPATCHER(string)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct Gadget *g = (struct Gadget *)o; struct str *d = INST_DATA(cl, o); ULONG v; struct opGet *q = (struct opGet *)m;
    switch (m[0]) {
    case OM_NEW: { const struct TagItem *l = ((struct opSet *)m)->ops_AttrList; UWORD n; if (!(o = (Object *)super(cl, o, m))) return 0; g = (struct Gadget *)o; d = INST_DATA(cl, o); SPEC(g) = &d->s; d->s.Extension = &d->x; g->Activation |= GACT_STRINGEXTEND; d->x.Pens[0] = d->x.ActivePens[0] = 1;
        d->s.MaxChars = n = GetTagData(STRINGA_MaxChars, SG_DEFAULTMAXCHARS, l); if (n) { if (!(d->s.Buffer = (APTR)GetTagData(STRINGA_Buffer, 0, l)) && (d->s.Buffer = AllocMem((ULONG)(UWORD)n + SPARE, MEMF_PUBLIC | MEMF_CLEAR))) d->own |= 1; if (!(d->s.UndoBuffer = (APTR)GetTagData(STRINGA_UndoBuffer, 0, l)) && (d->s.UndoBuffer = AllocMem((ULONG)(UWORD)n + SPARE, MEMF_PUBLIC | MEMF_CLEAR))) d->own |= 2; if (!(d->x.WorkBuffer = (APTR)GetTagData(STRINGA_WorkBuffer, 0, l)) && (d->x.WorkBuffer = AllocMem((ULONG)(UWORD)n + SPARE, MEMF_PUBLIC | MEMF_CLEAR))) d->own |= 4; }
        if (!d->s.Buffer || !d->s.UndoBuffer || !d->x.WorkBuffer) { v = OM_DISPOSE; coerce(cl, o, &v); return 0; } strset(ib, g, d, l); return (ULONG)o; }
    case OM_DISPOSE: strfree(ib, d); break;
    case OM_SET: case OM_UPDATE: v = super(cl, o, m); if (strset(ib, g, d, ((struct opSet *)m)->ops_AttrList)) redraw(ib, o, ((struct opSet *)m)->ops_GInfo, GREDRAW_REDRAW); return v;
    case OM_GET: if (q->opg_AttrID == STRINGA_LongVal) { *q->opg_Storage = g->Activation & GACT_LONGINT ? number(d->s.Buffer) : 0; return TRUE; } if (q->opg_AttrID == STRINGA_TextVal) { *q->opg_Storage = (ULONG)d->s.Buffer; return TRUE; } break;
    case GM_RENDER: { struct gpRender *r = (struct gpRender *)m; struct IBox b; if (!r->gpr_GInfo || r->gpr_Redraw == GREDRAW_TOGGLE) return 0; i_string(ib, r->gpr_GInfo, r->gpr_RPort, g); if (g->Flags & GFLG_DISABLED && !(g->Flags & GFLG_IMAGEDISABLE)) { i_gbox(&r->gpr_GInfo->gi_Domain, g, &b); i_ghost(ib, r->gpr_GInfo, r->gpr_RPort, &b); } return 0; }
    case GM_GOACTIVE: case GM_HANDLEINPUT: { struct gpInput *i = (struct gpInput *)m; return i_type(ib, i->gpi_GInfo, g, i->gpi_IEvent, i->gpi_Mouse.X, i->gpi_Mouse.Y, i->gpi_Termination, m[0]); }
    case GM_GOINACTIVE: { struct GadgetInfo *gi = ((struct gpGoInactive *)m)->gpgi_GInfo; i_type(ib, gi, g, NULL, 0, 0, NULL, GM_GOINACTIVE); if (g->Activation & GACT_LONGINT) news(o, gi, FALSE, STRINGA_LongVal, number(d->s.Buffer), g->GadgetID); else news(o, gi, FALSE, STRINGA_TextVal, (ULONG)d->s.Buffer, g->GadgetID); return 0; }
    }
    return super(cl, o, m);
}

/* ---- groupgclass ---- */
struct grp { struct MinList members; struct Gadget *active; ULONG pad[2]; };
static void place(Object *o, struct Gadget *g, struct GadgetInfo *gi, WORD dx, WORD dy) { struct TagItem t[3]; struct opSet s; t[0].ti_Tag = GA_Left; t[0].ti_Data = g->LeftEdge + dx; t[1].ti_Tag = GA_Top; t[1].ti_Data = g->TopEdge + dy; t[2].ti_Tag = TAG_DONE; s.MethodID = OM_SET; s.ops_AttrList = t; s.ops_GInfo = gi; send(g, &s); }
static DISPATCHER(group)
{
    struct Gadget *g = (struct Gadget *)o, *k; struct grp *d = INST_DATA(cl, o); struct MinNode *n, *next; ULONG a[2], v; WORD x, y;
    switch (m[0]) {
    case OM_NEW: if (!(o = (Object *)super(cl, o, m))) return 0; g = (struct Gadget *)o; d = INST_DATA(cl, o); g->Width = g->Height = 0; d->members.mlh_Head = (struct MinNode *)&d->members.mlh_Tail; d->members.mlh_TailPred = (struct MinNode *)&d->members.mlh_Head; return (ULONG)o;
    case OM_DISPOSE: for (n = d->members.mlh_Head; (next = n->mln_Succ); n = next) { a[0] = OM_REMOVE; send(BASEOBJECT(n), a); a[0] = OM_DISPOSE; send(BASEOBJECT(n), a); } break;
    case OM_SET: case OM_UPDATE: x = g->LeftEdge; y = g->TopEdge; v = super(cl, o, m); x = g->LeftEdge - x; y = g->TopEdge - y; if (x | y) for (n = d->members.mlh_Head; n->mln_Succ; n = n->mln_Succ) place(o, (struct Gadget *)BASEOBJECT(n), ((struct opSet *)m)->ops_GInfo, x, y); return v;
    case OM_ADDMEMBER: k = (struct Gadget *)((struct opMember *)m)->opam_Object; a[0] = OM_ADDTAIL; a[1] = (ULONG)&d->members; v = send(k, a); x = k->LeftEdge + k->Width; y = k->TopEdge + k->Height; if (x > g->Width) g->Width = x; if (y > g->Height) g->Height = y; place(o, k, NULL, g->LeftEdge, g->TopEdge); return v;
    case OM_REMMEMBER: a[0] = OM_REMOVE; return send(((struct opMember *)m)->opam_Object, a);
    case GM_RENDER: for (n = d->members.mlh_Head; n->mln_Succ; n = n->mln_Succ) { struct gpRender r = *(struct gpRender *)m; send(BASEOBJECT(n), &r); } return 0;
    case GM_GOACTIVE: case GM_HANDLEINPUT: { struct gpInput i = *(struct gpInput *)m; struct IBox b, q; if (!(k = d->active)) return GMR_NOREUSE; i_gbox(&i.gpi_GInfo->gi_Domain, g, &b); i_gbox(&i.gpi_GInfo->gi_Domain, k, &q); i.gpi_Mouse.X += b.Left - q.Left; i.gpi_Mouse.Y += b.Top - q.Top; return send(k, &i); }
    case GM_GOINACTIVE: { struct gpGoInactive i = *(struct gpGoInactive *)m; if (!(k = d->active)) return 0; d->active = NULL; return send(k, &i); }
    case GM_HITTEST: { struct gpHitTest h = *(struct gpHitTest *)m; struct IBox b, q; struct IBox none; const struct IBox *dom = h.gpht_GInfo ? &h.gpht_GInfo->gi_Domain : &none; none.Width = none.Height = 0; i_gbox(dom, g, &b); d->active = NULL;
        for (n = d->members.mlh_Head; n->mln_Succ; n = n->mln_Succ) { k = (struct Gadget *)BASEOBJECT(n); i_gbox(dom, k, &q); x = h.gpht_Mouse.X + b.Left - q.Left; y = h.gpht_Mouse.Y + b.Top - q.Top; if (x < 0 || y < 0 || x >= q.Width || y >= q.Height) continue; { struct gpHitTest c = h; c.gpht_Mouse.X = x; c.gpht_Mouse.Y = y; if ((v = send(k, &c))) { d->active = k; return v; } } } return 0; }
    }
    return super(cl, o, m);
}

void i_gadclasses(struct IntBase *ib, Class *root)
{
    Class *c, *b; if (!(c = i_addclass(ib, GADGETCLASS, root, sizeof(struct gad), gadget))) return; ib->gadgets = c;
    if ((b = i_addclass(ib, BUTTONGCLASS, c, 0, button))) i_addclass(ib, FRBUTTONCLASS, b, sizeof(struct frb), frbutton);
    i_addclass(ib, PROPGCLASS, c, sizeof(struct prp), prop); i_addclass(ib, STRGCLASS, c, sizeof(struct str), string); i_addclass(ib, GROUPGCLASS, c, sizeof(struct grp), group);
}
