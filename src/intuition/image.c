/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: images, borders and texts, with imageclass, frameiclass, fillrectclass and itexticlass */
#include "intuition.h"
#define OBJ(im) ((im)->Depth == CUSTOMIMAGEDEPTH)
typedef struct { WORD x, y; } XY;

static void box(struct IntBase *ib, struct RastPort *rp, WORD x, WORD y, WORD x2, WORD y2, UBYTE pen) { if (x2 < x || y2 < y) return; SetAPen(rp, pen); RectFill(rp, x, y, x2, y2); }

/* What the calls draw with: a copy of the caller's RastPort, so that it stays as it was. The caller's mask does not count, as in 3.1 */
#define COPY(r, rp) (r = *(rp), r.Mask = 0xff)

/* a classic image: the planes that PlanePick names come from the data, the others are all PlaneOnOff's bit */
void classic(struct IntBase *ib, struct RastPort *rp, const struct Image *im, WORD x, WORD y)
{
    struct BitMap b; const UBYTE *p = (UBYTE *)im->ImageData; WORD bpr = (im->Width + 15) >> 4 << 1; int i; LONG size = (LONG)bpr * im->Height;
    if (im->Width <= 0 || im->Height <= 0) return;
    b.BytesPerRow = bpr; b.Rows = im->Height; b.Flags = 0; b.Depth = rp->BitMap->Depth < 8 ? rp->BitMap->Depth : 8; b.pad = 0;       /* the depth of the target, as in 3.1: NewIcons looks at it */
    for (i = 0; i < 8; i++) if (im->PlanePick & 1 << i && p) { b.Planes[i] = (PLANEPTR)p; p += size; } else b.Planes[i] = im->PlaneOnOff & 1 << i ? (PLANEPTR)-1 : NULL;
    BltBitMapRastPort(&b, 0, 0, rp, x + im->LeftEdge, y + im->TopEdge, im->Width, im->Height, 0xc0);
}
void i_DrawImageState(register struct RastPort *rp R(a0), register struct Image *im R(a1), register WORD x R(d0), register WORD y R(d1), register ULONG state R(d2), register struct DrawInfo *di R(a2), IB)
{
    struct RastPort r; struct impDraw m;
    for (; im; im = im->NextImage) {
        COPY(r, rp); if (!OBJ(im)) { classic(ib, &r, im, x, y); continue; }
        m.MethodID = IM_DRAW; m.imp_RPort = &r; m.imp_Offset.X = x; m.imp_Offset.Y = y; m.imp_State = state; m.imp_DrInfo = di; send(im, &m);
    }
}
void i_DrawImage(register struct RastPort *rp R(a0), register struct Image *im R(a1), register WORD x R(d0), register WORD y R(d1), IB) { i_DrawImageState(rp, im, x, y, IDS_NORMAL, NULL, ib); }
void i_EraseImage(register struct RastPort *rp R(a0), register struct Image *im R(a1), register WORD x R(d0), register WORD y R(d1), IB)
{
    struct impErase m; struct RastPort r; WORD l, t;
    for (; im; im = im->NextImage) {
        COPY(r, rp); if (OBJ(im)) { m.MethodID = IM_ERASE; m.imp_RPort = &r; m.imp_Offset.X = x; m.imp_Offset.Y = y; send(im, &m); continue; }
        l = x + im->LeftEdge; t = y + im->TopEdge; if (im->Width > 0 && im->Height > 0) EraseRect(&r, l, t, l + im->Width - 1, t + im->Height - 1);
    }
}
static BOOL within(const struct Image *im, WORD x, WORD y, WORD w, WORD h) { x -= im->LeftEdge; y -= im->TopEdge; return x >= 0 && y >= 0 && x < w && y < h; }
LONG i_PointInImage(register ULONG at R(d0), register struct Image *im R(a0), IB)
{
    ULONG m[2]; if (!im) return TRUE; if (OBJ(im)) { m[0] = IM_HITTEST; m[1] = at; return send(im, m) != 0; } return within(im, at >> 16, at, im->Width, im->Height);
}

void i_DrawBorder(register struct RastPort *rp R(a0), register struct Border *b R(a1), register WORD x R(d0), register WORD y R(d1), IB)
{
    struct RastPort r; WORD *p, n, l, t; COPY(r, rp);
    for (; b; b = b->NextBorder) {
        l = x + b->LeftEdge; t = y + b->TopEdge; SetAPen(&r, b->FrontPen); SetBPen(&r, b->BackPen); SetDrMd(&r, b->DrawMode); if (b->Count <= 0) continue;
        p = b->XY; Move(&r, l + p[0], t + p[1]); for (n = b->Count - 1; n > 0; n--) { p += 2; Draw(&r, l + p[0], t + p[1]); }
    }
}

/* the text's font in a RastPort; what comes back has to be closed */
static struct TextFont *font(struct IntBase *ib, struct RastPort *r, const struct TextAttr *a)
{
    struct TextFont *f; if (!a || !(f = OpenFont((struct TextAttr *)a))) return NULL; SetFont(r, f); SetSoftStyle(r, a->ta_Style, 0xff); return f;
}
static LONG len(CONST_STRPTR s) { CONST_STRPTR e = s; while (*e) e++; return e - s; }
void i_texts(struct IntBase *ib, struct RastPort *rp, const struct IntuiText *t, WORD x, WORD y, LONG pen)
{
    struct RastPort r; struct TextFont *f;
    for (; t; t = t->NextText) {
        COPY(r, rp); f = font(ib, &r, t->ITextFont); SetAPen(&r, pen < 0 ? t->FrontPen : pen); SetBPen(&r, t->BackPen); SetDrMd(&r, pen < 0 ? t->DrawMode : JAM1);
        Move(&r, x + t->LeftEdge, y + t->TopEdge + r.TxBaseline); if (t->IText) Text(&r, t->IText, len(t->IText)); if (f) CloseFont(f);
        if (pen < 0) { rp->cp_x = r.cp_x; rp->cp_y = r.cp_y; }
    }
}
void i_PrintIText(register struct RastPort *rp R(a0), register struct IntuiText *t R(a1), register WORD x R(d0), register WORD y R(d1), IB) { i_texts(ib, rp, t, x, y, -1); }
LONG i_IntuiTextLength(register struct IntuiText *t R(a0), IB)
{
    struct RastPort r; struct TextFont *f; LONG n; if (!t || !t->IText) return 0; InitRastPort(&r); f = font(ib, &r, t->ITextFont); n = TextLength(&r, t->IText, len(t->IText)); if (f) CloseFont(f); return n;
}

static void imageset(struct IntBase *ib, struct Image *im, const struct TagItem *l)
{
    struct TagItem *s = (struct TagItem *)l, *t;
    while ((t = NextTagItem(&s))) switch (t->ti_Tag) {
    case IA_Left: im->LeftEdge = t->ti_Data; break; case IA_Top: im->TopEdge = t->ti_Data; break; case IA_Width: im->Width = t->ti_Data; break; case IA_Height: im->Height = t->ti_Data; break;
    case IA_FGPen: im->PlanePick = t->ti_Data; break; case IA_BGPen: im->PlaneOnOff = t->ti_Data; break; case IA_Data: im->ImageData = (UWORD *)t->ti_Data; break;
    }
}
DISPATCHER(i_image)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct Image *im = (struct Image *)o; struct impErase *e = (struct impErase *)m; struct impHitTest *h = (struct impHitTest *)m; ULONG v;
    switch (m[0]) {
    case OM_NEW: if (!(im = (struct Image *)super(cl, o, m))) return 0; im->Depth = CUSTOMIMAGEDEPTH; im->Width = 80; im->Height = 40; imageset(ib, im, ((struct opSet *)m)->ops_AttrList); return (ULONG)im;
    case OM_SET: imageset(ib, im, ((struct opSet *)m)->ops_AttrList); return TRUE;
    case OM_GET:
        switch (((struct opGet *)m)->opg_AttrID) {
        case IA_Left: v = im->LeftEdge; break; case IA_Top: v = im->TopEdge; break; case IA_Width: v = im->Width; break; case IA_Height: v = im->Height; break;
        case IA_FGPen: v = im->PlanePick; break; case IA_BGPen: v = im->PlaneOnOff; break; case IA_Data: v = (ULONG)im->ImageData; break; default: return super(cl, o, m);
        }
        *((struct opGet *)m)->opg_Storage = v; return TRUE;
    case IM_DRAWFRAME: { struct impDraw d = *(struct impDraw *)m; d.MethodID = IM_DRAW; return send(o, &d); }
    case IM_DRAW: { struct impDraw *d = (struct impDraw *)m; classic(ib, d->imp_RPort, im, d->imp_Offset.X, d->imp_Offset.Y); return TRUE; }
    case IM_ERASE: case IM_ERASEFRAME: {
        WORD w = im->Width, h = im->Height, x = e->imp_Offset.X + im->LeftEdge, y = e->imp_Offset.Y + im->TopEdge; if (m[0] == IM_ERASEFRAME) { w = e->imp_Dimensions.Width; h = e->imp_Dimensions.Height; }
        if (w > 0 && h > 0) EraseRect(e->imp_RPort, x, y, x + w - 1, y + h - 1); return TRUE; }
    case IM_HITTEST: return within(im, h->imp_Point.X, h->imp_Point.Y, im->Width, im->Height);
    case IM_HITFRAME: return within(im, h->imp_Point.X, h->imp_Point.Y, h->imp_Dimensions.Width, h->imp_Dimensions.Height);
    }
    return super(cl, o, m);
}

/* the pens of a DrawInfo, or 3.1's for none */
static UWORD pen(const struct DrawInfo *di, int i)
{
    static const UWORD none[] = { 0, 1, 1, 2, 1, 3, 1, 0 }; return di && di->dri_NumPens > i ? di->dri_Pens[i] : none[i];
}
/* where a picture goes: IM_DRAW in the image's own size, IM_DRAWFRAME in the message's */
static BOOL place(const struct Image *im, const struct impDraw *d, struct Rectangle *r)
{
    WORD w = im->Width, h = im->Height; if (d->MethodID == IM_DRAWFRAME) { w = d->imp_Dimensions.Width; h = d->imp_Dimensions.Height; }
    r->MinX = d->imp_Offset.X + im->LeftEdge; r->MinY = d->imp_Offset.Y + im->TopEdge; r->MaxX = r->MinX + w - 1; r->MaxY = r->MinY + h - 1; return w > 0 && h > 0;
}
struct frame { UBYTE type, recessed, edges, pad; };
static void frameset(struct IntBase *ib, struct frame *f, const struct TagItem *l)
{
    struct TagItem *s = (struct TagItem *)l, *t;
    while ((t = NextTagItem(&s))) if (t->ti_Tag == IA_Recessed) f->recessed = t->ti_Data != 0; else if (t->ti_Tag == IA_EdgesOnly) f->edges = t->ti_Data != 0; else if (t->ti_Tag == IA_FrameType) f->type = t->ti_Data > FRAME_ICONDROPBOX ? FRAME_DEFAULT : t->ti_Data;
}
/* a frame with sides two pixels wide */
static void thick(struct IntBase *ib, struct RastPort *rp, const struct Rectangle *r, UBYTE lt, UBYTE rb)
{
    WORD x = r->MinX, y = r->MinY, x2 = r->MaxX, y2 = r->MaxY;
    box(ib, rp, x, y, x, y2, lt); box(ib, rp, x + 1, y, x2 - 1, y, lt); box(ib, rp, x + 1, y + 1, x + 1, y2 - 1, lt); box(ib, rp, x2, y, x2, y2, rb); box(ib, rp, x + 1, y2, x2 - 1, y2, rb); box(ib, rp, x2 - 1, y + 1, x2 - 1, y2 - 1, rb);
}
DISPATCHER(i_frame)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct frame *f = INST_DATA(cl, o); struct Image *im = (struct Image *)o;
    switch (m[0]) {
    case OM_NEW: if (!(o = (Object *)super(cl, o, m))) return 0; frameset(ib, INST_DATA(cl, o), ((struct opSet *)m)->ops_AttrList); return (ULONG)o;
    case OM_SET: frameset(ib, f, ((struct opSet *)m)->ops_AttrList); break;
    case IM_DRAW: case IM_DRAWFRAME: {
        struct impDraw *d = (struct impDraw *)m; struct RastPort *rp = d->imp_RPort; struct Rectangle r; BOOL sel = d->imp_State == IDS_SELECTED || d->imp_State == IDS_INACTIVESELECTED;
        UBYTE lt = pen(d->imp_DrInfo, SHINEPEN), rb = pen(d->imp_DrInfo, SHADOWPEN), in = pen(d->imp_DrInfo, sel ? FILLPEN : BACKGROUNDPEN), t; WORD x, y;
        if (!place(im, d, &r)) return TRUE; if (sel != f->recessed) { t = lt; lt = rb; rb = t; }
        SetDrMd(rp, JAM1); SetAfPt(rp, NULL, 0); x = y = 1;
        if (f->type == FRAME_DEFAULT) { box(ib, rp, r.MinX, r.MinY, r.MaxX - 1, r.MinY, lt); box(ib, rp, r.MinX, r.MinY + 1, r.MinX, r.MaxY - 1, lt); box(ib, rp, r.MaxX, r.MinY + 1, r.MaxX, r.MaxY, rb); box(ib, rp, r.MinX + 1, r.MaxY, r.MaxX - 1, r.MaxY, rb); }
        else {
            thick(ib, rp, &r, lt, rb); x = 2;
            if (f->type != FRAME_BUTTON) { if (f->type == FRAME_ICONDROPBOX) { x = 4; y = 2; } r.MinX += x; r.MaxX -= x; r.MinY += y; r.MaxY -= y; if (r.MinX <= r.MaxX && r.MinY <= r.MaxY) thick(ib, rp, &r, rb, lt); x = 2; y = 1; }
        }
        if (!f->edges) { struct RastPort c; COPY(c, rp); box(ib, &c, r.MinX + x, r.MinY + y, r.MaxX - x, r.MaxY - y, in); } return TRUE; }
    case IM_FRAMEBOX: {
        struct impFrameBox *b = (struct impFrameBox *)m; WORD x = f->type * 2 + 2, y = f->type < 2 ? 2 : f->type + 1;
        if (b->imp_FrameFlags & FRAMEF_SPECIFY) { x = (b->imp_FrameBox->Width - b->imp_ContentsBox->Width) / 2; y = (b->imp_FrameBox->Height - b->imp_ContentsBox->Height) / 2; }
        else { b->imp_FrameBox->Width = b->imp_ContentsBox->Width + 2 * x; b->imp_FrameBox->Height = b->imp_ContentsBox->Height + 2 * y; }
        b->imp_FrameBox->Left = b->imp_ContentsBox->Left - x; b->imp_FrameBox->Top = b->imp_ContentsBox->Top - y; return TRUE; }
    }
    return super(cl, o, m);
}

struct fill { BYTE size; UBYTE mode; UWORD pad; };
static void fillset(struct IntBase *ib, struct fill *f, const struct TagItem *l)
{
    struct TagItem *s = (struct TagItem *)l, *t;
    while ((t = NextTagItem(&s))) if (t->ti_Tag == IA_APatSize) f->size = t->ti_Data; else if (t->ti_Tag == IA_Mode) f->mode = t->ti_Data; else if (t->ti_Tag == IA_APattern) ((struct Image *)((UBYTE *)f - sizeof(struct Image)))->ImageData = (UWORD *)t->ti_Data;
}
DISPATCHER(i_fill)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct fill *f = INST_DATA(cl, o); struct Image *im = (struct Image *)o;
    switch (m[0]) {
    case OM_NEW: if (!(o = (Object *)super(cl, o, m))) return 0; f = INST_DATA(cl, o); fillset(ib, f, ((struct opSet *)m)->ops_AttrList); return (ULONG)o;
    case OM_SET: fillset(ib, f, ((struct opSet *)m)->ops_AttrList); break;
    case IM_DRAW: case IM_DRAWFRAME: {
        struct impDraw *d = (struct impDraw *)m; struct RastPort *rp = d->imp_RPort; struct Rectangle r; if (!place(im, d, &r)) return TRUE;
        SetAPen(rp, im->PlanePick); SetBPen(rp, im->PlaneOnOff); SetDrMd(rp, f->mode); SetAfPt(rp, im->ImageData, im->ImageData ? f->size : 0); RectFill(rp, r.MinX, r.MinY, r.MaxX, r.MaxY); SetAfPt(rp, NULL, 0); return TRUE; }
    }
    return super(cl, o, m);
}
DISPATCHER(i_itext)
{
    if (m[0] == IM_DRAW || m[0] == IM_DRAWFRAME) { struct Image *im = (struct Image *)o; struct impDraw *d = (struct impDraw *)m; i_texts(cl->cl_Dispatcher.h_Data, d->imp_RPort, (struct IntuiText *)im->ImageData, d->imp_Offset.X + im->LeftEdge, d->imp_Offset.Y + im->TopEdge, im->PlanePick); return TRUE; }
    return super(cl, o, m);
}
