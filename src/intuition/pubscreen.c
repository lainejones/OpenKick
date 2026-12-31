/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: public screens and Preferences */
#include "intuition.h"
#include "screen.h"
#include "window.h"

struct PubScreenNode *i_pubnode(struct IntBase *ib, const char *name) { struct Node *n; for (n = ib->pubs.lh_Head; n->ln_Succ; n = n->ln_Succ) if (!Stricmp((STRPTR)n->ln_Name, (STRPTR)name)) return (struct PubScreenNode *)n; return NULL; }
static BOOL iswb(struct IntBase *ib, const char *n) { return !Stricmp((STRPTR)n, (STRPTR)"Workbench"); }
struct List *i_LockPubScreenList(IB) { LOCK; return &ib->pubs; }
void i_UnlockPubScreenList(IB) { UNLOCK; }
/* the Workbench opens when it is asked for; without a name it is the default one */
struct Screen *i_LockPubScreen(register const char *name R(a0), IB)
{
    struct PubScreenNode *p = NULL; struct Screen *s = NULL; LOCK; if (name) p = i_pubnode(ib, name); else if (ib->defpub && !(ib->defpub->psn_Flags & PSNF_PRIVATE)) p = ib->defpub;
    if (!p && (!name || iswb(ib, name))) { UNLOCK; i_OpenWorkBench(ib); LOCK; if ((s = i_wbench(ib))) p = SCR(s)->pub; } s = NULL; if (p && !(p->psn_Flags & PSNF_PRIVATE)) { p->psn_VisitorCount++; s = p->psn_Screen; } UNLOCK; return s;
}
void i_UnlockPubScreen(register const char *name R(a0), register struct scr *s R(a1), IB)
{
    struct PubScreenNode *p; LOCK; p = s ? s->pub : name ? i_pubnode(ib, name) : NULL; if (p && p->psn_VisitorCount > 0 && !--p->psn_VisitorCount && p->psn_SigTask && p->psn_SigBit < 32) Signal(p->psn_SigTask, 1UL << p->psn_SigBit); UNLOCK;
}
char *i_NextPubScreen(register struct scr *s R(a0), register char *buf R(a1), IB)
{
    struct Node *n; char *d = buf; const char *c; LOCK; n = s && s->pub ? s->pub->psn_Node.ln_Succ : ib->pubs.lh_Head; if (!n->ln_Succ) n = ib->pubs.lh_Head; if (!n->ln_Succ) buf = NULL; else for (c = n->ln_Name; (*d++ = *c++); ); UNLOCK; return buf;
}
void i_SetDefaultPubScreen(register const char *name R(a0), IB) { struct PubScreenNode *p; LOCK; if (!name || iswb(ib, name)) ib->defpub = NULL; else if ((p = i_pubnode(ib, name))) ib->defpub = p; UNLOCK; }
void i_GetDefaultPubScreen(register char *buf R(a0), IB) { const char *c; LOCK; for (c = ib->defpub ? ib->defpub->psn_Node.ln_Name : "Workbench"; (*buf++ = *c++); ); UNLOCK; }
ULONG i_SetPubScreenModes(register UWORD modes R(d0), IB) { UWORD o = ib->pubmodes; ib->pubmodes = modes; return o; }
/* 0 if it is no public screen, or cannot be private because of visitors */
ULONG i_PubScreenStatus(register struct scr *s R(a0), register UWORD flags R(d0), IB)
{
    struct PubScreenNode *p = s->pub; ULONG r = 0; LOCK; if (p && (!(flags & PSNF_PRIVATE) || !p->psn_VisitorCount)) { p->psn_Flags = p->psn_Flags & ~PSNF_PRIVATE | flags & PSNF_PRIVATE; r = 1; } UNLOCK; return r;
}

/* What a machine without a settings file starts with. The pointer is our own drawing */
static const struct Preferences defaults = {
    TOPAZ_SIXTY, PARALLEL_PRINTER, BAUD_9600, { 0, 50000 }, { 0, 600000 }, { 1, 500000 },
    { 0, 0,  0x8000, 0x8000,  0x4000, 0xc000,  0x6000, 0xa000,  0x7000, 0x9000,  0x7800, 0x8800,  0x7c00, 0x8400,  0x7e00, 0x8200,  0x7800, 0x8f00,  0x4c00, 0xb400,  0x0c00, 0x9200,  0x0600, 0x0900,  0x0600, 0x0900,  0x0000, 0x0600 },
    -1, 0, 0xe44, 0, 0xeec, 1, 0xaaa, 0, 0xfff, 0x68b, 0, 0, 129, 44, FALSE, 7, "generic", PICA, DRAFT, SIX_LPI, 5, 75, IMAGE_POSITIVE, ASPECT_HORIZ, SHADE_GREYSCALE, 2, N_TRACTOR, 66, FANFOLD
};
struct Preferences *i_GetDefPrefs(register struct Preferences *p R(a0), register LONG size R(d0), IB) { CopyMem(&defaults, p, size > sizeof(*p) ? sizeof(*p) : size); return p; }
struct Preferences *i_GetPrefs(register struct Preferences *p R(a0), register LONG size R(d0), IB) { LOCK; CopyMem(&ib->prefs, p, size > sizeof(*p) ? sizeof(*p) : size); UNLOCK; return p; }
/* The font of a machine that has set none. Only counts as long as no screen is open: when devs/system-configuration is read. A disk without that file gets the 60 columns of the defaults */
void i_topaz(IB, UBYTE high)
{
    struct TextFont *f; if (high != TOPAZ_EIGHTY && high != TOPAZ_SIXTY) return; ib->set.font.ta_YSize = high; if ((f = OpenFont(&ib->set.font))) ib->deflt = ib->gfx->DefaultFont = f; }
/* All of it is kept but where the view starts. The Workbench's colours, the pointer's on every screen and the place of the view change at once, and the pointer and the key repeat; windows that asked for it hear about it */
struct Preferences *i_SetPrefs(register const struct Preferences *p R(a0), register LONG size R(d0), register BOOL inform R(d1), IB)
{
    struct Screen *s; struct Preferences was; WORD x, y, i; LOCK; if (!ib->pub.FirstScreen && !ib->set.open && size > 0) i_topaz(ib, p->FontHeight); was = ib->prefs; x = ib->prefs.ViewInitX; y = ib->prefs.ViewInitY; CopyMem(p, &ib->prefs, size > sizeof(*p) ? sizeof(*p) : size); ib->prefs.ViewInitX = x; ib->prefs.ViewInitY = y; ib->dblclick = *(struct timeval *)&ib->prefs.DoubleClick;
    i_oldcolours(ib, &was); for (i = 0; i < POINTERSIZE && was.PointerMatrix[i] == ib->prefs.PointerMatrix[i]; i++); if (i < POINTERSIZE) i_oldpointer(ib);
    for (s = ib->pub.FirstScreen; s; s = s->NextScreen) { for (i = 0; i < 3; i++) i_colour(ib, NULL, &s->ViewPort, 17 + i, 8 + i); if ((s->Flags & SCREENTYPE) == WBENCHSCREEN) for (i = 0; i < 4; i++) i_colour(ib, NULL, &s->ViewPort, i, i); }
    x += ib->prefs.ViewXOffset; y += ib->prefs.ViewYOffset; if (x != ib->pub.ViewLord.DxOffset || y != ib->pub.ViewLord.DyOffset) { if (was.ViewXOffset != ib->prefs.ViewXOffset || was.ViewYOffset != ib->prefs.ViewYOffset) i_oldplace(ib); ib->pub.ViewLord.DxOffset = x; ib->pub.ViewLord.DyOffset = y; if (ib->pub.FirstScreen) i_rethink(ib, TRUE); } i_pshow(ib); if (inform) for (s = ib->pub.FirstScreen; s; s = s->NextScreen) { struct Window *w; for (w = s->FirstWindow; w; w = w->NextWindow) i_post(ib, w, IDCMP_NEWPREFS, 0, w); } UNLOCK; i_repeat(ib); return (struct Preferences *)p;
}
void i_screens(IB)
{ ib->deflt = ib->gfx->DefaultFont;
    struct View *v = &ib->pub.ViewLord; struct ExtendedNode *e; ib->sysreq = "System Request"; InitSemaphore(&ib->lock); ib->pubs.lh_Head = (struct Node *)&ib->pubs.lh_Tail; ib->pubs.lh_Tail = NULL; ib->pubs.lh_TailPred = (struct Node *)&ib->pubs.lh_Head; ib->pub.FirstScreen = ib->pub.ActiveScreen = NULL; ib->pub.ActiveWindow = NULL; i_GetDefPrefs(&ib->prefs, sizeof(ib->prefs), ib); ib->dblclick = *(struct timeval *)&ib->prefs.DoubleClick;
    i_settings(ib); InitView(v); v->Modes = EXTEND_VSTRUCT | SPRITES; v->DxOffset = ib->prefs.ViewInitX; v->DyOffset = ib->prefs.ViewInitY; if ((e = GfxNew(VIEW_EXTRA_TYPE))) GfxAssociate(v, e);
}
