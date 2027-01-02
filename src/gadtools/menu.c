/* SPDX-License-Identifier: MPL-2.0 */
/* gadtools.library: menus from a table, and where everything in them goes. In front of each structure is the next one that the same CreateMenus() made, behind it is the program's own pointer */
#include "gadtools.h"
struct mtitle { ULONG *next; struct Menu m; APTR user; };
struct mitem { ULONG *next; struct MenuItem i; APTR user; struct IntuiText t[2]; struct Image im; UWORD font; };
#define EXTRA(i) ((struct mitem *)((ULONG *)(i) - 1))
#define SUBSIGN "\273"

/* all that one CreateMenus() made, and only that: programs hang in items of another one, or take some out, and free the others by themselves */
void t_FreeMenus(register struct Menu *m R(a0), BASE) { ULONG *x, *n; if (m) for (x = (ULONG *)m - 1; x; x = n) { n = *(ULONG **)x; FreeVec(x); } }

static struct MenuItem *newitem(G, const struct NewMenu *n, int pen, ULONG ***end)
{
    struct mitem *x = AllocVec(sizeof(*x), MEMF_CLEAR); struct MenuItem *i; int k; if (!x) return NULL; **end = (ULONG *)x; *end = &x->next; x->user = n->nm_UserData; i = &x->i; i->MutualExclude = n->nm_MutualExclude; for (k = 0; k < 2; k++) x->t[k].FrontPen = pen, x->t[k].TopEdge = 1;
    if (n->nm_Label == NM_BARLABEL) { i->Flags = HIGHNONE; x->im.LeftEdge = x->im.TopEdge = x->im.Height = 2; x->im.PlaneOnOff = pen; i->ItemFill = &x->im; return i; }
    i->Flags = HIGHCOMP | n->nm_Flags & (CHECKIT | MENUTOGGLE | CHECKED) | (n->nm_Flags & NM_ITEMDISABLED ? 0 : ITEMENABLED); if (n->nm_Type & MENU_IMAGE) { x->im = *(struct Image *)n->nm_Label; x->im.TopEdge = 1; i->ItemFill = &x->im; } else { i->Flags |= ITEMTEXT; x->t[0].IText = (STRPTR)n->nm_Label; i->ItemFill = &x->t[0]; }
    if (n->nm_CommKey) { if (n->nm_Flags & NM_COMMANDSTRING) { x->t[1].IText = (STRPTR)n->nm_CommKey; x->t[0].NextText = &x->t[1]; } else { i->Flags |= COMMSEQ; i->Command = n->nm_CommKey[0]; } } return i;
}
/* a table may begin with items or with subitems only: the list of them is the result (Lupe's submenus); what is above them in rank ends it */
struct Menu *t_CreateMenusA(register const struct NewMenu *n R(a0), register const struct TagItem *l R(a1), BASE)
{
    struct Menu *first = NULL, *m = NULL; struct MenuItem *root = NULL, *item = NULL, *sub = NULL, *i; ULONG *made = NULL, **end = &made, err = 0, *to = (ULONG *)GetTagData(GTMN_SecondaryError, 0, l); int pen = GetTagData(GTMN_FrontPen, 0, l), nm = 0, ni = 0, ns = 0; BOOL full = GetTagData(GTMN_FullMenu, FALSE, l); 
    for (; n && n->nm_Type != NM_END; n++) {
        int type = n->nm_Type & ~MENU_IMAGE; if (type & NM_IGNORE) continue;
        if (type == NM_TITLE) { struct mtitle *t; if (root) break; item = sub = NULL; ni = 0; if (nm == 31) { err = GTMENU_TRIMMED; break; } nm++; if (!(t = AllocVec(sizeof(*t), MEMF_CLEAR))) { err = GTMENU_NOMEM; break; } *end = (ULONG *)t; end = &t->next; t->user = n->nm_UserData; t->m.MenuName = (STRPTR)n->nm_Label; t->m.Flags = n->nm_Flags & NM_MENUDISABLED ? 0 : MENUENABLED; if (m) m->NextMenu = &t->m; else first = &t->m; m = &t->m; }
        else if (type == NM_ITEM) { if (root && !item) break; if (full && !m) { err = GTMENU_INVALID; break; } sub = NULL; ns = 0; if (ni == 63) { err = GTMENU_TRIMMED; continue; } ni++; if (!(i = newitem(gb, n, pen, &end))) { err = GTMENU_NOMEM; break; } if (item) item->NextItem = i; else if (m) m->FirstItem = i; else root = i; item = i; }
        else if (type == NM_SUB) { struct mitem *x; if (!item && (m || full)) { err = GTMENU_INVALID; break; } if (ns == 31) { err = GTMENU_TRIMMED; continue; } ns++; if (!(i = newitem(gb, n, pen, &end))) { err = GTMENU_NOMEM; break; } if (sub) sub->NextItem = i; else if (!item) root = i; else { item->SubItem = i; x = EXTRA(item); if (item->Flags & ITEMTEXT) { x->t[1].IText = SUBSIGN; x->t[0].NextText = &x->t[1]; } } sub = i; }
        else { err = GTMENU_INVALID; break; }
    }
    if (!made && !err) err = GTMENU_INVALID;
    if (err >= GTMENU_INVALID) { t_FreeMenus(first ? first : (struct Menu *)root, gb); first = NULL; root = NULL; } if (to && err) *to = err; else if (to) *to = 0; return first ? first : (struct Menu *)root;
}

struct lay { struct TextFont *f; struct TextAttr *ta; struct Screen *s; int check, key, pen, right, low; };      /* pen: -1: as it is. right, low: where the display ends for them */
static BOOL start(G, struct lay *y, struct vi *v, const struct TagItem *l)
{
    struct Image *c = NULL, *k = NULL; BOOL new = GetTagData(GTMN_NewLookMenus, FALSE, l), lo; if (!v) return FALSE; y->s = v->scr; y->ta = (struct TextAttr *)GetTagData(GTMN_TextAttr, 0, l); if (!y->ta) y->ta = y->s->Font; if (!(y->f = OpenFont(y->ta))) return FALSE; lo = !(y->s->ViewPort.Modes & HIRES); y->check = lo ? LOWCHECKWIDTH : CHECKWIDTH; y->key = lo ? LOWCOMMWIDTH : COMMWIDTH;
    if (new && v->di->dri_Version >= 2) { c = v->di->dri_CheckMark; k = v->di->dri_AmigaKey; } c = (struct Image *)GetTagData(GTMN_Checkmark, (ULONG)c, l); k = (struct Image *)GetTagData(GTMN_AmigaKey, (ULONG)k, l); if (c) y->check = c->Width; if (k) y->key = k->Width; y->pen = GetTagData(GTMN_FrontPen, new ? v->pens[BARDETAILPEN] : -1, l); y->right = y->s->Width - 9; y->low = y->s->Height - y->s->BarHeight - 3; return TRUE;
}
/* the items of one menu or of one item. x0, y0: where their origin is on the screen; x, y: where they start from there; least: the title's width */
static void items(G, struct lay *l, struct MenuItem *first, int x0, int y0, int x, int y, int least)
{
    struct MenuItem *i = first, *c, *q; int top = y, h, all, tall = 0, base = x;
    if (y < 0) { for (all = 0, i = first; i; i = i->NextItem) all += !(i->Flags & ITEMTEXT) ? ((struct Image *)i->ItemFill)->Height + (EXTRA(i)->im.Height == 2 && !(i->Flags & ITEMENABLED) ? 4 : 1) : l->f->tf_YSize + 1; if (y0 + y + all > l->low) { y = l->low - all - y0; if (y0 + y < -1) y = -1 - y0; } top = y; i = first; }
    while (i) {                                                                     /* one column */
        int left = 0, side = 0, w; h = y; for (c = i; c; c = c->NextItem) {
            struct mitem *e = EXTRA(c); int tw, r = 0, ih; BOOL bar = c->ItemFill == &e->im && (c->Flags & HIGHFLAGS) == HIGHNONE; ih = bar ? 6 : c->Flags & ITEMTEXT ? l->f->tf_YSize + 1 : e->im.Height + 1; if (c != i && y0 + h + ih > l->low) break; c->TopEdge = h; c->Height = ih; h += ih; if (bar) continue;
            tw = 2 + (c->Flags & CHECKIT ? l->check : 0); if (c->Flags & ITEMTEXT) { e->t[0].LeftEdge = tw; tw += t_width(gb, l->f, e->t[0].IText, t_len(e->t[0].IText)); if (e->t[0].NextText) r = t_width(gb, l->f, e->t[1].IText, t_len(e->t[1].IText)) + l->f->tf_XSize - 2; } else { e->im.LeftEdge = tw; tw += e->im.Width; }
            if (c->Flags & COMMSEQ) { int k = l->key + 2 * l->f->tf_XSize - 2; if (k > r) r = k; } if (tw > left) left = tw; if (r > side) side = r;
        }
        w = left + side + 3; if (i == first && !c && w <= least) w = least + 1;
        for (q = i; q != c; q = q->NextItem) { struct mitem *e = EXTRA(q); int k; q->LeftEdge = x; q->Width = w; if (q->ItemFill == &e->im) { if ((q->Flags & HIGHFLAGS) == HIGHNONE) { e->im.Width = w - 4; if (l->pen >= 0) e->im.PlaneOnOff = l->pen; } } else for (k = 0; k < 2; k++) { e->t[k].ITextFont = l->ta; if (l->pen >= 0) e->t[k].FrontPen = l->pen; if (k && e->t[0].NextText) e->t[k].LeftEdge = w - 2 - t_width(gb, l->f, e->t[k].IText, t_len(e->t[k].IText)); } }
        if (h > tall) tall = h; if (c) x += w + 8, y = top; else { x += w; } i = c;
    }
    if (x0 + x > l->right) { h = x0 + x - l->right; if (h > x0 + base + 1) h = x0 + base + 1; for (i = first; i; i = i->NextItem) i->LeftEdge -= h; }
    for (i = first; i; i = i->NextItem) if (i->SubItem) items(gb, l, i->SubItem, x0 + i->LeftEdge, y0 + i->TopEdge, i->Width - i->Width / 4, -1, i->Width / 4);
}
LONG t_LayoutMenuItemsA(register struct MenuItem *i R(a0), register struct vi *v R(a1), register const struct TagItem *t R(a2), BASE)
{
    struct lay l; struct Menu *m = (struct Menu *)GetTagData(GTMN_Menu, 0, t); if (!start(gb, &l, v, t)) return FALSE; if (i) items(gb, &l, i, m ? m->LeftEdge : 0, 0, 0, 0, m ? m->Width : 0); CloseFont(l.f); return TRUE;
}
LONG t_LayoutMenusA(register struct Menu *m R(a0), register struct vi *v R(a1), register const struct TagItem *t R(a2), BASE)
{
    struct lay l; int x = 2; if (!start(gb, &l, v, t)) return FALSE; for (; m; m = m->NextMenu) { m->LeftEdge = x; m->TopEdge = 0; m->Width = t_width(gb, l.s->RastPort.Font, m->MenuName, t_len(m->MenuName)) + (l.s->ViewPort.Modes & HIRES ? 8 : 2); m->Height = 0; x += m->Width + 8; if (m->FirstItem) items(gb, &l, m->FirstItem, m->LeftEdge, 0, 0, 0, m->Width); } CloseFont(l.f); return TRUE;
}
