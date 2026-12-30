/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: the system's requesters: a window with a text and a row of buttons, as large as they need.
 * The measures are 3.1's: programs and people's settings (fonts above all) lead to windows of the same size */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "gadget.h"
#include "input.h"

struct sysr { struct Image *image[3]; struct Gadget last, *first; ULONG size; struct IntuiText text[0]; };        /* the ground, the frame, the texts. Hangs at UserData */
static LONG len(const UBYTE *s) { const UBYTE *e = s; while (*e) e++; return e - s; }

struct ext2 { LONG l, t, r, b, x, y; };         /* the box round a chain of texts; the first left and top edge that they name */
/* An empty line takes the letters' height above the base line, once upwards and once downwards from its place. That is odd, but it decides how high 3.1's requesters are */
static void extent(struct IntBase *ib, struct TextFont *f, const struct IntuiText *t, struct ext2 *e)
{
    struct RastPort rp; e->l = e->t = e->x = e->y = 0x7fff; e->r = e->b = -0x7fff;
    for (; t; t = t->NextText) {
        struct TextFont *o = t->ITextFont ? OpenFont(t->ITextFont) : NULL; LONG n = t->IText ? len(t->IText) : 0, x = t->LeftEdge, y = t->TopEdge, u, d, w; InitRastPort(&rp); SetFont(&rp, o ? o : f); if (o) SetSoftStyle(&rp, t->ITextFont->ta_Style, 0xff);
        w = n ? TextLength(&rp, t->IText, n) : 0; u = n ? 0 : rp.TxBaseline; d = n ? rp.TxHeight : rp.TxBaseline; if (o) CloseFont(o); if (x < e->x) e->x = x; if (y < e->y) e->y = y; if (x < e->l) e->l = x; if (x + w > e->r) e->r = x + w; if (y - u < e->t) e->t = y - u; if (y + d > e->b) e->b = y + d;
    }
}
static void drop(struct IntBase *ib, struct sysr *q) { struct Gadget *g, *n; WORD i; for (g = q->first; g && g != &q->last; g = n) { APTR im = g->GadgetRender; n = g->NextGadget; i_DisposeObject(g, ib); if (im) i_DisposeObject(im, ib); } for (i = 0; i < 3; i++) if (q->image[i]) i_DisposeObject(q->image[i], ib); FreeMem(q, q->size); }
static struct Image *image(struct IntBase *ib, const char *cls, WORD x, WORD y, WORD w, WORD h, ULONG tag, ULONG v, ULONG tag2, ULONG v2, ULONG fg, ULONG bg, ULONG mode)
{
    struct TagItem t[10]; t[0].ti_Tag = IA_Left; t[0].ti_Data = x; t[1].ti_Tag = IA_Top; t[1].ti_Data = y; t[2].ti_Tag = IA_Width; t[2].ti_Data = w; t[3].ti_Tag = IA_Height; t[3].ti_Data = h; t[4].ti_Tag = tag; t[4].ti_Data = v; t[5].ti_Tag = tag2; t[5].ti_Data = v2; t[6].ti_Tag = IA_FGPen; t[6].ti_Data = fg; t[7].ti_Tag = IA_BGPen; t[7].ti_Data = bg; t[8].ti_Tag = IA_Mode; t[8].ti_Data = mode; t[9].ti_Tag = TAG_DONE; return i_NewObjectA(NULL, (char *)cls, t, ib);
}
/* q: allocated, and its to drop; body and labels lie in it or are the caller's; then there is room in it for a copy of the labels. labels[n]: from left to right */
/* the distances go by the size of the screen's pixels, whatever the mode is called (tests/reqsize.py): m the margin, gap between the buttons, more around the text, v up and down */
static struct Window *open(struct IntBase *ib, struct sysr *q, struct Window *ref, struct Screen *s, const char *title, struct IntuiText *body, struct IntuiText **labels, LONG n, ULONG idcmp, BOOL copy)
{
    static const UWORD grey[] = { 0x5555, 0xaaaa }; const UWORD *pen = SCR(s)->di.dri_Pens; struct TextFont *f = SCR(s)->di.dri_Font; UWORD rx = SCR(s)->di.dri_Resolution.X, ry = SCR(s)->di.dri_Resolution.Y; LONG wide, m = 4 + (rx ? (UWORD)(88 / rx) : 4), gap = rx ? (UWORD)(264 / rx) : 12, more = 2 * (2 + (rx ? (UWORD)(440 / rx) : 20)), v = ry ? (UWORD)(100 / ry) : 4, k = (f->tf_YSize + 3) / 4, sum = gap * (n - 1), F, H, W, i, y, h, tall = 0, at, top = s->WBorTop + f->tf_YSize + 1; struct ext2 e, c; struct Gadget **link = &q->first; struct RastPort rp; struct Window *w;
    LONG L = s->WBorLeft, B = s->WBorBottom, R = s->WBorRight, full; if (copy) { struct IntuiText *to = q->text, *t; for (i = 0; i < n; i++) { t = labels[i]; labels[i] = to; for (; t; t = t->NextText, to++) { *to = *t; if (!to->ITextFont) to->ITextFont = s->Font; if (t->NextText) to->NextText = to + 1; } } }      /* a label without a font has the screen's */
    for (i = 0; i < n; i++) { extent(ib, f, labels[i], &c); if (labels[i]->IText && *labels[i]->IText || labels[i]->NextText) sum += c.r - c.l; sum += 24; }
    if (body) extent(ib, f, body, &e); else e.l = e.t = e.r = e.b = e.x = e.y = 0; F = e.r - e.l + 2 * e.x + more; H = e.b - e.t + 2 * e.y + 4; if (F < sum) F = sum;
    if (title) { InitRastPort(&rp); SetFont(&rp, f); i = TextLength(&rp, (STRPTR)title, len((const UBYTE *)title)) + (s->Flags & SCREENHIRES ? 24 : 18); if (i > s->Width - 2 * m) i = s->Width - 2 * m; if (F < i) F = i; } W = F + 2 * m; y = top + 2 * v + H - 1;
    for (at = 0, i = 0; i < n; i++) {
        struct Image *im; struct TagItem t[10]; LONG bw; extent(ib, f, labels[i], &c); if (labels[i]->IText && *labels[i]->IText || labels[i]->NextText) { bw = c.r - c.l + 24; h = c.b - c.t + 4 + k; } else { bw = 24; h = 4 + k; } if (h > tall) tall = h;
        if (!(im = image(ib, FRAMEICLASS, 0, 0, bw, h, IA_FrameType, FRAME_DEFAULT, TAG_IGNORE, 0, 0, 0, 0))) return NULL;
        t[0].ti_Tag = GA_Left; t[0].ti_Data = m + (n > 1 ? at + i * (F - sum) / (n - 1) : (F - bw) / 2); t[1].ti_Tag = GA_Top; t[1].ti_Data = y; t[2].ti_Tag = GA_Width; t[2].ti_Data = bw; t[3].ti_Tag = GA_Height; t[3].ti_Data = h; t[4].ti_Tag = GA_Image; t[4].ti_Data = (ULONG)im; t[5].ti_Tag = GA_IntuiText; t[5].ti_Data = (ULONG)labels[i]; t[6].ti_Tag = GA_ID; t[6].ti_Data = i == n - 1 ? 0 : i + 1; t[7].ti_Tag = GA_RelVerify; t[7].ti_Data = TRUE; t[8].ti_Tag = GA_DrawInfo; t[8].ti_Data = (ULONG)&SCR(s)->di; t[9].ti_Tag = TAG_DONE;
        if (!(*link = i_NewObjectA(NULL, FRBUTTONCLASS, t, ib))) { i_DisposeObject(im, ib); return NULL; } t[2].ti_Tag = GA_Width; t[4].ti_Tag = TAG_DONE; i_SetAttrsA(*link, t + 2, ib); link = &(*link)->NextGadget; at += bw + gap;
    }
    full = y + tall + v + B; wide = W; if (W > s->Width) W = s->Width; if (full > s->Height) { struct Gadget *g; full = s->Height; for (g = q->first; g; g = g->NextGadget) g->TopEdge = full - B - g->Height; }
    q->image[0] = image(ib, FILLRECTCLASS, L, top, wide - L - R, full - top - B, IA_APattern, (ULONG)grey, IA_APatSize, 1, pen[SHINEPEN], 0, JAM2); q->image[1] = image(ib, FRAMEICLASS, m, top + v, F, H, IA_Recessed, TRUE, TAG_IGNORE, 0, 0, 0, 0);
    q->image[2] = image(ib, ITEXTICLASS, m + (F - (e.r - e.l)) / 2 - e.l, top + v + (H - (e.b - e.t)) / 2 - e.y, e.r - e.l + 2 * e.x, H - 4, IA_Data, (ULONG)body, TAG_IGNORE, 0, pen[TEXTPEN], 0, JAM1); if (!q->image[0] || !q->image[1] || !q->image[2]) return NULL; q->image[0]->NextImage = q->image[1]; q->image[1]->NextImage = q->image[2];
    q->last.Flags = GFLG_GADGIMAGE | GFLG_GADGHNONE; q->last.GadgetRender = q->image[0]; *link = &q->last;
    { struct TagItem t[10]; t[0].ti_Tag = WA_PubScreen; t[0].ti_Data = (ULONG)s; t[1].ti_Tag = WA_Left; t[1].ti_Data = 0; t[2].ti_Tag = WA_Top; t[2].ti_Data = 0; t[3].ti_Tag = WA_Width; t[3].ti_Data = W; t[4].ti_Tag = WA_Height; t[4].ti_Data = full; t[5].ti_Tag = WA_Title; t[5].ti_Data = (ULONG)title; t[6].ti_Tag = WA_Gadgets; t[6].ti_Data = (ULONG)q->first; t[7].ti_Tag = WA_IDCMP; t[7].ti_Data = idcmp | IDCMP_GADGETUP | IDCMP_VANILLAKEY; t[8].ti_Tag = WA_Flags; t[8].ti_Data = WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_SIMPLE_REFRESH | WFLG_ACTIVATE | WFLG_RMBTRAP | WFLG_NOCAREREFRESH; t[9].ti_Tag = TAG_DONE;
      if (s != ib->pub.FirstScreen) i_ScreenDepth(SCR(s), SDEPTH_TOFRONT, NULL, ib); if ((w = i_OpenWindowTagList(NULL, t, ib))) w->UserData = (APTR)q; } return w;
}
static struct sysr *room(struct IntBase *ib, LONG more) { struct sysr *q = AllocMem(sizeof(*q) + more, MEMF_PUBLIC | MEMF_CLEAR); if (q) q->size = sizeof(*q) + more; return q; }
/* the window that it is for says which screen, and which title if there is no other */
static struct Window *finish(struct IntBase *ib, struct sysr *q, struct Window *ref, const char *title, struct IntuiText *body, struct IntuiText **labels, LONG n, ULONG idcmp, BOOL copy)
{
    struct Screen *s = ref ? ref->WScreen : i_LockPubScreen(NULL, ib); struct Window *w = NULL; if (!title) title = ref ? (const char *)ref->Title : "System Request"; if (s) w = open(ib, q, ref, s, title, body, labels, n, idcmp, copy); if (s && !ref) i_UnlockPubScreen(NULL, SCR(s), ib); if (!w) drop(ib, q); return w;
}

/* ---- texts with arguments ---- */
static const UWORD count[] = { 0x5293, 0x4e75 }, store[] = { 0x16c0, 0x4e75 };         /* addq.l #1,(a3); move.b d0,(a3)+ */
static LONG pieces(const UBYTE *s, UBYTE at) { LONG n = 1; for (; *s; s++) if (*s == at) n++; return n; }
/* cuts the text up; the lines go below each other */
static void cut(struct IntuiText *t, UBYTE *s, UBYTE at, struct TextFont *f, struct TextAttr *a, LONG pitch, BOOL chain)
{
    LONG y = chain ? 6 : 0; for (;;) { UBYTE *e = s; BOOL more; while (*e && *e != at) e++; more = *e != 0; *e = 0; t->FrontPen = 1; t->DrawMode = JAM1; t->LeftEdge = chain ? 3 : 0; t->TopEdge = y; t->ITextFont = a; t->IText = s; y += (e > s ? f->tf_YSize : f->tf_Baseline) + pitch; if (!more) return; if (chain) t->NextText = t + 1; t++; s = e + 1; }
}
struct Window *i_BuildEasyRequestArgs(register struct Window *ref R(a0), register struct EasyStruct *es R(a1), register ULONG idcmp R(d0), register APTR args R(a3), IB)
{
    const char *text = es->es_TextFormat ? (const char *)es->es_TextFormat : "", *gad = es->es_GadgetFormat ? (const char *)es->es_GadgetFormat : ""; LONG a = 0, b = 0, lines, n, i; APTR rest; UBYTE *s, *g; struct sysr *q; struct Screen *scr; struct Window *w = NULL; struct IntuiText **l;
    if (!(scr = ref ? ref->WScreen : i_LockPubScreen(NULL, ib))) return NULL; rest = (APTR)RawDoFmt((STRPTR)text, args, (void (*)())count, &a); RawDoFmt((STRPTR)gad, rest, (void (*)())count, &b);
    if ((s = AllocMem(a + b, MEMF_PUBLIC))) {
        g = s + a; rest = (APTR)RawDoFmt((STRPTR)text, args, (void (*)())store, s); RawDoFmt((STRPTR)gad, rest, (void (*)())store, g); lines = pieces(s, '\n'); n = pieces(g, '|');
        if ((q = room(ib, (lines + n) * sizeof(struct IntuiText) + n * sizeof(APTR) + a + b))) { struct IntuiText *t = q->text; struct TextFont *f = SCR(scr)->di.dri_Font; l = (struct IntuiText **)(t + lines + n); CopyMem(s, l + n, a + b); g = (UBYTE *)(l + n) + a; cut(t, (UBYTE *)(l + n), '\n', f, scr->Font, (f->tf_YSize + 3) / 4 - 1, TRUE); cut(t + lines, g, '|', f, scr->Font, 0, FALSE); for (i = 0; i < n; i++) l[i] = t + lines + i; w = finish(ib, q, ref, (const char *)es->es_Title, t, l, n, idcmp, FALSE); }
        FreeMem(s, a + b);
    } if (!ref) i_UnlockPubScreen(NULL, SCR(scr), ib); return w;
}
struct Window *i_BuildSysRequest(register struct Window *ref R(a0), register struct IntuiText *body R(a1), register struct IntuiText *pos R(a2), register struct IntuiText *neg R(a3), register ULONG flags R(d0), register WORD W R(d1), register WORD H R(d2), IB)
{
    struct IntuiText *l[2], *t; LONG n = 0, k = 0; struct sysr *q; for (t = pos; t; t = t->NextText) k++; for (t = neg; t; t = t->NextText) k++; if (pos) l[n++] = pos; if (neg) l[n++] = neg; if (!n || !(q = room(ib, k * sizeof(*t)))) return NULL; return finish(ib, q, ref, NULL, body, l, n, flags, TRUE);
}
void i_FreeSysRequest(register struct Window *w R(a0), IB) { struct sysr *q; if ((ULONG)w < 2) return; q = (struct sysr *)w->UserData; i_CloseWindow(w, ib); drop(ib, q); }

/* ---- answers ---- */
LONG i_SysReqHandler(register struct Window *w R(a0), register ULONG *got R(a1), register LONG wait R(d0), IB)
{
    struct IntuiMessage *m; LONG v = -2; if ((ULONG)w < 2) return (LONG)w;
    do {
        while (v == -2 && (m = (struct IntuiMessage *)GetMsg(w->UserPort))) {
            ULONG c = m->Class; UBYTE k = m->Code | 32, yes = ib->set.ctl.key[2] | 32, no = ib->set.ctl.key[3] | 32; if (c == IDCMP_GADGETUP) v = ((struct Gadget *)m->IAddress)->GadgetID; else if (c == IDCMP_VANILLAKEY && m->Qualifier & IEQUALIFIER_LCOMMAND && (k == yes || k == no)) v = k == yes; else if (got && c != IDCMP_VANILLAKEY) { *got = c; v = -1; } ReplyMsg(&m->ExecMessage);
        } if (v == -2 && (WORD)wait) WaitPort(w->UserPort);
    } while (v == -2 && (WORD)wait); return v;
}
LONG i_EasyRequestArgs(register struct Window *ref R(a0), register struct EasyStruct *es R(a1), register ULONG *idcmp R(a2), register APTR args R(a3), IB)
{
    struct Window *w = i_BuildEasyRequestArgs(ref, es, idcmp ? *idcmp : 0, args, ib); LONG v; while ((v = i_SysReqHandler(w, idcmp, TRUE, ib)) == -2); i_FreeSysRequest(w, ib); return v;
}
LONG i_AutoRequest(register struct Window *ref R(a0), register struct IntuiText *body R(a1), register struct IntuiText *pos R(a2), register struct IntuiText *neg R(a3), register ULONG pf R(d0), register ULONG nf R(d1), register WORD W R(d2), register WORD H R(d3), IB)
{
    struct Window *w = i_BuildSysRequest(ref, body, pos, neg, pf | nf, W, H, ib); LONG v; ULONG c = 0; do { v = i_SysReqHandler(w, &c, TRUE, ib); if (v == -1) v = c & pf ? 1 : c & nf ? 0 : -1; } while (v < 0); i_FreeSysRequest(w, ib); return v != 0;
}
