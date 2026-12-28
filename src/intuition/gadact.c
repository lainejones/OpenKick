/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: what buttons, sliders and string gadgets do with the mouse and the keys */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "gadget.h"
#include "input.h"
#include <inline/keymap.h>
#define KeymapBase ib->keymap
#define SHIFT (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)

/* ---- buttons ---- */
static void lit(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, BOOL on)
{
    UWORD k = g->Flags & GFLG_GADGHIGHBITS; if (((g->Flags & GFLG_SELECTED) != 0) == on) return; g->Flags ^= GFLG_SELECTED; if (k == GFLG_GADGHIMAGE) i_paint(ib, gi, g, GREDRAW_REDRAW); else if (k != GFLG_GADGHNONE) { UWORD f = g->Flags; g->Flags |= GFLG_SELECTED; i_paint(ib, gi, g, GREDRAW_TOGGLE); g->Flags = f; }
}
static BOOL on(struct GadgetInfo *gi, struct Gadget *g, WORD mx, WORD my) { struct IBox b; i_gbox(&gi->gi_Domain, g, &b); return mx >= 0 && my >= 0 && mx < b.Width && my < b.Height; }

/* ---- strings ---- */
static WORD len(const UBYTE *s) { const UBYTE *e = s; while (*e) e++; return e - s; }
static void take(UBYTE *to, const UBYTE *s) { while ((*to++ = *s++)); }
static BOOL number(const UBYTE *s, LONG *n) { LONG v = 0; BOOL neg = FALSE, ok = TRUE; if (*s == '-') { neg = TRUE; s++; } for (; *s; s++) if (*s >= '0' && *s <= '9') v = v * 8 + v + v + (*s - '0'); else ok = FALSE; *n = neg ? -v : v; return ok; }
static void cut(struct SGWork *w, WORD from, WORD to) { UBYTE *b = w->WorkBuffer; if (from >= to) return; take(b + from, b + to); w->NumChars -= to - from; w->BufferPos = from; w->EditOp = EO_DELBACKWARD; }
static void put(struct SGWork *w, UBYTE c)
{
    UBYTE *b = w->WorkBuffer; WORD p = w->BufferPos, n = w->NumChars, i; BOOL over = (w->Modes & (SGM_REPLACE | SGM_FIXEDFIELD)) != 0 && p < n; LONG v;
    if (!over && (w->Modes & SGM_FIXEDFIELD || n >= w->StringInfo->MaxChars - 1)) { w->EditOp = EO_BADFORMAT; w->Actions |= SGA_BEEP; w->Actions &= ~SGA_USE; return; }
    if (!over) { for (i = n; i >= p; i--) b[i + 1] = b[i]; w->NumChars++; } b[p] = c; w->BufferPos++; w->EditOp = over ? EO_REPLACECHAR : EO_INSERTCHAR; if (w->Gadget->Activation & GACT_LONGINT && !number(b, &v)) { w->EditOp = EO_BADFORMAT; w->Actions |= SGA_BEEP; w->Actions &= ~SGA_USE; }
}
/* the usual editing: w has the text as it is, and gets what is to become of it. As a hook, so that a program's own can call it */
static ULONG standard(register struct Hook *h R(a0), register struct SGWork *w R(a2), register ULONG *cmd R(a1))
{
    struct InputEvent *e = w->IEvent; UBYTE *b = w->WorkBuffer, c = w->Code; WORD p = w->BufferPos, n = w->NumChars; UWORD q, k; if (*cmd == SGH_CLICK) return ~0UL; if (*cmd != SGH_KEY || !e) return 0; q = e->ie_Qualifier; k = e->ie_Code; w->Actions = SGA_USE;
    if (k == CURSORLEFT || k == CURSORRIGHT) { w->EditOp = EO_MOVECURSOR; if (k == CURSORLEFT) { if (q & SHIFT) p = 0; else if (p) p--; } else if (q & SHIFT) p = n; else if (p < n) p++; w->BufferPos = p; }
    else if (k == 0x5f) { if (w->Modes & SGM_EXITHELP) { w->Actions |= SGA_END; w->Code = 0x5f; } else w->Actions = 0; }
    else if ((k == 0x42 || k == 0x45) && q & IEQUALIFIER_LCOMMAND) put(w, k == 0x42 ? 9 : 27);
    else if (k == 0x42) { if (w->Gadget->Flags & GFLG_TABCYCLE) { w->Actions |= SGA_END | (q & SHIFT ? SGA_PREVACTIVE : SGA_NEXTACTIVE); w->Code = 9; w->EditOp = EO_ENTER; } else w->Actions = 0; }
    else if (k == 0x44 || k == 0x43) { w->Actions |= SGA_END; w->Code = 0; w->EditOp = EO_ENTER; }
    else if (k == 0x41) cut(w, q & SHIFT ? 0 : p ? p - 1 : 0, p);
    else if (k == 0x46) { WORD to = q & SHIFT ? n : p < n ? p + 1 : p; cut(w, p, to); if (to > p) w->EditOp = EO_DELFORWARD; }
    else if (!c || k >= 0x4c && k < 0x60) w->Actions = 0;
    else if (q & IEQUALIFIER_RCOMMAND && (c | 32) == 'q') { if (w->StringInfo->UndoBuffer) { take(b, w->StringInfo->UndoBuffer); w->NumChars = len(b); if (w->BufferPos > w->NumChars) w->BufferPos = w->NumChars; w->EditOp = EO_UNDO; } }
    else if (q & IEQUALIFIER_RCOMMAND && (c | 32) == 'x') { *b = 0; w->NumChars = w->BufferPos = 0; w->EditOp = EO_CLEAR; }
    else if (!(w->Modes & SGM_NOFILTER) && ((c & 0x7f) < 32 || c == 127)) switch (c) {
        case 1: w->BufferPos = 0; w->EditOp = EO_MOVECURSOR; break; case 26: w->BufferPos = n; w->EditOp = EO_MOVECURSOR; break; case 8: cut(w, p ? p - 1 : 0, p); break; case 11: cut(w, p, n); break; case 13: w->Actions |= SGA_END; w->Code = 0; w->EditOp = EO_ENTER; break;
        case 21: cut(w, 0, p); break; case 24: *b = 0; w->NumChars = w->BufferPos = 0; w->EditOp = EO_CLEAR; break; case 23: while (p && b[p - 1] == ' ') p--; while (p && b[p - 1] != ' ') p--; cut(w, p, w->BufferPos); break; default: w->Actions = 0; }
    else put(w, c); return ~0UL;
}
struct Hook *i_stdedit(struct IntBase *ib) { struct Hook *h = &ib->in->std; h->h_Entry = (APTR)standard; h->h_Data = ib; return h; }
static ULONG ask(struct Hook *h, struct SGWork *w, ULONG cmd)
{
    ULONG m[2]; register ULONG d0 __asm("d0"); register struct Hook *a0 __asm("a0") = h; register APTR a1 __asm("a1") = m; register APTR a2 __asm("a2") = w; m[0] = cmd; m[1] = 0; __asm volatile ("jsr (%4)" : "=r" (d0), "+r" (a0), "+r" (a1) : "r" (a2), "a" (h->h_Entry) : "d1", "cc", "memory"); return d0;
}
/* what: GM_GOACTIVE, GM_HANDLEINPUT or GM_GOINACTIVE. For the old kind and for strgclass */
ULONG i_type(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, struct InputEvent *e, WORD mx, WORD my, LONG *term, ULONG what)
{
    struct StringInfo *s = g->SpecialInfo; struct StringExtend *x = NULL; struct inp *in = ib->in; struct SGWork w; ULONG cmd = SGH_KEY, v = 0, need; UBYTE c[8]; BOOL click, clear = FALSE; if (!s || !s->Buffer || !in) return GMR_NOREUSE;
    if (g->Flags & GFLG_STRINGEXTEND || g->Activation & GACT_STRINGEXTEND) x = s->Extension;
    if (what == GM_GOINACTIVE) { g->Flags &= ~GFLG_SELECTED; g->Activation &= ~GACT_ACTIVEGADGET; i_paint(ib, gi, g, GREDRAW_UPDATE); return 0; }
    click = e && e->ie_Class == IECLASS_RAWMOUSE && e->ie_Code == SELECTDOWN;
    if (what == GM_GOACTIVE) { if (s->UndoBuffer) take(s->UndoBuffer, s->Buffer); s->UndoPos = s->BufferPos; s->NumChars = len(s->Buffer); g->Flags |= GFLG_SELECTED; clear = TRUE; if (!click) { i_paint(ib, gi, g, GREDRAW_UPDATE); return 0; } }
    else if (!e) return 0; else if (e->ie_Class == IECLASS_RAWMOUSE) { if (e->ie_Code == MENUDOWN || click && !on(gi, g, mx, my)) return GMR_REUSE; if (!click) return 0; } else if (e->ie_Class != IECLASS_RAWKEY || e->ie_Code & IECODE_UP_PREFIX) return 0;
    need = len(s->Buffer); if (need < (UWORD)s->MaxChars) need = (UWORD)s->MaxChars; need += 2; if (x && x->WorkBuffer) w.WorkBuffer = x->WorkBuffer; else { if (in->room < need) { if (in->work) FreeMem(in->work, in->room); in->room = 0; if ((in->work = AllocMem(need, MEMF_PUBLIC))) in->room = need; } if (!(w.WorkBuffer = in->work)) { i_DisplayBeep(SCR(gi->gi_Screen), ib); return 0; } }
    take(w.WorkBuffer, s->Buffer); w.Gadget = g; w.StringInfo = s; w.PrevBuffer = s->Buffer; w.Modes = x ? x->InitialModes : 0; if (!(ib->set.ctl.flags & 4)) w.Modes |= SGM_NOFILTER; w.IEvent = e; w.Code = 0; w.BufferPos = s->BufferPos; w.NumChars = len(s->Buffer); w.Actions = SGA_USE; w.LongInt = s->LongInt; w.GadgetInfo = gi; w.EditOp = EO_NOOP;
    if (click) {
        struct RastPort rp = *gi->gi_RastPort; WORD p = s->DispPos, n = w.NumChars; if (x && x->Font) SetFont(&rp, x->Font); SetSoftStyle(&rp, 0, 0xff); if (p > n) p = n; for (; p < n && TextLength(&rp, (STRPTR)s->Buffer + s->DispPos, p + 1 - s->DispPos) <= mx - s->CLeft; p++); w.BufferPos = p; w.EditOp = EO_MOVECURSOR; cmd = SGH_CLICK;
    } else { struct InputEvent k = *e; if (k.ie_Qualifier & IEQUALIFIER_RCOMMAND) k.ie_Qualifier &= ~(IEQUALIFIER_RCOMMAND | IEQUALIFIER_LCOMMAND); if (MapRawKey(&k, (STRPTR)c, sizeof(c), g->Activation & GACT_ALTKEYMAP ? s->AltKeyMap : NULL) == 1) w.Code = c[0]; }
    ask(in->edit ? in->edit : i_stdedit(ib), &w, cmd); if (x && x->EditHook) ask(x->EditHook, &w, cmd);
    if (w.Actions & SGA_USE) { w.WorkBuffer[w.NumChars < s->MaxChars ? w.NumChars : s->MaxChars - 1] = 0; take(s->Buffer, w.WorkBuffer); s->BufferPos = w.BufferPos; s->NumChars = w.NumChars; if (g->Activation & GACT_LONGINT && w.EditOp != EO_MOVECURSOR && w.EditOp != EO_NOOP) number(s->Buffer, &s->LongInt); if (x) x->InitialModes = ib->set.ctl.flags & 4 || x->InitialModes & SGM_NOFILTER ? w.Modes : w.Modes & ~SGM_NOFILTER; clear = TRUE; }
    if (w.Actions & SGA_BEEP) i_DisplayBeep(SCR(gi->gi_Screen), ib); if (w.Actions & SGA_END) { v = w.Actions & SGA_REUSE ? GMR_REUSE : GMR_NOREUSE; if (!(v & GMR_REUSE)) v |= GMR_VERIFY; if (w.Actions & SGA_NEXTACTIVE) v |= GMR_NEXTACTIVE; if (w.Actions & SGA_PREVACTIVE) v |= GMR_PREVACTIVE; if (term) *term = w.Code; }
    else if (clear || w.Actions & SGA_REDISPLAY) i_paint(ib, gi, g, GREDRAW_UPDATE); return v;
}

/* ---- the three old kinds ---- */
ULONG i_act(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, ULONG what, struct InputEvent *e, WORD mx, WORD my, LONG *term)
{
    UWORD k = KIND(g); BOOL mouse = e && e->ie_Class == IECLASS_RAWMOUSE, toggle = (g->Activation & GACT_TOGGLESELECT) != 0;
    if (k == GTYP_STRGADGET) return i_type(ib, gi, g, e, mx, my, term, what);
    if (k == GTYP_PROPGADGET) {
        struct PropInfo *p = g->SpecialInfo; if (!p) return GMR_NOREUSE; if (what == GM_GOINACTIVE) { if (ib->in->knob == g) { i_paint(ib, gi, g, GREDRAW_TOGGLE); ib->in->knob = NULL; } g->Flags &= ~GFLG_SELECTED; return 0; }
        if (what == GM_GOACTIVE) { if (!mouse) return GMR_NOREUSE; g->Flags |= GFLG_SELECTED; if (i_knob(ib, gi, g, mx, my, TRUE)) { ib->in->knob = g; i_paint(ib, gi, g, GREDRAW_TOGGLE); return 0; } i_paint(ib, gi, g, GREDRAW_UPDATE); return GMR_NOREUSE | GMR_VERIFY; }
        if (!mouse) return 0; if (e->ie_Code == IECODE_NOBUTTON) { if (i_knob(ib, gi, g, mx, my, FALSE)) i_paint(ib, gi, g, GREDRAW_UPDATE); return 0; } return e->ie_Code == SELECTUP ? GMR_NOREUSE | GMR_VERIFY : 0;
    }
    /* gx: the pointer is on it. The mark is turned round whenever that changes and never set to what it should be: a program may have changed it meanwhile (gadtools does).
       A button that nobody wants to hear of again (no RELVERIFY) is done with at once, and the button of the mouse going up is an ordinary message */
    if (what == GM_GOINACTIVE) { if (ib->in->gx && (!toggle || *term)) lit(ib, gi, g, !(g->Flags & GFLG_SELECTED)); ib->in->gx = FALSE; return 0; }
    if (what == GM_GOACTIVE) { BOOL hold = (g->Activation & GACT_RELVERIFY) != 0; if (hold || toggle) lit(ib, gi, g, !(g->Flags & GFLG_SELECTED)); ib->in->gx = hold; return hold ? 0 : GMR_NOREUSE; }
    if (!mouse) return 0; if (e->ie_Code == IECODE_NOBUTTON) { BOOL in = on(gi, g, mx, my); if (in != ib->in->gx) { ib->in->gx = in; lit(ib, gi, g, !(g->Flags & GFLG_SELECTED)); } return 0; } if (e->ie_Code != SELECTUP) return 0; return on(gi, g, mx, my) ? GMR_NOREUSE | GMR_VERIFY : GMR_REUSE;
}
