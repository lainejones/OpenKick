/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: WBInfo, the window with everything about an icon. It runs in its caller's process and is back when the window is closed. Sizes for topaz 8 as in 3.1; they grow with the screen's font */
#include "workbench.h"
#include <dos/datetime.h>
enum { G_STACK = 1, G_COMMENT, G_TOOL, G_LIST, G_STRING, G_NEW, G_DEL, G_SAVE, G_CANCEL, G_BITS };
#define LONGEST 256
struct Type { struct Node n; char text[1]; };         /* room for LONGEST at least */
struct Inf {
    struct InfoData id; struct WB *wb; struct Screen *s; struct DrawInfo *di; APTR vi; struct Window *w; struct Gadget *list, *g[G_BITS + 6]; struct List tt; struct Type *sel; struct DiskObject *o; struct FileInfoBlock *f; BPTR lock; const char *name;
    struct TextAttr font; WORD fw, fh, height, wide, bx, by, bw, bh; UBYTE type; BOOL disk, file, own, changed; struct NewGadget n; struct Gadget *last; char head[140], title[256], date[40], num[4][16];
};
static const UBYTE bit[6] = { 0x40, 0x10, 8, 4, 2, 1 };        /* script, archived, then read, write, execute, delete: set means no */
#define X(v) ((LONG)(v) * z->fw / 8)

static struct Gadget *gad(struct Inf *z, ULONG kind, LONG x, LONG y, LONG w, LONG h, const char *text, LONG id, ULONG flags, struct TagItem *t)
{
    struct WB *wb = z->wb; struct NewGadget *n = &z->n; n->ng_LeftEdge = x; n->ng_TopEdge = y; n->ng_Width = w; n->ng_Height = h; n->ng_GadgetText = (UBYTE *)text; n->ng_GadgetID = id; n->ng_Flags = flags; n->ng_TextAttr = &z->font; n->ng_VisualInfo = z->vi;
    z->last = CreateGadgetA(kind, z->last, n, t); if (id) z->g[id] = z->last; return z->last;
}
#define LEFTW (PLACETEXT_LEFT | NG_HIGHLABEL)
static void text(struct Inf *z, LONG x, LONG y, LONG w, const char *label, ULONG flags, const char *value) { gad(z, TEXT_KIND, x, y, X(w), z->fh, label, 0, flags, value ? T(GTTX_Text, (ULONG)value) : NULL); }

static LONG width(struct Inf *z, const char *s) { struct WB *wb = z->wb; struct IntuiText t; t.IText = (UBYTE *)s; t.ITextFont = &z->font; t.LeftEdge = 0; t.NextText = NULL; return IntuiTextLength(&t); }
/* the longest of these texts */
static LONG most(struct Inf *z, const UBYTE *n) { struct WB *wb = z->wb; LONG m = 0, k; for (; *n; n++) if ((k = width(z, w_text(wb, *n))) > m) m = k; return m; }

/* all gadgets; FALSE: no memory. a, b: where what stands beside the upper and the lower labels begins; the longest one, in whatever language, says so */
static BOOL layout(struct Inf *z, LONG top)
{
    struct WB *wb = z->wb; LONG fh = z->fh, h = fh + 6, bh = fh + 3 > 11 ? fh + 3 : 11, y, k, v = top + fh + 9, a, b, d, c, sv, mid; static const UBYTE bits[6] = { 37, 39, 41, 42, 43, 40 }; BOOL prog = z->own && (z->type == WBTOOL || z->type == WBPROJECT);
    if (!(z->last = CreateContext(&z->list))) return FALSE;
    y = top + 5 + 5 * bh + 2; a = most(z, (const UBYTE *)"\54\56\57\60\61\62") + 16; b = most(z, (const UBYTE *)"\63\64\65\66\67") + 16; sv = most(z, (const UBYTE *)"\35\37") + 12; if (sv < X(60)) sv = X(60);
    z->bx = a + X(106); z->bw = X(127); z->wide = b + X(335) + 8; k = z->bx + z->bw + 4 + most(z, (const UBYTE *)"\45\47\50\51\52\53") + 8 + 34; if (k > z->wide) z->wide = k; if (z->disk && (k = z->bx + z->bw + 4 + most(z, (const UBYTE *)"\70\71\72\73") + 16) > z->wide) z->wide = k; d = z->wide - 8 - b; c = (b - 14) / 2; mid = z->bx + X(63); /* octal: numbers of texts */ z->by = top + fh + 6; z->bh = y - 3 - z->by;
    k = z->bx + z->bw - width(z, z->head) / 2; text(z, k < mid ? k : mid, top + fh + 7, 0, z->head, PLACETEXT_ABOVE, NULL);
    if (z->disk) {
        mid = (z->bx + z->bw + z->wide - 8) / 2;
        text(z, mid, v + 1 + fh + 4, 0, w_text(wb, 56), PLACETEXT_ABOVE, NULL); text(z, mid, v + 1 + 2 * fh + 6, 0, z->id.id_DiskState == ID_WRITE_PROTECTED ? w_text(wb, 57) : z->id.id_DiskState == ID_VALIDATING ? w_text(wb, 58) : w_text(wb, 59), PLACETEXT_ABOVE, NULL);
        for (k = 0; k < 4; k++) text(z, a, v + k * (fh + 2), 0, w_text(wb, 46 + k), LEFTW, z->num[k]);
    } else {
        if (z->file) for (k = 0; k < 6; k++) gad(z, CHECKBOX_KIND, z->wide - 34, top + 5 + k * bh, 26, 11, w_text(wb, bits[k]), G_BITS + k, LEFTW, T(GTCB_Checked, (!(z->f->fib_Protection & bit[k])) == (k > 1)));
        if (z->type == WBTOOL || z->type == WBPROJECT) { text(z, a, v, 26, w_text(wb, 46), LEFTW, z->num[0]); text(z, a, v + fh + 2, 26, w_text(wb, 50), LEFTW, z->num[1]); }
        if (prog) gad(z, INTEGER_KIND, a, v + 2 * fh + 8, X(96), h, w_text(wb, 44), G_STACK, LEFTW, T(GTIN_Number, z->o->do_StackSize, GTIN_MaxChars, 10));
    }
    text(z, b, y, 217, w_text(wb, z->disk ? 52 : 51), LEFTW, z->date); y += fh + 4;
    if (z->file && z->type != WBGARBAGE) { gad(z, STRING_KIND, b, y, d, h, w_text(wb, 53), G_COMMENT, LEFTW, T(GTST_String, (ULONG)z->f->fib_Comment, GTST_MaxChars, 79)); y += fh + 8; }
    if (z->own && (z->type == WBPROJECT || (z->disk && z->o->do_DefaultTool))) { gad(z, STRING_KIND, b, y, d, h, w_text(wb, 54), G_TOOL, LEFTW, T(GTST_String, (ULONG)z->o->do_DefaultTool, GTST_MaxChars, LONGEST - 1)); y += fh + 8; }
    if (z->own && !z->disk && z->type != WBGARBAGE) {
        gad(z, LISTVIEW_KIND, b, y, d, 7 * (fh + 1) + 4, w_text(wb, 55), G_LIST, LEFTW, T(GTLV_Labels, (ULONG)&z->tt, GTLV_ScrollWidth, 18, LAYOUTA_Spacing, 1)); y += 7 * (fh + 1) + 4;
        gad(z, STRING_KIND, b, y, d, h, NULL, G_STRING, 0, T(GTST_MaxChars, LONGEST - 1, GA_Disabled, TRUE));
        gad(z, BUTTON_KIND, 8, y, c, h, w_text(wb, 61), G_NEW, 0, NULL); gad(z, BUTTON_KIND, 10 + c, y, c, h, w_text(wb, 62), G_DEL, 0, T(GA_Disabled, TRUE)); y += fh + 8;
    }
    y += 2; gad(z, BUTTON_KIND, 8, y, sv, h, w_text(wb, 31), G_SAVE, 0, NULL); gad(z, BUTTON_KIND, z->wide - 8 - sv, y, sv, h, w_text(wb, 29), G_CANCEL, 0, NULL); z->height = y + h + 6; return z->last != NULL;
}
static void picture(struct Inf *z)
{
    struct WB *wb = z->wb; struct Gadget *g = &z->o->do_Gadget; struct Region *r = NewRegion(); struct Rectangle in; struct RastPort *rp = z->w->RPort; WORD w = g->Width, h = g->Height;
    DrawBevelBoxA(rp, z->bx, z->by, z->bw, z->bh, T(GT_VisualInfo, (ULONG)z->vi, GTBB_Recessed, TRUE)); if (!r) return;
    in.MinX = z->bx + 2; in.MinY = z->by + 1; in.MaxX = z->bx + z->bw - 3; in.MaxY = z->by + z->bh - 2;
    if (OrRectRegion(r, &in)) { r = InstallClipRegion(z->w->WLayer, r); if (g->GadgetRender) DrawImage(rp, g->GadgetRender, z->bx + (z->bw - w) / 2, z->by + (z->bh - h) / 2); r = InstallClipRegion(z->w->WLayer, r); }
    DisposeRegion(r);
}

static LONG len(const char *s) { LONG n = 0; if (s) while (s[n]) n++; return n; }
static struct Type *add(struct Inf *z, const char *s, struct Type *after)
{
    LONG n = len(s) + 1; struct Type *t = AllocVec(sizeof(*t) + (n < LONGEST ? LONGEST : n), MEMF_PUBLIC | MEMF_CLEAR); if (!t) return NULL;
    if (s) CopyMem((APTR)s, t->text, n); t->n.ln_Name = t->text; Insert(&z->tt, &t->n, after ? &after->n : z->tt.lh_TailPred); return t;
}
static char *buffer(struct Gadget *g) { return (char *)((struct StringInfo *)g->SpecialInfo)->Buffer; }
#define SETG(id, ...) GT_SetGadgetAttrsA(z->g[id], z->w, NULL, T(__VA_ARGS__))
/* a tool type is a line now, or none is; what was typed before stays, with or without Return */
static void choose(struct Inf *z, struct Type *t, BOOL leave)
{
    struct WB *wb = z->wb; char *b = buffer(z->g[G_STRING]); LONG k;
    SETG(G_LIST, GTLV_Labels, ~0);
    if (z->sel && !leave) { for (k = 0; b[k] && b[k] == z->sel->text[k]; k++) ; if (b[k] != z->sel->text[k] && !(k == LONGEST - 2 && !b[k])) { for (k = 0; k < LONGEST - 1 && b[k]; k++) z->sel->text[k] = b[k]; z->sel->text[k] = 0; z->changed = TRUE; } }
    if (z->sel && leave) { Remove(&z->sel->n); FreeVec(z->sel); z->changed = TRUE; }
    z->sel = t; SETG(G_LIST, GTLV_Labels, (ULONG)&z->tt); SETG(G_STRING, GTST_String, (ULONG)(t ? t->text : ""), GA_Disabled, !t); SETG(G_DEL, GA_Disabled, !t); if (t) ActivateGadget(z->g[G_STRING], z->w, NULL);
}

/* Save. FALSE: it did not work, the window stays */
static BOOL save(struct Inf *z)
{
    struct WB *wb = z->wb; struct DiskObject *o = z->o; LONG err = 0, prot = 0, was = 0, k, n; ULONG stack = o->do_StackSize; STRPTR *types = o->do_ToolTypes, *t = NULL; char *tool = o->do_DefaultTool, *b, *file = NULL; struct Type *x; BPTR f; BOOL put = FALSE;
    if (!(b = AllocVec(240, MEMF_PUBLIC))) return FALSE; w_print(b, 120, "%s.info", z->name);
    if (z->file) {
        prot = z->f->fib_Protection; for (k = 0; k < 6; k++) if ((!(z->g[G_BITS + k]->Flags & GFLG_SELECTED)) == (k > 1)) prot |= bit[k]; else prot &= ~bit[k];
        file = z->g[G_COMMENT] ? buffer(z->g[G_COMMENT]) : NULL; if (file) { for (k = 0; file[k] && file[k] == z->f->fib_Comment[k]; k++) ; if (file[k] == z->f->fib_Comment[k]) file = NULL; }
        if (file && !SetComment((char *)z->name, file)) err = IoErr(); if (!err && prot != z->f->fib_Protection && !SetProtection((char *)z->name, prot)) err = IoErr();
    }
    if (!err && z->own) {
        if (z->file && (f = Lock(b, ACCESS_READ))) { if (Examine(f, z->f)) was = z->f->fib_Protection; UnLock(f); if (was & 5 & ~prot) SetProtection(b, was &= ~5 | prot); }        /* write and delete go for the icon file too */
        if (z->g[G_LIST]) choose(z, NULL, FALSE);
        if (z->g[G_STACK]) o->do_StackSize = ((struct StringInfo *)z->g[G_STACK]->SpecialInfo)->LongInt;
        if (z->g[G_TOOL]) { char *q = buffer(z->g[G_TOOL]); for (k = 0; q[k] && tool && q[k] == tool[k]; k++) ; if (tool ? q[k] != tool[k] : *q) o->do_DefaultTool = q, put = TRUE; }
        if (z->changed) { for (n = 0, x = (struct Type *)z->tt.lh_Head; x->n.ln_Succ; x = (struct Type *)x->n.ln_Succ) n++; if ((t = AllocVec((n + 1) * 4, MEMF_PUBLIC | MEMF_CLEAR))) { for (n = 0, x = (struct Type *)z->tt.lh_Head; x->n.ln_Succ; x = (struct Type *)x->n.ln_Succ) t[n++] = x->text; o->do_ToolTypes = t; put = TRUE; } else err = ERROR_NO_FREE_STORE; }
        /* only the stack: four bytes, and the rest of the file stays as it is */
        if (!err && !put && o->do_StackSize != stack) put = !w_setstack(wb, z->lock, z->name, o->do_StackSize);
        if (!err && put && !PutDiskObject((char *)z->name, o)) err = IoErr();
        if (!err && z->file && (prot & 5) != (was & 5)) SetProtection(b, (was & ~5) | (prot & 5));
        o->do_StackSize = stack; o->do_ToolTypes = types; o->do_DefaultTool = tool; if (t) FreeVec(t);
        if (!err && !put && !z->disk) w_UpdateWorkbench(z->name, z->lock, 1, wb);        /* PutDiskObject has done that */
    }
    if (err) { struct EasyStruct e; char *q = b + 120; f = 0; b[0] = 0; Fault(err, NULL, b, 60); w_print(b + 60, 60, w_text(wb, 24), z->name); w_print(q, 120, w_text(wb, 15), b + 60, err, b); e.es_StructSize = sizeof(e); e.es_Flags = 0; e.es_Title = (UBYTE *)w_wbname; e.es_TextFormat = (UBYTE *)"%s"; e.es_GadgetFormat = (UBYTE *)w_text(wb, 29); EasyRequestArgs(z->w, &e, NULL, &q); if (z->file) { f = Lock((char *)z->name, ACCESS_READ); if (f) { Examine(f, z->f); UnLock(f); } } }
    FreeVec(b); return !err;
}

static void loop(struct Inf *z)
{
    struct WB *wb = z->wb; struct IntuiMessage *m; ULONG c; UWORD id, code; struct Type *t; BOOL done = FALSE;
    while (!done) {
        WaitPort(z->w->UserPort);
        while (!done && (m = GT_GetIMsg(z->w->UserPort))) {
            c = m->Class; code = m->Code; id = c == IDCMP_GADGETUP ? ((struct Gadget *)m->IAddress)->GadgetID : 0; GT_ReplyIMsg(m);
            if (c == IDCMP_CLOSEWINDOW) done = TRUE;
            if (c == IDCMP_REFRESHWINDOW) { GT_BeginRefresh(z->w); GT_EndRefresh(z->w, TRUE); picture(z); }
            switch (id) {
            case G_LIST: for (t = (struct Type *)z->tt.lh_Head; t->n.ln_Succ && code; t = (struct Type *)t->n.ln_Succ) code--; if (t->n.ln_Succ) choose(z, t, FALSE); break;
            case G_STRING: if (z->sel) choose(z, NULL, FALSE); break;
            case G_NEW: choose(z, NULL == z->sel ? NULL : z->sel, FALSE); SETG(G_LIST, GTLV_Labels, ~0); t = add(z, NULL, z->sel); SETG(G_LIST, GTLV_Labels, (ULONG)&z->tt); if (t) { struct Type *q; LONG k = 0; z->changed = TRUE; choose(z, t, FALSE); for (q = (struct Type *)z->tt.lh_Head; q != t; q = (struct Type *)q->n.ln_Succ) k++; SETG(G_LIST, GTLV_MakeVisible, k); } break;
            case G_DEL: if (z->sel) choose(z, NULL, TRUE); break;
            case G_SAVE: done = save(z); break;
            case G_CANCEL: done = TRUE;
            }
        }
    }
}

ULONG w_WBInfo(register BPTR lock R(a0), register const char *name R(a1), register struct Screen *scr R(a2), BASE)
{
    struct Inf *z; BPTR old, l; ULONG ok = FALSE; LONG k, top; STRPTR *t; struct Screen *pub = NULL; struct DateTime *dt; const char *kinds; struct Type *x; WORD zoom[4]; struct DateStamp *when = NULL;
    if (!lock || !name || !(z = AllocVec(sizeof(*z), MEMF_PUBLIC | MEMF_CLEAR))) return FALSE; if (!scr && !(scr = pub = LockPubScreen(NULL))) { FreeVec(z); return FALSE; }
    z->wb = wb; z->s = scr; z->lock = lock; z->name = name; NEWLIST(&z->tt); old = CurrentDir(lock);
    if (!(z->f = AllocDosObject(DOS_FIB, NULL)) || !(z->di = GetScreenDrawInfo(scr)) || !(z->vi = GetVisualInfoA(scr, NULL))) goto out;
    if (!Stricmp((char *)name, "Disk")) { if ((l = ParentDir(lock))) UnLock(l); else z->disk = TRUE; }
    z->own = (z->o = GetDiskObject((char *)name)) != NULL; if (!z->o) z->o = z->disk ? GetDefDiskObject(WBDISK) : GetDiskObjectNew((char *)name); if (!z->o) goto out;
    z->type = z->disk ? WBDISK : z->o->do_Type; if (!NameFromLock(lock, z->title, 256)) z->title[0] = 0;
    if (z->disk) {
        struct DosList *v = BADDR(((struct FileLock *)BADDR(lock))->fl_Volume); Info(lock, &z->id); w_number(wb, z->num[0], z->id.id_NumBlocks); w_number(wb, z->num[1], z->id.id_NumBlocksUsed); w_number(wb, z->num[2], z->id.id_NumBlocks - z->id.id_NumBlocksUsed); w_number(wb, z->num[3], z->id.id_BytesPerBlock);
        if (v) when = &v->dol_misc.dol_volume.dol_VolumeDate; kinds = w_text(wb, 63); name = z->title;
    } else {
        kinds = w_text(wb, z->type == WBTOOL ? 65 : z->type == WBPROJECT ? 66 : z->type == WBGARBAGE ? 67 : 64);
        if ((l = Lock((char *)name, ACCESS_READ))) { if (Examine(l, z->f)) { z->file = TRUE; when = &z->f->fib_Date; } UnLock(l); }
        if (z->file) { w_number(wb, z->num[0], z->f->fib_NumBlocks); w_number(wb, z->num[1], z->f->fib_Size); } else CopyMem("---", z->num[0], 4), CopyMem("---", z->num[1], 4);
    }
    w_print(z->head, 140, "%s (%s)", name, kinds); w_print(z->date, 40, "%s", w_text(wb, 60));
    if (when && (dt = AllocVec(sizeof(*dt) + 2 * LEN_DATSTRING, MEMF_PUBLIC | MEMF_CLEAR))) {
        dt->dat_Stamp = *when; dt->dat_Format = FORMAT_DOS; dt->dat_StrDate = (UBYTE *)(dt + 1); dt->dat_StrTime = dt->dat_StrDate + LEN_DATSTRING; if (DateToStr(dt)) w_print(z->date, 40, "%s %s", dt->dat_StrDate, dt->dat_StrTime); FreeVec(dt);
    }
    if (z->own && (t = z->o->do_ToolTypes)) for (; *t; t++) if (!add(z, *t, NULL)) goto out;

    top = scr->WBorTop + scr->Font->ta_YSize + 1; z->font = *scr->Font; z->fh = scr->Font->ta_YSize; z->fw = scr->RastPort.Font->tf_XSize; if (z->fw < 8) z->fw = 8;
    for (k = 0; ; k++) {
        if (!layout(z, top)) goto out; if (k || (z->wide <= scr->Width && z->height <= scr->Height)) break;
        FreeGadgets(z->list); z->list = NULL; for (k = 0; k < G_BITS + 6; k++) z->g[k] = NULL; k = 0; z->font.ta_Name = (STRPTR)"topaz.font"; z->font.ta_YSize = z->fh = 8; z->font.ta_Style = 0; z->font.ta_Flags = FPF_ROMFONT; z->fw = 8;       /* always there, and the window fits */
    }
    zoom[0] = 0; zoom[1] = scr->BarHeight + 1; zoom[2] = z->wide < 256 ? z->wide : 256; zoom[3] = top;
    if (!(z->w = OpenWindowTagList(NULL, T(WA_Left, 0, WA_Top, scr->BarHeight + 1, WA_Width, z->wide, WA_Height, z->height, WA_Title, (ULONG)z->title, WA_PubScreen, (ULONG)scr, WA_AutoAdjust, TRUE, WA_Gadgets, (ULONG)z->list, WA_Zoom, (ULONG)zoom,
        WA_IDCMP, LISTVIEWIDCMP | STRINGIDCMP | CHECKBOXIDCMP | IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW, WA_Flags, WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_CLOSEGADGET | WFLG_SIMPLE_REFRESH | WFLG_ACTIVATE)))) goto out;
    GT_RefreshWindow(z->w, NULL); picture(z); ok = TRUE; loop(z); CloseWindow(z->w);
out:if (z->list) FreeGadgets(z->list); while ((x = (struct Type *)RemHead(&z->tt))) FreeVec(x); if (z->o) FreeDiskObject(z->o); if (z->vi) FreeVisualInfo(z->vi); if (z->di) FreeScreenDrawInfo(scr, z->di); if (z->f) FreeDosObject(DOS_FIB, z->f);
    if (pub) UnlockPubScreen(NULL, pub); CurrentDir(old); FreeVec(z); return ok;
}
