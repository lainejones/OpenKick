/* SPDX-License-Identifier: MPL-2.0 */
/* the window of Install: the wishes on top, the plan (prepare.c) below them, and a second window that asks before anything is written */
#undef NO_INLINE_STDARG          /* here the calls with tags in the line are wanted: macros, no library */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/lists.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/text.h>
#include <libraries/gadtools.h>
#include <libraries/asl.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/gadtools.h>
#include <proto/asl.h>
#include "gt_compat.h"

#include "clib.h"
#include "rdb.h"
#include "guisize.h"
#include "partview.h"
#include "prepare.h"

enum { G_TYPE = 1, G_FILE, G_PICK, G_SYS, G_SYSVOL, G_WORK, G_WORKVOL, G_LIST, G_GO, G_CANCEL };

/* the busy pointer: Kickstart 3.0 and later */
#define SetWindowPointer_(w, busy) do { if (IntuitionBase->LibNode.lib_Version >= 39) SetWindowPointer((w), WA_BusyPointer, (busy), TAG_DONE); } while (0)

#define LINES 160
/* a list of lines: text cut to the width of the list */
struct Lines {
	struct List list;
	struct Node node[LINES];
	UWORD n, width;                 /* width in pixels */
	ULONG used;
	char  text[PREP_TEXT + 2048];
};

struct Win {
	struct Prep p;
	struct Lines a, b;              /* the plan; what is lost, for the question */
	struct Window *w;
	struct Gadget *g[G_CANCEL + 1];
	struct TextFont *font;
	BOOL own_sys, own_work, ready;
	char shown[2][16];
};

static const char *fsnames[] = { "FFS international (DOS\\3)", "FFS dir cache (DOS\\5)", "FFS long names (DOS\\7)", "OFS (DOS\\0)", "PFS3 (PFS\\3)", "SFS (SFS\\0)", NULL };
static const ULONG fstypes[] = { 0x444F5303, 0x444F5305, 0x444F5307, 0x444F5300, 0x50465303, 0x53465300 };

static void clear(struct Lines *l)
{
	l->list.lh_Head = (struct Node *)&l->list.lh_Tail;
	l->list.lh_Tail = NULL;
	l->list.lh_TailPred = (struct Node *)&l->list.lh_Head;
	l->n = 0; l->used = 0;
}

/* text of any length into lines that fit, broken at spaces */
static void put(struct Lines *l, struct RastPort *rp, const char *t, ULONG len)
{
	while (len) {
		ULONG n = 0, cut, in = 0;
		char *to = l->text + l->used;
		BOOL more = FALSE;
		for (;;) {
			for (n = 0; n < len && t[n] != '\n'; n++) ;
			if (l->n >= LINES || l->used + n + 8 > sizeof(l->text)) return;
			to = l->text + l->used;
			in = more ? 4 : 0;
			memset(to, ' ', in);
			memcpy(to + in, t, n);
			cut = n;
			while (cut > 8 && TextLength(rp, (STRPTR)to, in + cut) > l->width) {
				ULONG c = cut - 1;
				while (c > 8 && t[c] != ' ') c--;
				cut = c > 8 ? c : cut - 1;
			}
			to[in + cut] = 0;
			l->node[l->n].ln_Name = to;
			l->node[l->n].ln_Type = NT_USER; l->node[l->n].ln_Pri = 0;
			AddTail(&l->list, &l->node[l->n++]);
			l->used += in + cut + 1;
			t += cut; len -= cut;
			if (cut == n) break;
			while (len && *t == ' ') t++, len--;
			more = TRUE;
		}
		if (len) t++, len--;
	}
}

static void show(struct Win *x, struct Lines *l)
{
	GT_SetGadgetAttrs(x->g[G_LIST], x->w, NULL, GTLV_Labels, (ULONG)&l->list, GTLV_Top, 0, TAG_DONE);
}

static void hide(struct Win *x)
{
	GT_SetGadgetAttrs(x->g[G_LIST], x->w, NULL, GTLV_Labels, ~0UL, TAG_DONE);
}

static char *string(struct Win *x, int id) { return (char *)((struct StringInfo *)x->g[id]->SpecialInfo)->Buffer; }

static BOOL number(const char *s, UQUAD *v)
{
	*v = 0;
	if (!*s) return FALSE;
	for (; *s >= '0' && *s <= '9'; s++) *v = *v * 10 + *s - '0';
	*v *= (UQUAD)1024 * 1024;
	return !*s;
}

static void copyname(char *to, const char *from) { strncpy(to, from, 31); to[31] = 0; }

/* reads the fields and makes the plan */
static void plan(struct Win *x, struct BlockDev *bd)
{
	struct Prep *p = &x->p;
	const char *t;
	int i;
	BOOL ok = TRUE;

	SetWindowPointer_(x->w, TRUE);
	/* a size that the user did not change is chosen again; an empty one as well */
	t = string(x, G_SYS);  if (strcmp(t, x->shown[0])) x->own_sys = t[0] != 0;
	t = string(x, G_WORK); if (strcmp(t, x->shown[1])) x->own_work = t[0] != 0;
	p->sys_size = p->work_size = 0; p->no_work = FALSE;
	Prep_Free(p);
	p->why[0] = 0;
	if (x->own_sys && !number(string(x, G_SYS), &p->sys_size)) ok = FALSE;
	if (x->own_sys && ok && !p->sys_size) ok = FALSE;
	if (x->own_work) {
		if (!number(string(x, G_WORK), &p->work_size)) ok = FALSE;
		else if (!p->work_size) p->no_work = TRUE;
	}
	copyname(p->sys_vol, string(x, G_SYSVOL));
	copyname(p->work_vol, string(x, G_WORKVOL));
	strncpy(p->file, string(x, G_FILE), sizeof(p->file) - 1);
	p->sys_name[0] = p->work_name[0] = 0;
	if (ok) x->ready = Prep_Plan(p, bd);
	else { x->ready = FALSE; strcpy(p->why, "The sizes are whole numbers of megabytes. An empty field:\nthe program chooses. Size 0 for Work: one partition only."); }
	hide(x);
	clear(&x->a);
	if (!x->ready) {
		put(&x->a, x->w->RPort, p->why, strlen(p->why));
		put(&x->a, x->w->RPort, "\n ", 2);
	}
	if (p->text) put(&x->a, x->w->RPort, p->text, p->len);
	show(x, &x->a);
	GT_SetGadgetAttrs(x->g[G_GO], x->w, NULL, GA_Disabled, !x->ready, TAG_DONE);
	/* what was chosen */
	for (i = 0; i < 2; i++) {
		char *s = x->shown[i];
		if (i ? x->own_work : x->own_sys) strncpy(s, string(x, i ? G_WORK : G_SYS), 15);
		else if (x->ready && i < p->rdb->num_parts) {
			struct PartInfo *pi = &p->rdb->parts[i];
			snprintf(s, 16, "%lu", (unsigned long)((RDB_PartEndBlock(p->rdb, pi) - RDB_PartStartBlock(p->rdb, pi)) >> 11));
		} else s[0] = 0;
		GT_SetGadgetAttrs(x->g[i ? G_WORK : G_SYS], x->w, NULL, GTST_String, (ULONG)s, TAG_DONE);
	}
	SetWindowPointer_(x->w, FALSE);
}

static void tell(struct Window *w, const char *text)
{
	struct EasyStruct es;
	es.es_StructSize = sizeof(es); es.es_Flags = 0;
	es.es_Title = (UBYTE *)"DiskSetup: Install";
	es.es_TextFormat = (UBYTE *)"%s";
	es.es_GadgetFormat = (UBYTE *)"OK";
	EasyRequest(w, &es, NULL, (ULONG)text);
}

/* the question: only a click on the left button (or its double) says yes; Return, Esc and the close gadget say no */
static BOOL ask(struct Win *x, struct Screen *scr, APTR vi)
{
	struct Prep *p = &x->p;
	struct Gadget *list = NULL, *gad;
	struct NewGadget ng;
	struct Window *w;
	struct IntuiMessage *m;
	UWORD fh = scr->Font->ta_YSize, top = scr->WBorTop + fh + 1, row = fh + 6, ww, wh, bw, lines;
	BOOL yes = FALSE, on = TRUE;
	static const char go[] = "Erase the drive", no[] = "Cancel";

	ww = GUI_FitW(scr, 64 * GUI_CharW(scr) + 40);
	clear(&x->b);
	x->b.width = ww - scr->WBorLeft - scr->WBorRight - 8 - 30;
	put(&x->b, &scr->RastPort, p->drive, strlen(p->drive));
	put(&x->b, &scr->RastPort, "This cannot be undone.\n\n", 24);
	put(&x->b, &scr->RastPort, p->text + p->lost, p->lostend - p->lost);
	lines = x->b.n < 5 ? 5 : x->b.n > 16 ? 16 : x->b.n;
	while (lines > 4 && top + 4 + lines * fh + 4 + 4 + row + 4 + scr->WBorBottom > scr->Height) lines--;
	wh = top + 4 + lines * fh + 4 + 4 + row + 4 + scr->WBorBottom;

	if (!(gad = CreateContext(&list))) return FALSE;
	memset(&ng, 0, sizeof(ng));
	ng.ng_VisualInfo = vi; ng.ng_TextAttr = scr->Font;
	ng.ng_LeftEdge = scr->WBorLeft + 4; ng.ng_TopEdge = top + 4;
	ng.ng_Width = ww - scr->WBorLeft - scr->WBorRight - 8; ng.ng_Height = lines * fh + 4;
	gad = CreateGadget(LISTVIEW_KIND, gad, &ng, GTLV_Labels, (ULONG)&x->b.list, GTLV_ReadOnly, TRUE, TAG_DONE);
	bw = GUI_BtnW(scr, go);
	ng.ng_TopEdge += lines * fh + 8; ng.ng_Height = row; ng.ng_Width = bw;
	ng.ng_GadgetText = (UBYTE *)go; ng.ng_GadgetID = G_GO;
	gad = CreateGadget(BUTTON_KIND, gad, &ng, TAG_DONE);
	ng.ng_LeftEdge = ww - scr->WBorRight - 4 - bw;
	ng.ng_GadgetText = (UBYTE *)no; ng.ng_GadgetID = G_CANCEL;
	gad = CreateGadget(BUTTON_KIND, gad, &ng, TAG_DONE);
	w = gad ? OpenWindowTags(NULL, WA_Left, (scr->Width - ww) / 2, WA_Top, (scr->Height - wh) / 2, WA_Width, ww, WA_Height, wh,
		WA_Title, (ULONG)"Erase this drive?", WA_Gadgets, (ULONG)list, WA_PubScreen, (ULONG)scr,
		WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_VANILLAKEY | IDCMP_REFRESHWINDOW | LISTVIEWIDCMP,
		WA_Flags, WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_CLOSEGADGET | WFLG_ACTIVATE | PV_REFRESH_FLAG, TAG_DONE) : NULL;
	if (w) {
		GT_RefreshWindow(w, NULL);
		while (on) {
			WaitPort(w->UserPort);
			while ((m = GT_GetIMsg(w->UserPort))) {
				ULONG c = m->Class;
				UWORD code = m->Code;
				APTR a = m->IAddress;
				GT_ReplyIMsg(m);
				if (c == IDCMP_CLOSEWINDOW || (c == IDCMP_VANILLAKEY && (code == 13 || code == 27))) on = FALSE;
				if (c == IDCMP_GADGETUP && ((struct Gadget *)a)->GadgetID == G_GO) yes = TRUE, on = FALSE;
				if (c == IDCMP_GADGETUP && ((struct Gadget *)a)->GadgetID == G_CANCEL) yes = FALSE, on = FALSE;
				if (c == IDCMP_REFRESHWINDOW) { GT_BeginRefresh(w); GT_EndRefresh(w, TRUE); }
			}
		}
		CloseWindow(w);
	}
	FreeGadgets(list);
	return yes;
}

static void say(void *ud, const char *line)
{
	struct Win *x = ud;
	hide(x);
	put(&x->a, x->w->RPort, line, strlen(line));
	show(x, &x->a);
}

static void pick(struct Win *x)
{
	struct FileRequester *fr;
	char path[256];
	if (!AslBase) { tell(x->w, "There is no asl.library: type the name of the file."); return; }
	fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest, ASLFR_Window, (ULONG)x->w, ASLFR_TitleText, (ULONG)"The file system's file", ASLFR_InitialDrawer, (ULONG)"L:", TAG_DONE);
	if (!fr) return;
	if (AslRequest(fr, NULL) && fr->fr_File && fr->fr_File[0] && strlen((char *)fr->fr_Drawer) < sizeof(path)) {
		strcpy(path, (char *)fr->fr_Drawer);
		if (AddPart((STRPTR)path, (STRPTR)fr->fr_File, sizeof(path)))
			GT_SetGadgetAttrs(x->g[G_FILE], x->w, NULL, GTST_String, (ULONG)path, TAG_DONE);
	}
	FreeAslRequest(fr);
}

BOOL PrepWin_Run(const char *devname, ULONG unit)
{
	struct Win *x = AllocVec(sizeof(*x), MEMF_PUBLIC | MEMF_CLEAR);
	struct BlockDev *bd = NULL;
	struct Screen *scr = NULL;
	struct Gadget *list = NULL, *gad;
	struct NewGadget ng;
	struct IntuiMessage *m;
	APTR vi = NULL;
	UWORD fh, cw, top, row, ww, wh, in, x0, lab, lines, y, half, bw;
	BOOL done = FALSE, on = TRUE;
	static const char *lb[] = { "File system", "System, MB", "Work, MB", "Name" };
	char title[60];

	if (!x) return FALSE;
	Prep_Defaults(&x->p);
	scr = LockPubScreen(NULL);
	bd = BlockDev_Open(devname, unit);
	if (!scr || !(vi = GetVisualInfoA(scr, NULL))) goto out;
	if (!bd) { tell(NULL, "The drive cannot be opened."); goto out; }

	fh = scr->Font->ta_YSize; cw = GUI_CharW(scr);
	top = scr->WBorTop + fh + 1; row = fh + 6;
	ww = GUI_FitW(scr, 74 * cw + 40);
	in = ww - scr->WBorLeft - scr->WBorRight - 8;
	x0 = scr->WBorLeft + 4;
	lab = GUI_TextW(scr, lb[0]) + 8;
	wh = top + 3 * (row + 2) + 4 + 4 + row + 4 + scr->WBorBottom;
	lines = scr->Height > wh + 4 * fh + 4 ? (scr->Height - wh - 4) / fh : 4;
	if (lines > 18) lines = 18;
	wh += lines * fh + 4;

	if (!(gad = CreateContext(&list))) goto out;
	memset(&ng, 0, sizeof(ng));
	ng.ng_VisualInfo = vi; ng.ng_TextAttr = scr->Font; ng.ng_Height = row; ng.ng_Flags = PLACETEXT_LEFT;
	y = top + 3;
	/* File system [cycle] [file] [Select...] */
	bw = GUI_BtnW(scr, "File...");
	half = GUI_TextW(scr, fsnames[0]) + 40;
	ng.ng_TopEdge = y; ng.ng_LeftEdge = x0 + lab; ng.ng_Width = half;
	ng.ng_GadgetText = (UBYTE *)lb[0]; ng.ng_GadgetID = G_TYPE;
	x->g[G_TYPE] = gad = CreateGadget(CYCLE_KIND, gad, &ng, GTCY_Labels, (ULONG)fsnames, TAG_DONE);
	ng.ng_LeftEdge += half + 6; ng.ng_Width = in - lab - half - 6 - bw - 4;
	ng.ng_GadgetText = NULL; ng.ng_GadgetID = G_FILE;
	x->g[G_FILE] = gad = CreateGadget(STRING_KIND, gad, &ng, GTST_MaxChars, 255, TAG_DONE);
	ng.ng_LeftEdge += ng.ng_Width + 4; ng.ng_Width = bw; ng.ng_Flags = PLACETEXT_IN;
	ng.ng_GadgetText = (UBYTE *)"File..."; ng.ng_GadgetID = G_PICK;
	x->g[G_PICK] = gad = CreateGadget(BUTTON_KIND, gad, &ng, TAG_DONE);
	/* System, MB [100] Name [System]     and the same for Work */
	for (half = 0; half < 2; half++) {
		y += row + 2;
		ng.ng_Flags = PLACETEXT_LEFT;
		ng.ng_TopEdge = y; ng.ng_LeftEdge = x0 + lab; ng.ng_Width = 10 * cw + 12;
		ng.ng_GadgetText = (UBYTE *)lb[1 + half]; ng.ng_GadgetID = half ? G_WORK : G_SYS;
		x->g[ng.ng_GadgetID] = gad = CreateGadget(STRING_KIND, gad, &ng, GTST_MaxChars, 9, TAG_DONE);
		ng.ng_LeftEdge += ng.ng_Width + GUI_TextW(scr, lb[3]) + 24; ng.ng_Width = 30 * cw + 12;
		if (ng.ng_LeftEdge + ng.ng_Width > x0 + in) ng.ng_Width = x0 + in - ng.ng_LeftEdge;
		ng.ng_GadgetText = (UBYTE *)lb[3]; ng.ng_GadgetID = half ? G_WORKVOL : G_SYSVOL;
		x->g[ng.ng_GadgetID] = gad = CreateGadget(STRING_KIND, gad, &ng, GTST_MaxChars, 30, GTST_String, (ULONG)(half ? x->p.work_vol : x->p.sys_vol), TAG_DONE);
	}
	y += row + 5;
	ng.ng_TopEdge = y; ng.ng_LeftEdge = x0; ng.ng_Width = in; ng.ng_Height = lines * fh + 4;
	ng.ng_GadgetText = NULL; ng.ng_GadgetID = G_LIST; ng.ng_Flags = 0;
	clear(&x->a);
	x->a.width = in - 30;
	x->g[G_LIST] = gad = CreateGadget(LISTVIEW_KIND, gad, &ng, GTLV_Labels, (ULONG)&x->a.list, GTLV_ReadOnly, TRUE, TAG_DONE);
	y += lines * fh + 4 + 4;
	bw = GUI_BtnW(scr, "Install...");
	ng.ng_TopEdge = y; ng.ng_Height = row; ng.ng_Width = bw; ng.ng_Flags = PLACETEXT_IN;
	ng.ng_GadgetText = (UBYTE *)"Install..."; ng.ng_GadgetID = G_GO;
	x->g[G_GO] = gad = CreateGadget(BUTTON_KIND, gad, &ng, GA_Disabled, TRUE, TAG_DONE);
	ng.ng_LeftEdge = x0 + in - bw;
	ng.ng_GadgetText = (UBYTE *)"Cancel"; ng.ng_GadgetID = G_CANCEL;
	x->g[G_CANCEL] = gad = CreateGadget(BUTTON_KIND, gad, &ng, TAG_DONE);
	if (!gad) goto out;
	snprintf(title, sizeof(title), "Install on %.30s unit %lu", devname, (unsigned long)unit);
	x->w = OpenWindowTags(NULL, WA_Left, (scr->Width - ww) / 2, WA_Top, (scr->Height - wh) / 2, WA_Width, ww, WA_Height, wh,
		WA_Title, (ULONG)title, WA_Gadgets, (ULONG)list, WA_PubScreen, (ULONG)scr,
		WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_VANILLAKEY | IDCMP_REFRESHWINDOW | LISTVIEWIDCMP | STRINGIDCMP | CYCLEIDCMP | BUTTONIDCMP,
		WA_Flags, WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_CLOSEGADGET | WFLG_ACTIVATE | PV_REFRESH_FLAG, TAG_DONE);
	if (!x->w) goto out;
	GT_RefreshWindow(x->w, NULL);
	plan(x, bd);

	while (on) {
		WaitPort(x->w->UserPort);
		while (on && (m = GT_GetIMsg(x->w->UserPort))) {
			ULONG c = m->Class;
			UWORD code = m->Code;
			struct Gadget *a = (struct Gadget *)m->IAddress;
			GT_ReplyIMsg(m);
			if (c == IDCMP_CLOSEWINDOW || (c == IDCMP_VANILLAKEY && code == 27)) on = FALSE;
			if (c == IDCMP_REFRESHWINDOW) { GT_BeginRefresh(x->w); GT_EndRefresh(x->w, TRUE); }
			if (c != IDCMP_GADGETUP) continue;
			switch (a->GadgetID) {
			case G_CANCEL: on = FALSE; break;
			case G_TYPE:
				x->p.dos_type = fstypes[code < 6 ? code : 0];
				GT_SetGadgetAttrs(x->g[G_FILE], x->w, NULL, GTST_String, (ULONG)"", TAG_DONE);        /* it was for the other one */
				plan(x, bd);
				break;
			case G_PICK: pick(x); /* and */
			case G_FILE: case G_SYS: case G_SYSVOL: case G_WORK: case G_WORKVOL: plan(x, bd); break;
			case G_GO:
				plan(x, bd);            /* a field may have been left without Return */
				if (!x->ready || !ask(x, scr, vi)) break;
				hide(x); clear(&x->a); show(x, &x->a);
				SetWindowPointer_(x->w, TRUE);
				done = Prep_Run(&x->p, say, x);
				SetWindowPointer_(x->w, FALSE);
				if (done) tell(x->w, x->p.live ? "The drive is ready and can be used now.\n\nCopy a system to the first partition to start from it." :
					"The drive is ready.\nRestart the machine to use it.\n\nCopy a system to the first partition to start from it.");
				else tell(x->w, x->p.why);
				on = FALSE;
				break;
			}
		}
	}
out:
	if (x->w) CloseWindow(x->w);
	if (list) FreeGadgets(list);
	if (vi) FreeVisualInfo(vi);
	if (scr) UnlockPubScreen(NULL, scr);
	Prep_Free(&x->p);
	if (bd) BlockDev_Close(bd);
	FreeVec(x);
	return done;
}
