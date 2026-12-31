/* SPDX-License-Identifier: MPL-2.0 */
/* gadtools.library: making gadgets, their attributes, and what the library draws itself */
#include "gadtools.h"
extern void t_format(char **p, const char *fmt, const LONG *arg); extern const char t_names[];

struct GB *t_init(register struct GB *gb R(d0), register struct ExecBase *sys R(a6))
{
    const char *n = t_names; gb->ib = (APTR)OpenLibrary(n, 39); n += t_len(n) + 1; gb->gfx = (APTR)OpenLibrary(n, 39); n += t_len(n) + 1; gb->util = OpenLibrary(n, 37); if (!gb->ib || !gb->gfx || !gb->util) return NULL;
    gb->img = MakeClass(NULL, "imageclass", NULL, sizeof(struct img), 0); gb->pal = MakeClass(NULL, "gadgetclass", NULL, sizeof(struct gt), 0); if (!gb->img || !gb->pal) return NULL;
    gb->img->cl_Dispatcher.h_Entry = (ULONG (*)())t_img; gb->pal->cl_Dispatcher.h_Entry = (ULONG (*)())t_pal; gb->img->cl_UserData = gb->pal->cl_UserData = (ULONG)gb; gb->lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED; gb->lib.lib_Revision = 100; return gb;
}
struct GB *t_open(BASE) { gb->lib.lib_OpenCnt++; return gb; }

APTR t_GetVisualInfoA(register struct Screen *s R(a0), register const struct TagItem *l R(a1), BASE)
{
    struct vi *v; if (!s || !(v = AllocVec(sizeof(*v), MEMF_CLEAR))) return NULL; v->scr = s; if (!(v->di = GetScreenDrawInfo(s))) { FreeVec(v); return NULL; } v->pens = v->di->dri_Pens; return v;
}
void t_FreeVisualInfo(register struct vi *v R(a0), BASE) { if (!v) return; FreeScreenDrawInfo(v->scr, v->di); FreeVec(v); }
void t_DrawBevelBoxA(register struct RastPort *rp R(a0), register WORD x R(d0), register WORD y R(d1), register WORD w R(d2), register WORD h R(d3), register const struct TagItem *l R(a1), BASE)
{
    struct vi *v = (struct vi *)GetTagData(GT_VisualInfo, 0, l); struct RastPort c; if (!v || !rp) return; c = *rp; SetDrMd(&c, JAM1); SetAfPt(&c, NULL, 0); t_bevel(gb, &c, v->pens, GetTagData(GTBB_FrameType, BBFT_BUTTON, l), FindTagItem(GTBB_Recessed, l) != NULL, x, y, w, h);
}

/* ---- helpers ---- */
BOOL t_tag(G, ULONG tag, const struct TagItem *l, LONG *v) { struct TagItem *t = FindTagItem(tag, l); if (!t) return FALSE; *v = t->ti_Data; return TRUE; }
int t_width(G, struct TextFont *f, const char *s, int n) { struct RastPort rp; if (n <= 0) return 0; InitRastPort(&rp); SetFont(&rp, f); return TextLength(&rp, s, n); }
void t_fmt(G, char *buf, LONG size, const char *fmt, const LONG *arg) { char *p[2]; p[0] = buf; p[1] = buf + size - 1; t_format(p, fmt, arg); buf[size - 1] = 0; }
struct Requester *t_req(struct Window *w, struct Gadget *g) { struct Requester *r; struct Gadget *q; if (!w || !(g->GadgetType & GTYP_REQGADGET)) return NULL; for (r = w->FirstRequest; r; r = r->OlderRequest) for (q = r->ReqGadget; q; q = q->NextGadget) if (q == g) return r; return NULL; }
void t_redraw(G, Gad *g, struct Window *w, struct Requester *r) { if (w && g) RefreshGList((struct Gadget *)g, w, r, 1); }
static struct RastPort *port(struct Window *w, struct Requester *r) { return r && r->ReqLayer ? r->ReqLayer->rp : w->RPort; }
static char *copy(G, const char *s) { int n = t_len(s) + 1; char *d = AllocVec(n, 0); if (d) CopyMem((APTR)(s ? s : ""), d, n); return d; }

/* one of intuition's gadgets, behind the ones already there */
static void init(struct mk *k, Gad *g, struct part *p, int part, int x, int y, int w, int h, UWORD flags, UWORD act, UWORD type)
{
    g->LeftEdge = x; g->TopEdge = y; g->Width = w; g->Height = h; g->Flags = flags; g->Activation = act; g->GadgetType = type | 0x0100; g->GadgetID = k->ng->ng_GadgetID; g->UserData = k->ng->ng_UserData; p->kind = k->kind; p->part = part; if (k->last) k->last->NextGadget = g; else k->first = g; k->last = g; g->NextGadget = NULL;
    if (flags & GFLG_EXTENDED) { g->MoreFlags = GMORE_BOUNDS | (part == MAIN ? GMORE_GADGETHELP : 0); g->BoundsLeftEdge = x; g->BoundsTopEdge = y; g->BoundsWidth = w; g->BoundsHeight = h; }
}
Gad *t_part(struct mk *k, int part, int x, int y, int w, int h, UWORD flags, UWORD act, UWORD type) { Gad *g = AllocVec(sizeof(Gad) + (part == MAIN ? sizeof(struct gt) : sizeof(struct part)), MEMF_CLEAR); if (g) init(k, g, (struct part *)(g + 1), part, x, y, w, h, flags, act, type); return g; }
/* the main gadget: it has the font, the label and the kind's data */
static struct gt *mainpart(struct mk *k, struct gt *t, Gad *g) { t->vi = k->vi; t->font = k->font; k->font = NULL; t->style = k->style; k->m = t; { Gad *q; for (q = k->first; q; q = q->NextGadget) { struct GB *gb = k->gb; PART(gb, q)->main = g; } } return t; }
static struct gt *makemain(struct mk *k, int x, int y, int w, int h, UWORD flags, UWORD act, UWORD type) { Gad *g = t_part(k, MAIN, x, y, w, h, flags | GFLG_EXTENDED, act, type); return g ? mainpart(k, (struct gt *)(g + 1), g) : NULL; }
static void bounds(Gad *g, int x, int y, int x2, int y2)                                   /* these are part of it too, seen from its corner */
{
    int l = g->BoundsLeftEdge, t = g->BoundsTopEdge, r = l + g->BoundsWidth, b = t + g->BoundsHeight; x += g->LeftEdge; y += g->TopEdge; x2 += g->LeftEdge; y2 += g->TopEdge; if (x < l) l = x; if (y < t) t = y; if (x2 > r) r = x2; if (y2 > b) b = y2; g->BoundsLeftEdge = l; g->BoundsTopEdge = t; g->BoundsWidth = r - l; g->BoundsHeight = b - t;
}
void t_place(ULONG where, int w, int h, int tw, int fh, int *x, int *y)
{
    *x = (w - tw + 1) >> 1; *y = (h - fh + 1) >> 1; if (where & PLACETEXT_LEFT) *x = -8 - tw; else if (where & PLACETEXT_RIGHT) *x = w + 7; else if (where & PLACETEXT_ABOVE) *y = -4 - fh; else if (where & PLACETEXT_BELOW) *y = h + 3;
}
/* the label without its mark, and the letter that is underlined as a text of its own behind it */
static BOOL letters(struct mk *k, struct gt *t, const char *s, int *under)
{
    struct GB *gb = k->gb; LONG c = 0; char *d; int i; *under = -1; if (!(t->label = d = copy(gb, s))) return FALSE; if (t_tag(gb, GT_Underscore, k->tags, &c) && c) for (i = 0; d[i]; i++) if (d[i] == (char)c) { char *q = d + i; while ((*q = q[1])) q++; if (d[i]) *under = i; break; } return TRUE;
}
static void itext(struct gt *t, int style, struct IntuiText *it, int pen, int x, int y, const char *s) { t->ta[0].ta_Name = t->font->tf_Message.mn_Node.ln_Name; t->ta[0].ta_YSize = t->font->tf_YSize; t->ta[0].ta_Style = style; t->ta[0].ta_Flags = t->font->tf_Flags & ~FPF_REMOVED; it->FrontPen = pen; it->DrawMode = JAM1; it->LeftEdge = x; it->TopEdge = y; it->ITextFont = &t->ta[0]; it->IText = (STRPTR)s; }
BOOL t_label(struct mk *k, Gad *g, struct gt *t, const char *s, ULONG where, int dx, int dy, int w, int h)
{
    struct GB *gb = k->gb; int x, y, u, tw, pen = t->vi->pens[k->flags & NG_HIGHLABEL ? HIGHLIGHTTEXTPEN : TEXTPEN]; ULONG f = k->flags & 31; if (!s) return TRUE; if (!letters(k, t, s, &u)) return FALSE; tw = t_width(gb, t->font, t->label, t_len(t->label)); if (k->kind == GENERIC_KIND) x = y = 0; else t_place(f ? f : where, w, h, tw, k->fh, &x, &y);
    x -= dx; y -= dy; itext(t, k->style, &t->it[0], pen, x, y, t->label); if (u >= 0) { char *c = AllocVec(2, MEMF_CLEAR); if (!c) return FALSE; c[0] = t->label[u]; itext(t, k->style, &t->it[1], pen, x + t_width(gb, t->font, t->label, u), y, c); t->ta[1] = t->ta[0]; t->ta[1].ta_Style |= FSF_UNDERLINED; t->it[1].ITextFont = &t->ta[1]; t->it[0].NextText = &t->it[1]; }
    g->GadgetText = &t->it[0]; if (k->kind != GENERIC_KIND) bounds(g, x, y, x + tw + 1, y + k->fh + 1); return TRUE;
}
static BOOL face(struct mk *k, struct gt *t, int type, BOOL both, int x, int y, int w, int h) { struct GB *gb = k->gb; Gad *g = t->p.main; if (!(t->p.im = t_newimage(gb, t->vi, t, type, x, y, w, h))) return FALSE; g->GadgetRender = t->p.im; if (both) g->SelectRender = t->p.im; return TRUE; }
static struct Image *sysimage(struct mk *k, int which, int w, int h) { struct GB *gb = k->gb; return NewObjectA(NULL, "sysiclass", T(SYSIA_DrawInfo, (ULONG)k->vi->di, SYSIA_Which, which, IA_Width, w, IA_Height, h)); }
/* the box around a slider or a scroller, its knob, and the arrows. high: of an arrow, 0: none */
static BOOL knob(struct mk *k, int x, int y, int w, int h, BOOL vert, int arrow)
{
    struct { Gad g; struct part p; struct PropInfo pi; struct Image im; } *b; struct GB *gb = k->gb; int len = (vert ? h : w) - 2 * arrow, i; if (!(b = AllocVec(sizeof(*b), MEMF_CLEAR))) return FALSE;
    init(k, &b->g, &b->p, PROP, x + 4, y + 2, vert ? w - 8 : len - 8, vert ? len - 4 : h - 4, GFLG_GADGHNONE | GFLG_GADGIMAGE, GACT_RELVERIFY | GACT_IMMEDIATE | GACT_FOLLOWMOUSE, GTYP_PROPGADGET); b->g.SpecialInfo = &b->pi; b->g.GadgetRender = &b->im; b->pi.Flags = AUTOKNOB | PROPBORDERLESS | (vert ? FREEVERT : FREEHORIZ);
    if (arrow) for (i = 0; i < 2; i++) { Gad *g = t_part(k, i ? MORE : LESS, vert ? x : x + len + i * arrow, vert ? y + len + i * arrow : y, vert ? w : arrow, vert ? arrow : h, GFLG_EXTENDED | GFLG_GADGHIMAGE | GFLG_GADGIMAGE, GACT_RELVERIFY | GACT_IMMEDIATE, GTYP_BOOLGADGET); struct part *p; if (!g) return FALSE; p = (struct part *)(g + 1); if (!(p->im = t_newimage(gb, k->vi, NULL, (vert ? UP : LEFT) + i, 0, 0, g->Width, g->Height))) return FALSE; g->GadgetRender = g->SelectRender = p->im; }
    return TRUE;
}
static void parts(struct mk *k, struct gt *t) { struct GB *gb = k->gb; Gad *g; for (g = k->first; g; g = g->NextGadget) { struct part *p = PART(gb, g); if (p->part == PROP) t->prop = g; else if (p->part == LESS) t->less = g; else if (p->part == MORE) t->more = g; else if (p->part == ROWS) t->rows = g; } }
static BOOL has(struct mk *k, ULONG tag) { struct GB *gb = k->gb; return GetTagData(tag, 0, k->tags) != 0; }

/* ---- the kinds ---- */
#define NONE GFLG_GADGHNONE
static BOOL mkbutton(struct mk *k) { struct GB *gb = k->gb; int u; struct gt *t = makemain(k, k->x, k->y, k->w, k->h, GFLG_GADGHIMAGE | GFLG_GADGIMAGE, GACT_RELVERIFY | (has(k, GA_Immediate) ? GACT_IMMEDIATE : 0), GTYP_BOOLGADGET); if (!t || !letters(k, t, k->ng->ng_GadgetText, &u)) return FALSE; t->it[1].LeftEdge = u; t->where = k->flags; if (*t->label) { int x, y, tw = t_width(gb, t->font, t->label, t_len(t->label)); t_place(k->flags, k->w, k->h, tw, k->fh, &x, &y); bounds(t->p.main, x, y, x + tw + 1, y + k->fh + 1); } return face(k, t, BUTTON, TRUE, 0, 0, k->w, k->h); }
static BOOL mkcheck(struct mk *k)
{
    struct gt *t; if (!has(k, GTCB_Scaled)) { k->w = CHECKBOX_WIDTH; k->h = CHECKBOX_HEIGHT; if (k->fh > 8) k->y += (k->fh - 7) / 2; } if (!(t = makemain(k, k->x, k->y, k->w, k->h, GFLG_GADGHIMAGE | GFLG_GADGIMAGE, GACT_RELVERIFY | GACT_TOGGLESELECT, GTYP_BOOLGADGET)) || !(t->p.im = sysimage(k, CHECKIMAGE, k->w, k->h))) return FALSE;
    t->p.main->GadgetRender = t->p.main->SelectRender = t->p.im; return t_label(k, t->p.main, t, k->ng->ng_GadgetText, PLACETEXT_LEFT, 0, 0, k->w, k->h);
}
static BOOL mktext(struct mk *k)
{
    struct GB *gb = k->gb; LONG v; struct gt *t = makemain(k, k->x, k->y, k->w, k->h, NONE | GFLG_GADGIMAGE, 0, 0); if (!t) return FALSE; t->u.t.fpen = t->vi->pens[TEXTPEN]; t->u.t.fmt = "%ld"; t->u.t.max = GetTagData(GTNM_MaxNumberLen, 10, k->tags) + 1; if (t->u.t.max < 2) t->u.t.max = 2; t->u.t.clip = has(k, GTTX_Clipped);
    t->border = has(k, k->kind == TEXT_KIND ? GTTX_Border : GTNM_Border); if (k->kind == NUMBER_KIND) { if (!(t->u.t.own = AllocVec(t->u.t.max, MEMF_CLEAR))) return FALSE; } else if (has(k, GTTX_CopyText) && t_tag(gb, GTTX_Text, k->tags, &v) && v) { if (!(t->u.t.own = copy(gb, (char *)v))) return FALSE; }
    if (t->border && !face(k, t, SUNK, FALSE, 0, 0, k->w, k->h)) return FALSE; return t_label(k, t->p.main, t, k->ng->ng_GadgetText, PLACETEXT_LEFT, 0, 0, k->w, k->h);
}
static BOOL mkstring(struct mk *k)
{
    struct GB *gb = k->gb; BOOL num = k->kind == INTEGER_KIND; int max = GetTagData(num ? GTIN_MaxChars : GTST_MaxChars, num ? 10 : 64, k->tags) + 1; UBYTE *b; LONG v; struct gt *t; UWORD act = GACT_RELVERIFY | GACT_STRINGEXTEND | (num ? GACT_LONGINT : 0) | (has(k, GA_Immediate) ? GACT_IMMEDIATE : 0) | GetTagData(STRINGA_Justification, 0, k->tags) & (GACT_STRINGCENTER | GACT_STRINGRIGHT);
    int in = (k->h - k->fh) / 2; if (in > 3) in = 3; if (max < 2) max = 2; if (k->h <= k->fh || !(t = makemain(k, k->x + 6, k->y + in, k->w - 12, k->h - 2 * in, (GetTagData(GA_TabCycle, TRUE, k->tags) ? GFLG_TABCYCLE : 0) | GFLG_GADGIMAGE, act, GTYP_STRGADGET))) return FALSE; bounds(t->p.main, -6, -in, k->w - 6, k->h - in);
    if (!(b = AllocVec(max * 2, MEMF_CLEAR))) return FALSE; t->u.g.si.Buffer = b; t->u.g.si.UndoBuffer = b + max; t->u.g.si.MaxChars = max; t->u.g.si.Extension = &t->u.g.se; t->p.main->SpecialInfo = &t->u.g.si; t->u.g.se.Font = t->font; t->u.g.se.Pens[0] = t->u.g.se.ActivePens[0] = t->vi->pens[TEXTPEN]; t->u.g.se.Pens[1] = t->u.g.se.ActivePens[1] = t->vi->pens[BACKGROUNDPEN];
    t->u.g.se.InitialModes = (has(k, STRINGA_ReplaceMode) ? SGM_REPLACE : 0) | (has(k, STRINGA_ExitHelp) ? SGM_EXITHELP : 0); if (t_tag(gb, GTST_EditHook, k->tags, &v)) t->u.g.se.EditHook = (struct Hook *)v; if (num) b[0] = '0';
    return face(k, t, RIDGE, FALSE, -6, -in, k->w, k->h) && t_label(k, t->p.main, t, k->ng->ng_GadgetText, PLACETEXT_LEFT, 6, in, k->w, k->h);
}
static BOOL mkcycle(struct mk *k) { struct GB *gb = k->gb; LONG v = 0; struct gt *t; if (!t_tag(gb, GTCY_Labels, k->tags, &v) || !v || !*(char **)v || !(t = makemain(k, k->x, k->y, k->w, k->h, GFLG_GADGHIMAGE | GFLG_GADGIMAGE, GACT_RELVERIFY, GTYP_BOOLGADGET))) return FALSE; return face(k, t, CYCLE, TRUE, 0, 0, k->w, k->h) && t_label(k, t->p.main, t, k->ng->ng_GadgetText, PLACETEXT_LEFT, 0, 0, k->w, k->h); }
static BOOL mkmx(struct mk *k)
{
    struct GB *gb = k->gb; const char **s = (const char **)GetTagData(GTMX_Labels, 0, k->tags); int n, x, y, step = k->fh + GetTagData(GTMX_Spacing, 1, k->tags), l = 0, u = 0, r, b; LONG where = 0; struct gt *t; ULONG f = k->flags & 31; if (!s || !*s) return FALSE; if (!f || f & PLACETEXT_LEFT) f = PLACETEXT_LEFT; y = k->y; if (!has(k, GTMX_Scaled)) { k->w = MX_WIDTH; k->h = MX_HEIGHT; if (k->fh > 8) y += (k->fh - 7) / 2; } r = k->w; b = y - k->y + k->h;
    for (n = 0; s[n]; n++) {
        struct mx { Gad g; struct part p; struct IntuiText it; } *m = AllocVec(sizeof(*m), MEMF_CLEAR); int tw = t_width(gb, k->font, s[n], t_len(s[n])), ty; if (!m) return FALSE; init(k, &m->g, &m->p, CHOICE, k->x, y + n * step, k->w, k->h, GFLG_GADGHIMAGE | GFLG_GADGIMAGE, GACT_IMMEDIATE, GTYP_BOOLGADGET); m->g.GadgetID = m->p.n = n; if (!(m->p.im = sysimage(k, MXIMAGE, k->w, k->h))) return FALSE; m->g.GadgetRender = m->g.SelectRender = m->p.im;
        t_place(f, k->w, k->h, tw, k->fh, &x, &ty); m->it.FrontPen = k->vi->pens[TEXTPEN]; m->it.DrawMode = JAM1; m->it.LeftEdge = x; m->it.TopEdge = ty; m->it.IText = (STRPTR)s[n]; m->g.GadgetText = &m->it; ty += y - k->y + n * step; if (x < l) l = x; if (ty < u) u = ty; if (x + tw + 1 > r) r = x + tw + 1; if (ty + k->fh + 1 > b) b = ty + k->fh + 1; tw = y - k->y + n * step + k->h; if (tw > b) b = tw;
    }
    if (!(t = makemain(k, k->x + l, k->y + u, r - l, b - u, NONE, 0, 0))) return FALSE; t->first = k->first; t->u.y.count = n; t->u.y.active = -1; itext(t, k->style, &t->it[0], 0, 0, 0, ""); { Gad *g; for (g = k->first; g != t->p.main; g = g->NextGadget) ((struct IntuiText *)g->GadgetText)->ITextFont = &t->ta[0]; }
    if (t_tag(gb, GTMX_TitlePlace, k->tags, &where)) { if (!where) where = PLACETEXT_ABOVE; k->flags = k->flags & ~31 | where; if (!t_label(k, t->p.main, t, k->ng->ng_GadgetText, where, 0, 0, r - l, b - u)) return FALSE; } return TRUE;
}
static BOOL mkslider(struct mk *k)
{
    struct GB *gb = k->gb; BOOL list = k->kind == SCROLLER_KIND; struct gt *t; LONG v = 0; BOOL vert = GetTagData(PGA_Freedom, LORIENT_HORIZ, k->tags) == LORIENT_VERT; if (list) t_tag(gb, GTSC_Arrows, k->tags, &v); if (!knob(k, k->x, k->y, k->w, k->h, vert, v) || !(t = makemain(k, k->x, k->y, k->w, k->h, NONE | GFLG_GADGIMAGE, 0, 0))) return FALSE; parts(k, t); t->vert = vert; t->imm = has(k, GA_Immediate); t->rel = has(k, GA_RelVerify);
    if (list) { t->u.c.visible = 2; if (!face(k, t, FRAME, FALSE, 0, 0, vert ? k->w : k->w - 2 * v, vert ? k->h - 2 * v : k->h)) return FALSE; } else { t->u.s.max = 15; t->u.s.fmt = NULL; t->u.s.func = (APTR)GetTagData(GTSL_DispFunc, 0, k->tags); t->u.s.len = GetTagData(GTSL_MaxLevelLen, 0, k->tags); if (t->u.s.len > 60) t->u.s.len = 60; if (t_tag(gb, GTSL_LevelFormat, k->tags, &v)) t->u.s.fmt = (char *)v; if (!face(k, t, FRAME, FALSE, 0, 0, k->w, k->h)) return FALSE; }
    if (!t_label(k, t->p.main, t, k->ng->ng_GadgetText, PLACETEXT_LEFT, 0, 0, k->w, k->h)) return FALSE;
    if (!list && t->u.s.fmt && t->u.s.len) { int x, y, w = GetTagData(GTSL_MaxPixelLen, t->u.s.len * t->font->tf_XSize, k->tags); ULONG f = GetTagData(GTSL_LevelPlace, PLACETEXT_LEFT, k->tags) & 31; t_place(f, k->w, k->h, w, k->fh, &x, &y); t->u.s.x = x; t->u.s.y = y; t->u.s.w = w; t->u.s.just = GetTagData(GTSL_Justification, f & (PLACETEXT_ABOVE | PLACETEXT_BELOW) ? GTJ_CENTER : f & PLACETEXT_LEFT ? GTJ_RIGHT : GTJ_LEFT, k->tags); }
    return TRUE;
}
static BOOL mklist(struct mk *k)
{
    struct GB *gb = k->gb; LONG v; int gap = GetTagData(LAYOUTA_Spacing, 0, k->tags), sw = GetTagData(GTLV_ScrollWidth, 16, k->tags), high = GetTagData(GTLV_ItemHeight, k->fh + gap, k->tags), n, a; struct Gadget *str = NULL; BOOL show = t_tag(gb, GTLV_ShowSelected, k->tags, &v); struct gt *t;
    if (show) str = (struct Gadget *)v; if (str) { if (!OURS(str) || PART(gb, str)->kind != STRING_KIND && PART(gb, str)->kind != INTEGER_KIND /* asl.library's font sizes; the choice does not show in it (tests/gtshow.c) */ || ((Gad *)str)->Width + 12 != k->w) return FALSE; k->h -= str->Height + 6; } if (high < 1) high = 1; if ((n = (k->h - 4) / high) < 1) return FALSE; k->h = n * high + 4; a = k->h / 4; if (a > high) a = high;
    if (!t_part(k, ROWS, k->x + 2, k->y + 2, k->w - sw - 4, n * high, NONE | GFLG_GADGIMAGE, GACT_RELVERIFY | GACT_IMMEDIATE | GACT_FOLLOWMOUSE, GTYP_BOOLGADGET) || !knob(k, k->x + k->w - sw, k->y, sw, k->h, TRUE, a)) return FALSE;
    { Gad *f = t_part(k, ROWS + 9, k->x + k->w - sw, k->y, sw, k->h, NONE | GFLG_GADGIMAGE | GFLG_EXTENDED, 0, 0); struct part *p; if (!f) return FALSE; p = (struct part *)(f + 1); if (!(p->im = t_newimage(gb, k->vi, NULL, FRAME, 0, 0, sw, k->h - 2 * a))) return FALSE; f->GadgetRender = p->im; }
    if (!(t = makemain(k, k->x, k->y, k->w, k->h, NONE | GFLG_GADGIMAGE, 0, 0))) return FALSE; parts(k, t); t->vert = TRUE; t->u.l.sel = -1; t->u.l.lines = n; t->u.l.high = high; t->u.l.show = show; t->u.l.only = has(k, GTLV_ReadOnly); t->u.l.hook = (struct Hook *)GetTagData(GTLV_CallBack, 0, k->tags); t->u.l.str = str;
    if (str) { str->LeftEdge = k->x + 6; str->TopEdge = k->y + k->h + 3; ((Gad *)str)->BoundsLeftEdge = k->x; ((Gad *)str)->BoundsTopEdge = k->y + k->h; }
    { static const UBYTE used[] = { TEXTPEN, BACKGROUNDPEN, FILLPEN, FILLTEXTPEN, BLOCKPEN }; ULONG top = GetTagData(GTLV_MaxPen, 0, k->tags); for (n = 0; n < 5; n++) if (t->vi->pens[used[n]] > top) top = t->vi->pens[used[n]]; for (n = 1; n <= top && n < 256; n <<= 1) t->u.l.mask |= n; }
    return face(k, t, t->u.l.only ? SUNK : FRAME, FALSE, 0, 0, k->w - sw, k->h) && t_label(k, t->p.main, t, k->ng->ng_GadgetText, PLACETEXT_ABOVE, 0, 0, k->w, k->h) && (!str || (bounds(t->p.main, 0, 0, k->w, k->h + str->Height + 6), TRUE));
}
static BOOL mkpalette(struct mk *k)
{
    struct GB *gb = k->gb; Gad *g = NewObjectA(gb->pal, NULL, T(GA_ID, k->ng->ng_GadgetID)); struct gt *t; if (!g) return FALSE; t = INST_DATA(gb->pal, g); init(k, g, &t->p, MAIN, k->x, k->y, k->w, k->h, NONE | GFLG_GADGIMAGE | GFLG_EXTENDED, GACT_RELVERIFY | GACT_IMMEDIATE, GTYP_CUSTOMGADGET); mainpart(k, t, g);
    if (!t_palmake(k)) return FALSE; g->BoundsWidth = g->Width; g->BoundsHeight = g->Height; return t_label(k, g, t, k->ng->ng_GadgetText, has(k, GTPA_IndicatorWidth) ? PLACETEXT_LEFT : PLACETEXT_ABOVE, 0, 0, g->Width, g->Height);
}
static BOOL mkgeneric(struct mk *k) { struct gt *t = makemain(k, k->x, k->y, k->w, k->h, 0, 0, 0); return t && t_label(k, t->p.main, t, k->ng->ng_GadgetText, 0, 0, 0, k->w, k->h); }

void t_free(G, Gad *g)
{
    struct part *p = PART(gb, g); struct gt *t = (struct gt *)p; if (gb->held == (struct Gadget *)g) gb->held = NULL; if (p->im) DisposeObject(p->im);
    if (p->part == MAIN) { if (t->label) FreeVec(t->label); if (t->it[1].IText) FreeVec(t->it[1].IText); if (t->font) CloseFont(t->font); if (p->kind == TEXT_KIND || p->kind == NUMBER_KIND) { if (t->u.t.own) FreeVec(t->u.t.own); } else if ((p->kind == STRING_KIND || p->kind == INTEGER_KIND) && t->u.g.si.Buffer) FreeVec(t->u.g.si.Buffer); }
    if ((g->GadgetType & GTYP_GTYPEMASK) == GTYP_CUSTOMGADGET) DisposeObject(g); else FreeVec(g);
}
static int level(G, Gad *g, struct gt *t, char *b) { LONG v = t->u.s.level; if (t->u.s.func) v = t->u.s.func((struct Gadget *)g, v); t_fmt(gb, b, t->u.s.len + 1, t->u.s.fmt, &v); return t_width(gb, t->font, b, t_len(b)); }
void t_FreeGadgets(register Gad *g R(a0), BASE) { while (g) { Gad *n = g->NextGadget; if (OURS(g)) t_free(gb, g); g = n; } }
Gad *t_CreateContext(register Gad **list R(a0), BASE) { struct NewGadget ng; struct mk k; UBYTE *p = (UBYTE *)&k; int i; for (i = 0; i < sizeof(k); i++) p[i] = 0; ng.ng_GadgetID = 0; ng.ng_UserData = NULL; k.gb = gb; k.ng = &ng; k.kind = 255; if (!t_part(&k, MAIN, 0, 0, 0, 0, NONE, 0, 0)) return NULL; PART(gb, k.first)->main = k.first; return *list = k.first; }

Gad *t_CreateGadgetA(register ULONG kind R(d0), register Gad *prev R(a0), register struct NewGadget *ng R(a1), register const struct TagItem *l R(a2), BASE)
{
    static const struct TextAttr topaz = { "topaz.font", 8 }; static BOOL (*const make[])(struct mk *) = { mkgeneric, mkbutton, mkcheck, mkstring, mklist, mkmx, mktext, mkcycle, mkpalette, mkslider, NULL, mkslider, mkstring, mktext }; struct mk k; UBYTE *p = (UBYTE *)&k; int i; BOOL ok; if (!prev || !ng || kind >= NUM_KINDS || kind == 10 || !ng->ng_VisualInfo) return NULL; for (i = 0; i < sizeof(k); i++) p[i] = 0;
    k.gb = gb; k.ng = ng; k.tags = l; k.kind = kind; k.vi = ng->ng_VisualInfo; k.x = ng->ng_LeftEdge; k.y = ng->ng_TopEdge; k.w = ng->ng_Width; k.h = ng->ng_Height; k.flags = ng->ng_Flags; if (!(k.font = OpenFont((struct TextAttr *)(ng->ng_TextAttr ? ng->ng_TextAttr : k.vi->scr->Font)))) k.font = OpenFont(k.vi->scr->Font); if (!k.font && !(k.font = OpenFont((struct TextAttr *)&topaz))) return NULL; k.fh = k.font->tf_YSize; k.style = (ng->ng_TextAttr ? ng->ng_TextAttr : k.vi->scr->Font)->ta_Style;
    ok = make[kind](&k); if (k.font) CloseFont(k.font); if (!ok) { t_FreeGadgets(k.first, gb); return NULL; } t_SetGadgetAttrsA((struct Gadget *)k.last, NULL, NULL, l, gb); if (kind == SLIDER_KIND && k.m->u.s.w) { struct gt *t = k.m; char b[64]; int x, y, w = level(gb, k.last, t, b); t_place(GetTagData(GTSL_LevelPlace, PLACETEXT_LEFT, l) & 31, k.w, k.h, w, k.fh, &x, &y); bounds(k.last, x, y, x + w + 1, y + k.fh + 1); } k.last->NextGadget = prev->NextGadget; prev->NextGadget = k.first; return k.last;
}

/* ---- drawing ---- */
static void line(G, struct gt *t, struct RastPort *rp, const char *s, int n, int x, int y, int w, int just, BOOL clip)                /* returns nothing: where it was is kept by text() */
{
    int tw, m = n; const char *q = s; if (clip) { m = t_fit(gb, rp, s, n, w, just == GTJ_RIGHT); if (just == GTJ_RIGHT) q = s + n - m; else if (just == GTJ_CENTER) q = s + (n - m) / 2; } tw = m > 0 ? TextLength(rp, q, m) : 0; if (just == GTJ_RIGHT) x += w - tw; else if (just == GTJ_CENTER) x += (w - tw) / 2; t->u.t.x = x; t->u.t.w = tw; if (m > 0) { Move(rp, x, y + t->font->tf_Baseline); Text(rp, q, m); }
}
void t_text(G, Gad *g, struct gt *t, struct RastPort *to, BOOL clean)
{
    struct RastPort rp = *to; int x = g->LeftEdge, y = g->TopEdge, w = g->Width, h = g->Height, ty = y + ((h - t->font->tf_YSize + 1) >> 1); const char *s = t->u.t.text; if (t->border) x += 4, w -= 8; SetAfPt(&rp, NULL, 0); SetFont(&rp, t->font); SetSoftStyle(&rp, t->style, 0xff); SetDrMd(&rp, JAM1);
    if (clean) { if (t->border) t_box(gb, &rp, x - 2, y + 1, x + w + 1, y + h - 2, t->vi->pens[BACKGROUNDPEN]); else t_box(gb, &rp, t->u.t.x, ty, t->u.t.x + t->u.t.w - 1, ty + t->font->tf_YSize - 1, t->vi->pens[BACKGROUNDPEN]); }
    if (t->p.kind == NUMBER_KIND) { t_fmt(gb, t->u.t.own, t->u.t.max, t->u.t.fmt, &t->u.t.num); s = t->u.t.own; } SetAPen(&rp, t->u.t.fpen); SetBPen(&rp, t->u.t.bpen); SetDrMd(&rp, t->u.t.jam2 ? JAM2 : JAM1); line(gb, t, &rp, s, t_len(s), x, ty, w, t->u.t.just, t->u.t.clip || t->border);
}
void t_level(G, Gad *g, struct gt *t, struct RastPort *to, BOOL clean)
{
    struct RastPort rp; char b[64]; int n, tw, x = g->LeftEdge + t->u.s.x, y = g->TopEdge + t->u.s.y; if (!t->u.s.fmt || !t->u.s.w) return; tw = level(gb, g, t, b); rp = *to; SetAfPt(&rp, NULL, 0); SetFont(&rp, t->font); SetSoftStyle(&rp, t->style, 0xff); SetDrMd(&rp, JAM1); n = t_len(b);
    if (t->u.s.just == GTJ_RIGHT) x += t->u.s.w - tw; else if (t->u.s.just == GTJ_CENTER) x += (t->u.s.w - tw) / 2; { int l = g->LeftEdge + t->u.s.x, r = l + t->u.s.w - 1, bg = t->vi->pens[BACKGROUNDPEN]; if (clean) t_box(gb, &rp, l, y, x - 1, y + t->font->tf_YSize - 1, bg); if (clean) t_box(gb, &rp, x + tw, y, r, y + t->font->tf_YSize - 1, bg); SetBPen(&rp, bg); } SetAPen(&rp, t->vi->pens[TEXTPEN]); SetDrMd(&rp, JAM2); Move(&rp, x, y + t->font->tf_Baseline); Text(&rp, b, n);
}
/* everything that intuition does not draw */
void t_drawall(G, struct Window *w, struct Requester *r)
{
    Gad *g = (Gad *)(r ? r->ReqGadget : w->FirstGadget); struct RastPort *rp = port(w, r); for (; g; g = g->NextGadget) if (OURS(g)) { struct part *p = PART(gb, g); struct gt *t = (struct gt *)p; if (p->part == MAIN) switch (p->kind) { case TEXT_KIND: case NUMBER_KIND: t_text(gb, g, t, rp, FALSE); break; case SLIDER_KIND: t_level(gb, g, t, rp, FALSE); break; case LISTVIEW_KIND: t_rows(gb, t, rp, 0, t->u.l.lines); } }
}
void t_RefreshWindow(register struct Window *w R(a0), register struct Requester *r R(a1), BASE) { if (w) t_drawall(gb, w, r); }

/* ---- knobs ---- */
static UWORD part16(ULONG a, ULONG of) { if (a >= of) return 0xffff; while (of > 0xffff) a >>= 1, of >>= 1; return (a * 0xffff) / of; }
static LONG hidden(struct gt *t) { LONG n = t->p.kind == LISTVIEW_KIND ? t->u.l.total - t->u.l.lines : (LONG)t->u.c.total - t->u.c.visible; return n > 0 ? n : 0; }
void t_prop(G, struct gt *t, struct Window *w, struct Requester *r)
{
    struct PropInfo *p = t->prop->SpecialInfo; ULONG body = 0xffff, pot = 0; LONG h; if (t->p.kind == SLIDER_KIND) { LONG n = t->u.s.max - t->u.s.min; if (n > 0) { body = 0xffff / (n + 1); pot = part16(t->vert ? t->u.s.max - t->u.s.level : t->u.s.level - t->u.s.min, n); } }
    else if ((h = hidden(t))) { LONG top = t->p.kind == LISTVIEW_KIND ? t->u.l.top : t->u.c.top, total = t->p.kind == LISTVIEW_KIND ? t->u.l.total : t->u.c.total; body = total - h > 0 ? part16(total - h - 1, total - 1) : 0; pot = part16(top, h); }
    if (w) { UWORD hp = p->HorizPot, vp = p->VertPot, hb = p->HorizBody, vb = p->VertBody; if (t->vert) { if (vp == pot && vb == body) return; vp = pot; vb = body; } else { if (hp == pot && hb == body) return; hp = pot; hb = body; } NewModifyProp((struct Gadget *)t->prop, w, r, p->Flags, hp, vp, hb, vb, 1); } else if (t->vert) p->VertPot = pot, p->VertBody = body; else p->HorizPot = pot, p->HorizBody = body;
}
/* the value that the knob is at */
LONG t_fromprop(G, struct gt *t)
{
    struct PropInfo *p = t->prop->SpecialInfo; ULONG pot = t->vert ? p->VertPot : p->HorizPot, n = t->p.kind == SLIDER_KIND ? t->u.s.max - t->u.s.min : hidden(t), v, hi; hi = n >> 16; if (hi) v = (n >> 8) * pot / 0xff; else { v = n * pot; v = v + 0x7fff < v ? 0xffffffff : v + 0x7fff; v /= 0xffff; } if (t->p.kind != SLIDER_KIND) return v; return t->vert ? t->u.s.max - v : t->u.s.min + v;
}

/* ---- attributes ---- */
static BOOL enable(G, struct gt *t, struct Window *w, struct Requester *r, BOOL off)
{
    Gad *a[4], *g; int i, n = 0; BOOL change = FALSE; if (t->p.kind == MX_KIND) { for (g = t->first; g != t->p.main; g = g->NextGadget) if (!(g->Flags & GFLG_DISABLED) != !off) { g->Flags ^= GFLG_DISABLED; t_redraw(gb, g, w, r); } return FALSE; }
    if (t->p.kind == SLIDER_KIND || t->p.kind == SCROLLER_KIND) { a[n++] = t->prop; if (t->less) a[n++] = t->less, a[n++] = t->more; } else a[n++] = t->p.kind == LISTVIEW_KIND ? t->rows : t->p.main;
    for (i = 0; i < n; i++) if (!(a[i]->Flags & GFLG_DISABLED) != !off) { a[i]->Flags ^= GFLG_DISABLED; change = TRUE; if (t->p.kind != LISTVIEW_KIND) t_redraw(gb, a[i], w, r); } return change && t->p.kind == LISTVIEW_KIND;
}
void t_mx(G, struct gt *t, struct Window *w, struct Requester *r, LONG n)
{
    Gad *g, *old = NULL, *now = NULL; if (n < 0 || n >= t->u.y.count || n == t->u.y.active) return; for (g = t->first; g != t->p.main; g = g->NextGadget) { if (((struct part *)(g + 1))->n == n) now = g; else if (g->Flags & GFLG_SELECTED) old = g; } t->u.y.active = n; if (old) { old->Flags &= ~GFLG_SELECTED; t_redraw(gb, old, w, r); } if (now) { now->Flags |= GFLG_SELECTED; t_redraw(gb, now, w, r); }
}
static void string(G, struct gt *t, const char *s) { int i, m = t->u.g.si.MaxChars - 1; UBYTE *b = t->u.g.si.Buffer; for (i = 0; s && s[i] && i < m; i++) b[i] = s[i]; b[i] = 0; t->u.g.si.BufferPos = t->u.g.si.DispPos = 0; }

void t_SetGadgetAttrsA(register struct Gadget *gg R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), register const struct TagItem *l R(a3), BASE)
{
    Gad *g = (Gad *)gg; struct gt *t; LONG v, off = 0; BOOL ch = FALSE, dis; if (!g || !OURS(g)) return; g = PART(gb, g)->main; t = (struct gt *)PART(gb, g); dis = t_tag(gb, GA_Disabled, l, &off);
    switch (t->p.kind) {
    case BUTTON_KIND: if (dis) enable(gb, t, w, r, off); break;
    case CHECKBOX_KIND: if (t_tag(gb, GTCB_Checked, l, &v) && !(g->Flags & GFLG_SELECTED) != !v) { g->Flags ^= GFLG_SELECTED; ch = TRUE; } if (dis && !(g->Flags & GFLG_DISABLED) != !off) { g->Flags ^= GFLG_DISABLED; ch = TRUE; } if (ch) t_redraw(gb, g, w, r); break;
    case TEXT_KIND: if (t_tag(gb, GTTX_Text, l, &v)) { t->u.t.text = t->u.t.own && !w && !t->u.t.text ? t->u.t.own : (char *)v; ch = TRUE; }     /* fall through */
    case NUMBER_KIND: if (t->p.kind == NUMBER_KIND) { if (t_tag(gb, GTNM_Number, l, &v)) t->u.t.num = v, ch = TRUE; if (t_tag(gb, GTNM_Format, l, &v)) t->u.t.fmt = (char *)v, ch = TRUE; }
        if (t_tag(gb, GTTX_FrontPen, l, &v)) t->u.t.fpen = v, ch = TRUE; if (t_tag(gb, GTTX_BackPen, l, &v)) t->u.t.bpen = v, t->u.t.jam2 = ch = TRUE; if (t_tag(gb, GTTX_Justification, l, &v)) t->u.t.just = v, ch = TRUE; if (ch && w) t_text(gb, g, t, port(w, r), TRUE); break;
    case STRING_KIND: case INTEGER_KIND: if (t->p.kind == STRING_KIND ? t_tag(gb, GTST_String, l, &v) : t_tag(gb, GTIN_Number, l, &v)) { char b[14]; ch = TRUE; if (t->p.kind == INTEGER_KIND) { t->u.g.si.LongInt = v; t_fmt(gb, b, 14, "%ld", &v); v = (LONG)b; } string(gb, t, (char *)v); }
        if (dis && !(g->Flags & GFLG_DISABLED) != !off) { g->Flags ^= GFLG_DISABLED; ch = TRUE; } if (ch) t_redraw(gb, g, w, r); break;
    case CYCLE_KIND: if (t_tag(gb, GTCY_Labels, l, &v) && v) { int n = 0; t->u.y.labels = (const char **)v; while (t->u.y.labels[n]) n++; t->u.y.count = n; if (t->u.y.active >= n) t->u.y.active = n ? n - 1 : 0; ch = TRUE; } if (t_tag(gb, GTCY_Active, l, &v)) { if (v >= t->u.y.count) v = t->u.y.count - 1; if (v < 0) v = 0; if (v != t->u.y.active) t->u.y.active = v, ch = TRUE; }
        if (dis && !(g->Flags & GFLG_DISABLED) != !off) { g->Flags ^= GFLG_DISABLED; ch = TRUE; } if (ch) t_redraw(gb, g, w, r); break;
    case MX_KIND: if (t_tag(gb, GTMX_Active, l, &v)) t_mx(gb, t, w, r, v); else if (!w && t->u.y.active < 0) t_mx(gb, t, NULL, NULL, 0); if (dis) enable(gb, t, w, r, off); break;
    case SLIDER_KIND: { WORD old = t->u.s.level; LONG x = old; if (t_tag(gb, GTSL_Min, l, &v)) t->u.s.min = v, ch = TRUE; if (t_tag(gb, GTSL_Max, l, &v)) t->u.s.max = v, ch = TRUE; if (t_tag(gb, GTSL_Level, l, &v)) x = v, ch = TRUE; if (x > t->u.s.max) x = t->u.s.max; if (x < t->u.s.min) x = t->u.s.min; t->u.s.level = x; if (ch || !w) t_prop(gb, t, w, r); if (w && x != old) t_level(gb, g, t, port(w, r), TRUE); if (dis) enable(gb, t, w, r, off); break; }
    case SCROLLER_KIND: if (t_tag(gb, GTSC_Total, l, &v)) t->u.c.total = v, ch = TRUE; if (t_tag(gb, GTSC_Visible, l, &v)) t->u.c.visible = v, ch = TRUE; if (t_tag(gb, GTSC_Top, l, &v)) t->u.c.top = v, ch = TRUE; if (ch || !w) t_prop(gb, t, w, r); if (dis) enable(gb, t, w, r, off); break;
    case LISTVIEW_KIND: { LONG top = t->u.l.top, max; BOOL all = FALSE; if (t_tag(gb, GTLV_Labels, l, &v)) { if (v == -1) t->u.l.list = (struct List *)-1; else { t->u.l.list = (struct List *)v; t->u.l.total = t_count(t); all = TRUE; if (t->u.l.sel >= t->u.l.total) t->u.l.sel = -1; } }
        if (t_tag(gb, GTLV_Top, l, &v)) top = v; if (t_tag(gb, GTLV_MakeVisible, l, &v)) { if (v < top) top = v; else if (v >= top + t->u.l.lines) top = v - t->u.l.lines + 1; } if (t->u.l.list != (struct List *)-1) { max = t->u.l.total - t->u.l.lines; if (top > max) top = max; if (top < 0) top = 0; }
        if (dis && enable(gb, t, w, r, off)) all = TRUE; if (all) t->u.l.top = top; if (t->u.l.show && t_tag(gb, GTLV_Selected, l, &v)) { if (all) t->u.l.sel = v; t_choose(gb, t, all ? NULL : w, r, v); if (all && t->u.l.str && w) t_redraw(gb, (Gad *)t->u.l.str, w, r); } if (!all) t_scroll(gb, t, w, r, top); t_prop(gb, t, w, r); if (all && w) t_rows(gb, t, port(w, r), 0, t->u.l.lines); break; }
    case PALETTE_KIND: { BOOL all = FALSE; UBYTE old = t->u.p.color; if (t_tag(gb, GTPA_Color, l, &v)) t->u.p.color = v; if (t_tag(gb, GTPA_ColorOffset, l, &v)) t->u.p.off = v, all = TRUE; if (t_tag(gb, GTPA_ColorTable, l, &v)) t->u.p.table = (UBYTE *)v, all = TRUE; if (dis && !(g->Flags & GFLG_DISABLED) != !off) { g->Flags ^= GFLG_DISABLED; all = TRUE; } if (all || t->u.p.color != old) t_redraw(gb, g, w, r); }
    }
}

LONG t_GetGadgetAttrsA(register struct Gadget *gg R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), register const struct TagItem *l R(a3), BASE)
{
    Gad *g = (Gad *)gg; struct gt *t; LONG n = 0, dis; struct TagItem *i, *next = (struct TagItem *)l; if (!g || !OURS(g)) return 0; g = PART(gb, g)->main; t = (struct gt *)PART(gb, g); dis = (((t->p.kind == MX_KIND ? t->first : t->p.kind == LISTVIEW_KIND ? t->rows : t->prop ? t->prop : g)->Flags & GFLG_DISABLED) != 0);
    while ((i = NextTagItem(&next))) {
        LONG v, tag = i->ti_Tag; BOOL ok = TRUE; if (tag == GA_Disabled && t->p.kind != TEXT_KIND && t->p.kind != NUMBER_KIND && t->p.kind != GENERIC_KIND && t->p.kind != 255) v = dis;
        else switch (t->p.kind) {
        case CHECKBOX_KIND: ok = tag == GTCB_Checked; v = (g->Flags & GFLG_SELECTED) != 0; break;
        case TEXT_KIND: ok = tag == GTTX_Text; v = (LONG)t->u.t.text; break; case NUMBER_KIND: ok = tag == GTNM_Number; v = t->u.t.num; break;
        case STRING_KIND: ok = tag == GTST_String; v = (LONG)t->u.g.si.Buffer; break; case INTEGER_KIND: ok = tag == GTIN_Number; v = t->u.g.si.LongInt; break;
        case CYCLE_KIND: ok = tag == GTCY_Active || tag == GTCY_Labels; v = tag == GTCY_Active ? t->u.y.active : (LONG)t->u.y.labels; break; case MX_KIND: ok = tag == GTMX_Active; v = t->u.y.active; break;
        case SLIDER_KIND: ok = tag == GTSL_Min || tag == GTSL_Max || tag == GTSL_Level; v = tag == GTSL_Min ? t->u.s.min : tag == GTSL_Max ? t->u.s.max : t->u.s.level; break;
        case SCROLLER_KIND: ok = tag == GTSC_Top || tag == GTSC_Total || tag == GTSC_Visible; v = tag == GTSC_Top ? t->u.c.top : tag == GTSC_Total ? t->u.c.total : t->u.c.visible; break;
        case LISTVIEW_KIND: ok = tag == GTLV_Top || tag == GTLV_Labels || tag == GTLV_Selected; v = tag == GTLV_Top ? t->u.l.top : tag == GTLV_Labels ? (LONG)t->u.l.list : t->u.l.sel; break;
        case PALETTE_KIND: ok = tag == GTPA_Color || tag == GTPA_ColorOffset || tag == GTPA_ColorTable; v = tag == GTPA_Color ? t->u.p.color : tag == GTPA_ColorOffset ? t->u.p.off : (LONG)t->u.p.table; break;
        default: ok = FALSE; }
        if (ok) { *(LONG *)i->ti_Data = v; n++; }
    } return n;
}
