/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: opening and closing screens, their title bar and DrawInfo */
#include "intuition.h"
#include "screen.h"
#include "window.h"

struct want { struct TagItem *tags; LONG left, top, width, height, depth, type; ULONG id, over, hastop, hasleft; const char *title; struct TextAttr *ta; struct BitMap *bm; UWORD d, b; };
static LONG len(const char *s) { const char *p = s; while (*p) p++; return p - s; }
static const UWORD newpens[] = { 0, 1, 1, 2, 1, 3, 1, 0, 2, 1, 2, 1 }, mono[] = { 0, 1, 1, 1, 1, 1, 0, 0, 1, 0, 1, 1 };

/* Without SA_Pens everything is drawn in the two pens of the screen. With them the rest comes from the usual set; a program that knows of nine pens only gets its bar in the two pens of the screen */
static void setpens(struct scr *s, const UWORD *pens, WORD colours, const UWORD *u)          /* u: for those that are not given */
{
    UWORD d = s->s.DetailPen, b = s->s.BlockPen, mask = colours - 1, *p = s->pens; WORD i, n = 0; if (!pens) mask = 0xffff;
    if (!pens) { p[0] = d; p[1] = b; if (d == b) { d = 0; b = 1; } else if (!b) { b = d; d = 0; } for (i = 2; i < PENS; i++) p[i] = i == FILLTEXTPEN || i == BARDETAILPEN ? d : i == BACKGROUNDPEN ? 0 : b; }
    else { while (n < PENS && pens[n] != 0xffff) { p[n] = pens[n]; n++; } for (i = n; i < PENS; i++) p[i] = i == DETAILPEN ? d : i == BLOCKPEN ? b : i < BARDETAILPEN || !n || n > BARDETAILPEN ? u[i] : i == BARDETAILPEN ? d : b; }
    for (i = 0; i < PENS; i++) p[i] &= mask; p[PENS] = 0xffff;
}
void i_title(struct IntBase *ib, struct scr *s)
{
    struct Layer *l = s->s.BarLayer; struct RastPort *rp; WORD w = s->s.Width - 1, h = s->s.BarHeight; const char *t = (const char *)s->s.Title; if (!l || s->s.Flags & SCREENQUIET) return;
    LockLayerRom(l); rp = l->rp; SetDrMd(rp, JAM1); SetAPen(rp, s->pens[BARBLOCKPEN]); RectFill(rp, 0, 0, w, h); if (t) { SetAPen(rp, s->pens[BARDETAILPEN]); Move(rp, s->s.BarHBorder, s->s.BarVBorder + rp->TxBaseline); Text(rp, t, len(t)); }
    SetDrMd(rp, JAM2); SetAPen(rp, s->pens[BARTRIMPEN]); RectFill(rp, 0, h, w, h); if (s->img) i_DrawImageState(rp, s->img, s->s.Width - s->img->Width, 0, IDS_NORMAL, &s->di, ib); UnlockLayerRom(l);
}

struct Image *i_picture(struct IntBase *ib, struct scr *s, ULONG which, BOOL lores)
{
    struct TagItem t[5]; t[0].ti_Tag = SYSIA_DrawInfo; t[0].ti_Data = (ULONG)&s->di; t[1].ti_Tag = SYSIA_Which; t[1].ti_Data = which; t[2].ti_Tag = SYSIA_Size; t[2].ti_Data = lores ? SYSISIZE_LOWRES : SYSISIZE_MEDRES;
    t[3].ti_Tag = which <= SDEPTHIMAGE ? IA_Height : SYSIA_ReferenceFont; t[3].ti_Data = which <= SDEPTHIMAGE ? s->s.BarHeight + 1 : (ULONG)s->di.dri_Font; t[4].ti_Tag = TAG_DONE; return i_NewObjectA(NULL, SYSICLASS, t, ib);
}
/* everything a screen has, in the order that is safe while it is on nobody's list any more, or not yet */
static void drop(struct IntBase *ib, struct scr *s)
{
    struct ViewPort *v = &s->s.ViewPort; struct BitMap *bm = s->s.RastPort.BitMap; if (s->s.BarLayer) DeleteLayer(0, s->s.BarLayer); if (s->s.LayerInfo.Flags & NEWLAYERINFO_CALLED) ThinLayerInfo(&s->s.LayerInfo);
    { WORD i; for (i = 0; i < 4; i++) i_DisposeObject(s->wimg[i], ib); } i_DisposeObject(s->img, ib); i_DisposeObject(s->di.dri_CheckMark, ib); i_DisposeObject(s->di.dri_AmigaKey, ib); if (s->di.dri_Font) CloseFont(s->di.dri_Font); FreeVPortCopLists(v); if (v->ColorMap) FreeColorMap(v->ColorMap); if (s->vpe) GfxFree((struct ExtendedNode *)s->vpe);
    if (s->pub) FreeMem(s->pub, s->pub->psn_Size); if (bm && !(s->s.Flags & CUSTOMBITMAP)) { WaitBlit(); FreeBitMap(bm); } FreeMem(s, sizeof(*s));
}
static void palette(struct IntBase *ib, struct scr *s, WORD colours, struct want *w, BOOL full)
{
    struct ColorMap *cm = s->s.ViewPort.ColorMap; const struct ColorSpec *cs; const ULONG *t; WORD i;
    for (i = 0; i < 4; i++) i_colour(ib, cm, NULL, i, i); for (i = 0; i < 3; i++) i_colour(ib, cm, NULL, 17 + i, 8 + i); if (full && w->depth > 2) for (i = colours < 4 ? 4 - colours : 0; i < 4; i++) i_colour(ib, cm, NULL, colours - 4 + i, 4 + i);
    if ((cs = (const struct ColorSpec *)GetTagData(SA_Colors, 0, w->tags))) for (; cs->ColorIndex != -1; cs++) SetRGB32CM(cm, cs->ColorIndex, (cs->Red & 15) * 0x11111111, (cs->Green & 15) * 0x11111111, (cs->Blue & 15) * 0x11111111);
    if ((t = (const ULONG *)GetTagData(SA_Colors32, 0, w->tags))) while (*t >> 16) { LONG n = *t >> 16, k = *t & 0xffff; for (t++; n--; t += 3) SetRGB32CM(cm, k++, t[0], t[1], t[2]); }
}

/* all colours once more with the public call: the driver of a graphics card gets them that way */
static void load(struct IntBase *ib, struct ViewPort *v) { UWORD n = v->ColorMap->Count; ULONG size = 12 * (ULONG)n + 8, *t = AllocMem(size, MEMF_PUBLIC | MEMF_CLEAR); if (!t) return; *t = (ULONG)n << 16; GetRGB32(v->ColorMap, 0, n, t + 1); LoadRGB32(v, t); FreeMem(t, size); }
/* the bitmap of a new screen. Picasso96's AllocBitMap() finds out whose bitmap it is from what 3.1 has in the registers then: the screen in d4 and in a3, with its size and a colour map that has the mode, and in a5 a frame with the tags at 16.
   Without that a card screen gets 8 planes in chip memory. Seen from the Picasso96 side only */
static struct BitMap *bitmap(struct IntBase *ib, struct scr *s, ULONG w, ULONG h, ULONG depth, ULONG flags, struct TagItem *tags)
{
    ULONG frame[8]; register ULONG d0 __asm("d0") = w, d1 __asm("d1") = h, d2 __asm("d2") = depth, d3 __asm("d3") = flags, d4 __asm("d4") = (ULONG)s; register APTR a0 __asm("a0") = NULL, a2 __asm("a2") = frame, a3 __asm("a3") = s, a6 __asm("a6") = ib->gfx; WORD i;
    for (i = 0; i < 8; i++) frame[i] = 0; frame[4] = (ULONG)tags;
    __asm volatile ("move.l %%a5,-(%%sp)\n\tmove.l %3,%%a5\n\tjsr -918(%4)\n\tmove.l (%%sp)+,%%a5" : "+d" (d0), "+d" (d1), "+a" (a0) : "a" (a2), "a" (a6), "d" (d2), "d" (d3), "d" (d4), "a" (a3) : "a1", "cc", "memory"); return (struct BitMap *)d0;
}
/* m: the Workbench's mode */
#define AGAIN ((struct Screen *)1)
static struct Screen *open(struct IntBase *ib, const struct NewScreen *ns, struct TagItem *tags, BOOL wb, const struct wbmode *m)
{
    struct want w; struct scr *s = NULL, *parent; struct DisplayInfo dis; struct DimensionInfo dim; struct Rectangle c; struct TagItem *t, vt[7]; struct ViewPort *v; struct TextFont *f; struct ColorMap *cm; const UWORD *pens; LONG err = OSERR_NOMEM, colours, n, i, avail; ULONG *ep = NULL, flags; BOOL like, lores, quiet; const char *name;
    if (ns && ns->Type & NS_EXTENDED && !tags) tags = ((const struct ExtNewScreen *)ns)->Extension; w.tags = tags; ep = (ULONG *)GetTagData(SA_ErrorCode, 0, tags); like = wb || GetTagData(SA_LikeWorkbench, FALSE, tags);
    w.left = w.top = 0; w.width = w.height = STDSCREENWIDTH; w.depth = like ? m->depth : 1; w.d = 0; w.b = 1; w.id = like ? m->id : LORES_KEY; w.title = NULL; w.ta = NULL; w.bm = NULL; w.type = 0; w.hasleft = w.hastop = FALSE; w.over = 0; if (like) { w.width = m->w; w.height = m->h; }
    if (ns) { w.left = ns->LeftEdge; w.top = ns->TopEdge; w.hasleft = w.hastop = TRUE; w.width = ns->Width; w.height = ns->Height; w.depth = ns->Depth; w.d = ns->DetailPen; w.b = ns->BlockPen; w.id = (UWORD)(ns->ViewModes & ~(SPRITES | VP_HIDE | GENLOCK_AUDIO | GENLOCK_VIDEO)); w.title = (const char *)ns->DefaultTitle; w.ta = ns->Font; w.type = ns->Type; if (ns->Type & CUSTOMBITMAP) w.bm = ns->CustomBitMap; }
    if (ns && w.d == 0xff && w.b == 0xff) { w.d = 0; w.b = 1; }
    if ((t = FindTagItem(SA_Left, tags))) w.left = t->ti_Data, w.hasleft = TRUE; if ((t = FindTagItem(SA_Top, tags))) w.top = t->ti_Data, w.hastop = TRUE; w.width = GetTagData(SA_Width, w.width, tags); w.height = GetTagData(SA_Height, w.height, tags); w.bm = (struct BitMap *)GetTagData(SA_BitMap, (ULONG)w.bm, tags); if (w.bm) w.depth = GetBitMapAttr(w.bm, BMA_DEPTH); else w.depth = GetTagData(SA_Depth, w.depth, tags);
    w.d = GetTagData(SA_DetailPen, w.d, tags); w.b = GetTagData(SA_BlockPen, w.b, tags); w.id = GetTagData(SA_DisplayID, w.id, tags); w.title = (const char *)GetTagData(SA_Title, (ULONG)w.title, tags); w.ta = (struct TextAttr *)GetTagData(SA_Font, (ULONG)w.ta, tags); pens = (const UWORD *)GetTagData(SA_Pens, like ? (ULONG)(newpens + PENS) : 0, tags); if (!w.depth) w.depth = 1; if ((t = FindTagItem(SA_SysFont, tags))) w.ta = t->ti_Data ? &ib->set.font : NULL; else if (like && !w.ta) w.ta = &ib->set.font;
    if (like && pens == newpens + PENS) { static const UWORD none[] = { 0xffff }; pens = none; }
    name = (const char *)GetTagData(SA_PubName, 0, tags); if (name && !wb) { LOCK; n = i_pubnode(ib, name) != NULL; UNLOCK; if (n) { err = OSERR_PUBNOTUNIQUE; goto fail; } }
    if (!FindDisplayInfo(w.id)) { err = OSERR_UNKNOWNMODE; goto fail; } if ((avail = ModeNotAvailable(w.id))) { err = avail & DI_AVAIL_NOMONITOR ? OSERR_NOMONITOR : avail & DI_AVAIL_NOCHIPS ? OSERR_NOCHIPS : OSERR_NOTAVAILABLE; goto fail; }
    if (!GetDisplayInfoData(NULL, &dim, sizeof(dim), DTAG_DIMS, w.id) || !GetDisplayInfoData(NULL, &dis, sizeof(dis), DTAG_DISP, w.id)) { err = OSERR_UNKNOWNMODE; goto fail; } if (w.depth > dim.MaxDepth) { err = OSERR_TOODEEP; goto fail; }

    colours = 1 << (w.id & HAM_KEY && !(w.id & DUALPF) ? w.depth > 1 ? w.depth - 2 : 8 : w.id & EXTRAHALFBRITE_KEY ? w.depth - 1 : w.depth);

    /* the display clip: given, or the text overscan grown to hold the screen */
    if ((t = FindTagItem(SA_DClip, tags)) && t->ti_Data) { c = *(struct Rectangle *)t->ti_Data; w.over = 1; } else { w.over = GetTagData(SA_Overscan, like ? OSCAN_TEXT : 0, tags); c = w.over == OSCAN_STANDARD ? dim.StdOScan : w.over == OSCAN_MAX ? dim.MaxOScan : w.over == OSCAN_VIDEO ? dim.VideoOScan : dim.TxtOScan; }
    if ((WORD)w.width == STDSCREENWIDTH) { w.width = c.MaxX - c.MinX + 1; if (!w.hasleft) w.left = c.MinX; } if ((WORD)w.height == STDSCREENHEIGHT) { w.height = c.MaxY - c.MinY + 1; if (!w.hastop) w.top = c.MinY; } if (wb) { if (w.width < 640) w.width = 640; if (w.height < 200) w.height = 200; }
    if (!w.over) { n = w.hasleft ? w.left : 0; if (n < c.MinX) c.MinX = n; if (n + w.width - 1 > c.MaxX) c.MaxX = n + w.width - 1; if (w.hastop && w.top < c.MinY) c.MinY = w.top; n = w.height - 1 + (w.hastop && w.top < 0 ? w.top : 0); if (n > c.MaxY) c.MaxY = n; }
    if (w.top > c.MaxY && !GetTagData(SA_Parent, 0, tags)) w.top = c.MaxY; if (w.width <= 0 || w.height <= 0 || w.width > 16368 || w.height > 16384) { err = OSERR_NOCHIPMEM; goto fail; }

    if (!(s = AllocMem(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR))) goto fail; s->clip = c; s->id = w.id; if (!(s->monitor = w.id & MONITOR_ID_MASK)) s->monitor = ib->gfx->DisplayFlags & PAL ? PAL_MONITOR_ID : NTSC_MONITOR_ID; i_speed(ib, s);
    quiet = w.type & SCREENQUIET ? TRUE : FALSE; quiet = GetTagData(SA_Quiet, quiet, tags); lores = dis.Resolution.x > 22;
    flags = (wb ? WBENCHSCREEN : name ? PUBLICSCREEN : CUSTOMSCREEN) | (quiet ? SCREENQUIET : 0) | (GetTagData(SA_ShowTitle, TRUE, tags) ? SHOWTITLE : 0) | (GetTagData(SA_AutoScroll, like && m->flags & 1, tags) ? AUTOSCROLL : 0) | (wb || GetTagData(SA_SharePens, like, tags) ? PENSHARED : 0) | (lores ? 0 : SCREENHIRES) | (GetTagData(SA_Behind, w.type & SCREENBEHIND, tags) ? SCREENBEHIND : 0) | (w.bm ? CUSTOMBITMAP : 0);
    s->s.Flags = flags; s->s.Width = w.width; s->s.Height = w.height; s->s.DefaultTitle = s->s.Title = (UBYTE *)w.title; s->s.DetailPen = w.d; s->s.BlockPen = w.b; s->fixed = !GetTagData(SA_Draggable, TRUE, tags); s->exclusive = GetTagData(SA_Exclusive, FALSE, tags) != 0; s->tight = GetTagData(SA_MinimizeISG, like, tags) != 0;
    s->plain = w.ta == &ib->set.font; f = w.ta ? OpenFont(w.ta) : NULL; if (f && w.ta == &ib->set.font) { s->font = *w.ta; s->font.ta_Name = (STRPTR)f->tf_Message.mn_Node.ln_Name; s->s.Font = &s->font; }         /* the setting may change while the screen is open */
    else if (f) s->s.Font = w.ta; else { f = ib->deflt; s->font.ta_Name = (STRPTR)f->tf_Message.mn_Node.ln_Name; s->font.ta_YSize = f->tf_YSize; s->s.Font = &s->font; Forbid(); f->tf_Accessors++; Permit(); } s->di.dri_Font = f;

    v = &s->s.ViewPort; InitVPort(v); v->DWidth = w.width; v->Modes = (UWORD)w.id | SPRITES | VP_HIDE; v->RasInfo = &s->ras; if (v->Modes & DUALPF) s->ras.Next = &s->ras2; n = 1 << w.depth; if (n < 32) n = 32; i = GetTagData(SA_ColorMapEntries, 0, tags); if (i > n) n = i; if (n > 256) n = 256;
    if (!(cm = GetColorMap(n)) || !(s->vpe = (struct ViewPortExtra *)GfxNew(VIEWPORT_EXTRA_TYPE))) { if (cm) FreeColorMap(cm); goto fail; } v->ColorMap = cm; s->vpe->DisplayClip = c;
    vt[0].ti_Tag = VTAG_ATTACH_CM_SET; vt[0].ti_Data = (ULONG)v; vt[1].ti_Tag = VTAG_VIEWPORTEXTRA_SET; vt[1].ti_Data = (ULONG)s->vpe; vt[2].ti_Tag = VTAG_NORMAL_DISP_SET; vt[2].ti_Data = (ULONG)FindDisplayInfo(w.id); vt[3].ti_Tag = VTAG_VPMODEID_SET; vt[3].ti_Data = w.id; vt[4].ti_Tag = VTAG_COERCE_DISP_SET; vt[4].ti_Data = vt[2].ti_Data; vt[5].ti_Tag = VTAG_END_CM; if (VideoControl(cm, vt)) goto fail;
    if (w.bm) { s->s.BitMap = *w.bm; s->s.RastPort.BitMap = &s->s.BitMap; }
    else { BOOL one = GetTagData(SA_Interleaved, like, tags) != 0; struct BitMap *bm = bitmap(ib, s, w.width, w.height, w.depth, BMF_DISPLAYABLE | BMF_CLEAR | (one ? BMF_INTERLEAVED : 0), tags); if (!bm && one) bm = bitmap(ib, s, w.width, w.height, w.depth, BMF_DISPLAYABLE | BMF_CLEAR, tags);       /* no piece of memory that large: plane by plane */
        if (!bm) { err = OSERR_NOCHIPMEM; goto fail; } s->s.BitMap = *bm; InitRastPort(&s->s.RastPort); s->s.RastPort.BitMap = bm; }
    if (w.bm) { InitRastPort(&s->s.RastPort); s->s.RastPort.BitMap = &s->s.BitMap; } SetFont(&s->s.RastPort, f); for (i = w.depth; i < 8; i++) s->s.BitMap.Planes[i] = NULL; s->ras.BitMap = s->s.RastPort.BitMap;
    if (AttachPalExtra(cm, v)) goto fail; palette(ib, s, colours, &w, GetTagData(SA_FullPalette, like, tags)); load(ib, v); if ((t = FindTagItem(SA_VideoControl, tags)) && t->ti_Data) VideoControl(cm, (struct TagItem *)t->ti_Data);

    s->di.dri_Version = 2; s->di.dri_NumPens = PENS; s->di.dri_Pens = s->pens; s->di.dri_Depth = w.depth; s->di.dri_Resolution.X = dis.Resolution.x; s->di.dri_Resolution.Y = dis.Resolution.y; { struct MonitorInfo m; s->fine = GetDisplayInfoData(NULL, &m, sizeof(m), DTAG_MNTR, w.id) > 0 && m.MouseTicks.x > 0 && m.MouseTicks.x < 16; }     /* a graphics card's: a step of the mouse is one of its small pixels */ s->di.dri_Flags = pens ? DRIF_NEWLOOK : 0; setpens(s, pens, colours, w.depth == 1 ? mono : like && ib->set.haspens[w.depth > 2] ? ib->set.pens[w.depth > 2] : newpens);
    for (i = 0; i < colours && i < n; i++) { WORD k; for (k = 0; k < PENS && s->pens[k] != i; k++); if (k < PENS || colours >= 32 && i >= 17 && i <= 19 /* the pointer's */ || colours >= 8 && i >= colours - ((s->s.Flags & SCREENTYPE) == WBENCHSCREEN ? 4 : like ? 2 : 0)) ObtainPen(cm, i, 0, 0, 0, PENF_NO_SETCOLOR); else if (!(flags & PENSHARED)) ObtainPen(cm, i, 0, 0, 0, PENF_EXCLUSIVE | PENF_NO_SETCOLOR); }
    s->s.BarVBorder = 1; s->s.BarHBorder = lores ? 2 : 5; s->s.MenuVBorder = lores ? 4 : 2; s->s.MenuHBorder = 4; s->s.WBorTop = 2; s->s.WBorLeft = s->s.WBorRight = 4; s->s.WBorBottom = 2; i = s->s.Font->ta_YSize + 2; s->s.BarHeight = i < w.height ? i : w.height - 1;
    s->img = quiet ? NULL : i_picture(ib, s, SDEPTHIMAGE, lores); s->di.dri_CheckMark = i_picture(ib, s, MENUCHECK, lores); s->di.dri_AmigaKey = i_picture(ib, s, AMIGAKEY, lores); if (!s->img && !quiet || !s->di.dri_CheckMark || !s->di.dri_AmigaKey) goto fail;
    { struct ExtGadget *g = &s->depth; WORD iw = lores ? 17 : 23; g->NextGadget = &s->bar; g->LeftEdge = 1 - iw; g->Width = iw; g->Height = s->s.BarHeight + 1; g->Flags = GFLG_EXTENDED | GFLG_RELRIGHT | GFLG_GADGIMAGE; g->Activation = GACT_RELVERIFY; g->GadgetType = GTYP_SYSGADGET | GTYP_SCRGADGET | GTYP_SDEPTH | GTYP_CUSTOMGADGET; g->GadgetRender = s->img; g = &s->bar; g->Height = s->s.BarHeight + 1; g->Flags = GFLG_EXTENDED | GFLG_RELWIDTH | GFLG_GADGIMAGE; g->GadgetType = GTYP_SYSGADGET | GTYP_SCRGADGET | GTYP_SDRAGGING | GTYP_CUSTOMGADGET; s->s.FirstGadget = (struct Gadget *)&s->depth; }

    InitLayers(&s->s.LayerInfo); FattenLayerInfo(&s->s.LayerInfo); if ((t = FindTagItem(SA_BackFill, tags))) InstallLayerInfoHook(&s->s.LayerInfo, (struct Hook *)t->ti_Data);
    if (!(s->s.BarLayer = CreateUpfrontHookLayer(&s->s.LayerInfo, s->s.RastPort.BitMap, 0, 0, w.width - 1, s->s.BarHeight, LAYERSIMPLE | LAYERBACKDROP, LAYERS_NOBACKFILL, NULL))) goto fail; if (quiet) InstallLayerHook(s->s.BarLayer, (struct Hook *)GetTagData(SA_BackFill, (ULONG)LAYERS_BACKFILL, tags));         /* what a program's own bitmap shows already stays; only what comes free later is filled */

    if (name) {                                  /* private until PubScreenStatus() says otherwise */
        struct PubScreenNode *p; n = len(name) + 1; if (!(p = s->pub = AllocMem(sizeof(*p) + n, MEMF_PUBLIC | MEMF_CLEAR))) goto fail; p->psn_Size = sizeof(*p) + n; p->psn_Node.ln_Name = (char *)(p + 1); CopyMem(name, p + 1, n); if (!w.title) s->s.DefaultTitle = s->s.Title = (UBYTE *)(p + 1); p->psn_Screen = &s->s; p->psn_Flags = wb ? 0 : PSNF_PRIVATE; p->psn_SigBit = -1;
        if (!wb) { p->psn_SigTask = (struct Task *)GetTagData(SA_PubTask, 0, tags); if ((t = FindTagItem(SA_PubSig, tags))) { p->psn_SigBit = t->ti_Data; if (!p->psn_SigTask) p->psn_SigTask = FindTask(NULL); } }
    }
    { struct RastPort *rp = s->s.BarLayer->rp; SetFont(rp, f); SetSoftStyle(rp, s->s.Font->ta_Style, 0xff); } i_title(ib, s);
    LOCK; if (name && i_pubnode(ib, name)) { UNLOCK; err = OSERR_PUBNOTUNIQUE; goto fail; } if ((parent = SCR(GetTagData(SA_Parent, 0, tags))) && (parent->parent || s->exclusive || parent->exclusive)) { UNLOCK; err = OSERR_ATTACHFAIL; goto fail; }
    if (s->pub) AddTail(&ib->pubs, &s->pub->psn_Node); s->parent = parent; v->Next = ib->pub.ViewLord.ViewPort; ib->pub.ViewLord.ViewPort = v; i_place(s, w.left, w.top); i_keep(s); i_order(ib, s, !(flags & SCREENBEHIND)); if (parent) i_ScreenDepth(s, flags & SCREENBEHIND ? SDEPTH_TOBACK | SDEPTH_INFAMILY : SDEPTH_INFAMILY, NULL, ib); for (i = 0; i < 2; i++) { struct scr *k = SCR(GetTagData(i ? SA_BackChild : SA_FrontChild, 0, tags)); if (k && !k->parent && !parent) { k->parent = s; if (k->s.TopEdge < s->s.TopEdge) k->s.TopEdge = s->s.TopEdge; i_keep(k); } }
    i_rethink(ib, FALSE); n = s->made; UNLOCK; if (!n) { i_CloseScreen(s, ib); s = NULL; err = OSERR_NOCHIPMEM; goto fail; } return &s->s;
fail: if (s) drop(ib, s); if (ep) *ep = err; return like && err < OSERR_PUBNOTUNIQUE ? AGAIN : NULL;
}
/* the Workbench comes here through the library's table too, see openwb() */
struct Screen *i_OpenScreenTagList(register const struct NewScreen *ns R(a0), register struct TagItem *tags R(a1), IB) { BOOL wb = ib->wbtask == FindTask(NULL); if (wb) ib->wbtask = NULL; struct Screen *s = open(ib, ns, tags, wb, &ib->set.mode);
    /* no bitmap for a screen like the Workbench: once more with four colours in Hires in place of the settings, as in 3.1 (tests/wbfail.c). What the program asks for itself stays, and so does the error in SA_ErrorCode. A graphics card's driver refuses a Workbench deeper than its mode and counts on this: otherwise there is no Workbench at all */
    if (s == AGAIN) { static const struct wbmode plain = { HIRES_KEY, STDSCREENWIDTH, STDSCREENHEIGHT, 2, 0 }; if ((s = open(ib, ns, tags, wb, &plain)) == AGAIN) s = NULL; } return s;
}
/* OpenScreenTagList() and OpenWorkBench() through the library's table: programs that patch them have to see our own calls, as with 3.1 (tests/wbcalls.c) */
static struct Screen *tablescreen(struct IntBase *ib, const struct NewScreen *ns, struct TagItem *tags)
{
    register struct Screen *d0 __asm("d0"); register const struct NewScreen *a0 __asm("a0") = ns; register struct TagItem *a1 __asm("a1") = tags; register struct IntBase *a6 __asm("a6") = ib; __asm volatile ("jsr -0x264(a6)" : "=r" (d0), "+r" (a0), "+r" (a1) : "r" (a6) : "d1", "cc", "memory"); return d0;
}
static void tablewb(struct IntBase *ib) { register struct IntBase *a6 __asm("a6") = ib; __asm volatile ("jsr -0xd2(a6)" : : "r" (a6) : "d0", "d1", "a0", "a1", "cc", "memory"); }
struct Screen *i_OpenScreen(register const struct NewScreen *ns R(a0), IB) { return tablescreen(ib, ns, NULL); }
/* Workbench hears when its screen has come or is to go, and gets the time it needs: it answers when its windows are closed. For that it calls us, so nobody may have the lock here */
void i_AlohaWorkbench(register struct MsgPort *p R(a0), IB) { ib->wbport = p; }
static void tellwb(struct IntBase *ib, UWORD code)
{
    struct IntuiMessage m; struct MsgPort r; UBYTE *z = (UBYTE *)&m; WORD i; if (!ib->wbport || ib->wbport->mp_SigTask == FindTask(NULL) || ib->lock.ss_Owner == FindTask(NULL)) return; for (i = 0; i < sizeof(m); i++) z[i] = 0; for (z = (UBYTE *)&r, i = 0; i < sizeof(r); i++) z[i] = 0;
    if ((r.mp_SigBit = AllocSignal(-1)) == 0xff) return; r.mp_Node.ln_Type = NT_MSGPORT; r.mp_Flags = PA_SIGNAL; r.mp_SigTask = FindTask(NULL); r.mp_MsgList.lh_Head = (struct Node *)&r.mp_MsgList.lh_Tail; r.mp_MsgList.lh_TailPred = (struct Node *)&r.mp_MsgList.lh_Head;
    m.ExecMessage.mn_ReplyPort = &r; m.ExecMessage.mn_Length = sizeof(m); m.Class = IDCMP_WBENCHMESSAGE; m.Code = code; PutMsg(ib->wbport, &m.ExecMessage); WaitPort(&r); GetMsg(&r); FreeSignal(r.mp_SigBit);
}
/* through the table as 3.1 does it, with the same tags: a graphics card's driver patches OpenScreenTagList(), and sees the Workbench only there. Without it the screen has the card's mode and the monitor shows the Amiga's own, empty picture. wbtask tells our own code that this one is the Workbench */
static struct Screen *openwb(struct IntBase *ib, BOOL *fresh)
{
    struct Screen *s; struct TagItem t[5]; LOCK; if (!(s = i_wbench(ib))) { t[0].ti_Tag = SA_LikeWorkbench; t[0].ti_Data = TRUE; t[1].ti_Tag = SA_Type; t[1].ti_Data = WBENCHSCREEN; t[2].ti_Tag = SA_Title; t[2].ti_Data = (ULONG)"Workbench Screen"; t[3].ti_Tag = SA_PubName; t[3].ti_Data = (ULONG)"Workbench"; t[4].ti_Tag = TAG_DONE; ib->wbtask = FindTask(NULL); s = tablescreen(ib, NULL, t); ib->wbtask = NULL; if (s) *fresh = TRUE; } UNLOCK; return s;
}
struct Screen *i_OpenWorkBench(IB) { BOOL fresh = FALSE; struct Screen *s = openwb(ib, &fresh); if (fresh) tellwb(ib, WBENCHOPEN); return s; }
/* not while there are windows on it or somebody has a lock on it. The last one that goes brings the Workbench, unless it is that */
LONG i_CloseScreen(register struct scr *s R(a0), IB)
{
    struct Screen **q; struct ViewPort **v; struct scr *k; BOOL fresh = FALSE; if (!s) return FALSE; LOCK; if (s->s.FirstWindow || s->pub && s->pub->psn_VisitorCount) { UNLOCK; return FALSE; }
    for (q = &ib->pub.FirstScreen; *q && *q != &s->s; q = &(*q)->NextScreen); if (*q) *q = s->s.NextScreen; for (v = &ib->pub.ViewLord.ViewPort; *v && *v != &s->s.ViewPort; v = &(*v)->Next); if (*v) *v = s->s.ViewPort.Next; for (k = SCR(ib->pub.FirstScreen); k; k = SCR(k->s.NextScreen)) if (k->parent == s) { k->parent = NULL; if (k->s.TopEdge > k->clip.MaxY) k->s.TopEdge = k->clip.MaxY; }
    if ((k = s->parent) && k->s.TopEdge > k->clip.MaxY) k->s.TopEdge = k->clip.MaxY;
    if (s->pub) { Remove(&s->pub->psn_Node); if (ib->defpub == s->pub) ib->defpub = NULL; } if (ib->pub.ActiveScreen == &s->s) ib->pub.ActiveScreen = NULL; i_rethink(ib, FALSE); fresh = (s->s.Flags & SCREENTYPE) == WBENCHSCREEN; drop(ib, s); fresh = !fresh && !ib->pub.FirstScreen; UNLOCK; if (fresh) tablewb(ib); return TRUE;
}
LONG i_CloseWorkBench(IB)
{
    struct Screen *s; BOOL r = FALSE, was, now; LOCK; was = i_wbench(ib) != NULL; UNLOCK; if (!was) return FALSE; tellwb(ib, WBENCHCLOSE); LOCK; if ((s = i_wbench(ib))) r = i_CloseScreen(SCR(s), ib); now = i_wbench(ib) != NULL; UNLOCK; if (now) tellwb(ib, WBENCHOPEN); return r;
}
struct DrawInfo *i_GetScreenDrawInfo(register struct scr *s R(a0), IB) { return &s->di; }
void i_FreeScreenDrawInfo(register struct scr *s R(a0), register struct DrawInfo *d R(a1), IB) { }
LONG i_GetScreenData(register APTR buf R(a0), register UWORD size R(d0), register UWORD type R(d1), register struct Screen *s R(a1), IB)
{
    if ((type & SCREENTYPE) == WBENCHSCREEN) i_OpenWorkBench(ib); LOCK; if ((type & SCREENTYPE) == WBENCHSCREEN) s = i_wbench(ib); if (s) CopyMem(s, buf, size > sizeof(*s) ? sizeof(*s) : size); UNLOCK; return s != NULL;
}
LONG i_QueryOverscan(register ULONG id R(a0), register struct Rectangle *r R(a1), register WORD type R(d0), IB)
{
    struct DimensionInfo d; if (!GetDisplayInfoData(NULL, &d, sizeof(d), DTAG_DIMS, id)) return FALSE; *r = type == OSCAN_STANDARD ? d.StdOScan : type == OSCAN_MAX ? d.MaxOScan : type == OSCAN_VIDEO ? d.VideoOScan : d.TxtOScan; return TRUE;
}
