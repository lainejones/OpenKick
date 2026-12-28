/* SPDX-License-Identifier: MPL-2.0 */
/* gui.c - the window: GadTools, from AmigaOS 2.04 on, 640x200 is enough. What it shows is a recipe; everything it does is a call into build.c,
   recipe.c and output.c */
#include <stdlib.h>
#include <string.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <libraries/asl.h>
#include <libraries/gadtools.h>
#include <workbench/startup.h>
#include <proto/asl.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include "rm.h"

/* opened here, not by the startup code: the command line runs without them */
struct IntuitionBase *IntuitionBase = NULL;
struct GfxBase *GfxBase = NULL;
struct Library *GadToolsBase = NULL;
struct Library *AslBase = NULL;

enum { G_MACHINE = 1, G_CPU, G_OPEN, G_SAVE, G_ROM, G_ROMASK, G_ROMHERE, G_PARTS, G_PARTSASK, G_LIST, G_USE, G_PACKED, G_HALF, G_ADD, G_FIT, G_NAME, G_OUT,
	G_CHECK, G_WRITE, G_LOG, G_COUNT };
#define TITLE "OpenKick ROM maker"
#define LOGLINES 150

static struct Screen *scr;
static struct Window *win;
static APTR vi;
static struct TextAttr font;
static struct TextFont *tf;
static struct Gadget *glist, *g[G_COUNT];
static int fx, fy, gh, step;                                    /* letter, height of a gadget, from one row to the next */
static int bars_y, head_y, note_y, min_h;

static struct Recipe re;
static struct Build *b;
static int picked = -1;
static struct List rows, logs;
static struct Line { struct Node n; char text[110]; } rowline[MAXROWS], logline[LOGLINES];
static int nlog, columns;

static void list_init(struct List *l)
{
	l->lh_Head = (struct Node *)&l->lh_Tail;
	l->lh_Tail = 0;
	l->lh_TailPred = (struct Node *)&l->lh_Head;
}

/* ---- messages */

static void log_attach(void)
{
	int n = 0, seen = g[G_LOG] ? (g[G_LOG]->Height - 4) / fy : 0;
	struct Node *x;

	for (x = logs.lh_Head; x->ln_Succ; x = x->ln_Succ)
		n++;
	if (win && g[G_LOG])
		GT_SetGadgetAttrs(g[G_LOG], win, 0, GTLV_Labels, (ULONG)&logs, GTLV_Top, n > seen ? n - seen : 0, TAG_END);
}

static void log_detach(void)
{
	if (win && g[G_LOG])
		GT_SetGadgetAttrs(g[G_LOG], win, 0, GTLV_Labels, ~0, TAG_END);
}

static void tell(int level, const char *text)                   /* broken into lines where it does not fit */
{
	static char t[TEXTLEN + 40];
	char *p = t;

	fmt(t, sizeof(t), "%s%s%s", level == NOTE ? "" : level_name[level], level == NOTE ? "" : ": ", text);
	log_detach();
	while (*p) {
		int n = strlen(p), w = columns < 30 ? 30 : columns > 105 ? 105 : columns, in = p == t ? 0 : 2;
		struct Line *l;

		if (n > w - in) {
			for (n = w - in; n > w / 2 && p[n] != ' '; n--)
				;
			if (p[n] != ' ')
				n = w - in;
		}
		if (nlog < LOGLINES)
			l = logline + nlog++;
		else
			l = (struct Line *)RemHead(&logs);
		l->n.ln_Name = l->text;
		memcpy(l->text, "  ", in);
		memcpy(l->text + in, p, n);
		l->text[in + n] = 0;
		AddTail(&logs, &l->n);
		p += n;
		while (*p == ' ')
			p++;
	}
	log_attach();
}

static void tell_error(void) { tell(ERROR, rm_err); }

static void log_clear(void)
{
	log_detach();
	list_init(&logs);
	nlog = 0;
	log_attach();
}

static int ask_yes(const char *text, const char *gads)
{
	struct EasyStruct e = {sizeof(e), 0, (UBYTE *)TITLE, (UBYTE *)text, (UBYTE *)gads};

	return EasyRequestArgs(win, &e, 0, 0);
}

static struct Requester blocker;
static int is_busy;

static void busy(int on)                                        /* no clicks while it works */
{
	if (on == is_busy)
		return;
	is_busy = on;
	if (on) {
		InitRequester(&blocker);
		Request(&blocker, win);
		if (IntuitionBase->LibNode.lib_Version >= 39)
			SetWindowPointer(win, WA_BusyPointer, TRUE, TAG_END);
	} else {
		if (IntuitionBase->LibNode.lib_Version >= 39)
			SetWindowPointer(win, TAG_END);
		EndRequest(&blocker, win);
	}
}

/* ---- asking for files. path: where it begins, and the answer */

enum { ASK_FILE, ASK_SAVE, ASK_DRAWER };

static int ask_file(int how, const char *title, char *path)
{
	static char dir[PATHLEN], file[PATHLEN];
	struct FileRequester *fr;
	int ok = 0;

	if (!AslBase && !(AslBase = OpenLibrary("asl.library", 37))) {
		tell(ERROR, "there is no asl.library: type the path");
		return 0;
	}
	if (how == ASK_DRAWER) {
		strcpy(dir, path);
		file[0] = 0;
	} else {
		path_drawer(path, dir);
		strcpy(file, path_file(path));
	}
	busy(1);
	fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_Window, (ULONG)win, ASLFR_TitleText, (ULONG)title, ASLFR_InitialDrawer, (ULONG)dir,
		ASLFR_InitialFile, (ULONG)file, ASLFR_DoSaveMode, how == ASK_SAVE, ASLFR_DrawersOnly, how == ASK_DRAWER, ASLFR_RejectIcons, TRUE, TAG_END);
	if (fr && AslRequest(fr, 0)) {
		strcpy(dir, "");
		fmt(path, PATHLEN, "%s", (char *)fr->fr_Drawer);
		if (how != ASK_DRAWER && fr->fr_File[0])
			path_add(path, (char *)fr->fr_File);
		ok = how == ASK_DRAWER || fr->fr_File[0];
		if (!path[0])
			ok = 0;
		if (ok && path_full(path, dir))
			strcpy(path, dir);
	}
	if (fr)
		FreeAslRequest(fr);
	busy(0);
	return ok;
}

/* ---- drawing */

static void put(int x, int y, const char *t, int width)         /* width in letters, filled up */
{
	static char line[130];
	int max = (win->Width - win->BorderRight - x) / fx;

	if (width > max)
		width = max;
	if (width > 128)
		width = 128;
	if (width <= 0)
		return;
	fmt(line, sizeof(line), "%-128s", t);
	SetAPen(win->RPort, 1);
	SetBPen(win->RPort, 0);
	SetDrMd(win->RPort, JAM2);
	Move(win->RPort, x, y + tf->tf_Baseline);
	Text(win->RPort, line, width);
}

static void draw_bars(void)
{
	static U8 half[MAXROWS];
	int left[2] = {0, 0}, i, x, w, len, used, total, all = win->Width - win->BorderLeft - win->BorderRight - 12, ok = b && build_halves(b, half, left);
	struct RastPort *rp = win->RPort;
	char t[24];

	for (i = 0; i < 2; i++) {
		x = win->BorderLeft + 6 + i * (all / 2 + 4);
		put(x, bars_y, i ? "Upper" : "Lower", 5);
		len = all / 2 - 4 - (6 + 14) * fx;
		total = i ? HALF - FOOTER - SPLIT_HDR : HALF;
		used = !ok ? 0 : left[i] < 0 ? len : (total - left[i]) / 64 * len / (total / 64);
		w = x + 6 * fx;
		SetDrMd(rp, JAM1);
		SetAPen(rp, 1);
		Move(rp, w - 1, bars_y - 1);
		Draw(rp, w + len, bars_y - 1);
		Draw(rp, w + len, bars_y + fy);
		Draw(rp, w - 1, bars_y + fy);
		Draw(rp, w - 1, bars_y - 1);
		if (used > 0) {
			SetAPen(rp, ok && left[i] < 0 ? 1 : 3);
			RectFill(rp, w, bars_y, w + used - 1, bars_y + fy - 1);
		}
		if (used < len) {
			SetAPen(rp, 0);
			RectFill(rp, w + used, bars_y, w + len - 1, bars_y + fy - 1);
		}
		if (ok)
			fmt(t, sizeof(t), left[i] < 0 ? "%,7d over" : "%,7d free", left[i] < 0 ? -left[i] : left[i]);
		else
			t[0] = 0;
		put(w + len + 6, bars_y, t, i ? 16 : 13 + (left[0] < 0));
	}
}

static const char row_format[] = "%-20s %-8s %-6s %-5s %7s %7s %7s";
static const char *const use_text[] = {"3.1", "ours", "own file", "left out"};

static void draw_note(void)                                     /* one line about the selected module */
{
	static char t[200];
	struct Row *r = b && picked >= 0 ? b->rows + picked : 0;
	const struct Ours *o = r ? ours(r->name, b->machine, b->cpu) : 0;
	int i;

	t[0] = 0;
	if (!r)
		strcpy(t, b ? "Select a module to change it." : "");
	else if (r->use == USE_FILE)
		fmt(t, sizeof(t), "%s: %s", r->name, r->file ? r->file : "?");
	else if (r->use == USE_OURS && o)
		fmt(t, sizeof(t), "%s: %s%s%s", r->name, o->file, o->remark[0] ? ", " : "", o->remark);
	else {
		for (i = 0; spare_table[i][0] && strcmp(spare_table[i][0], r->name); i++)
			;
		fmt(t, sizeof(t), "%s%s%s", r->name, r->item ? ", in the ROM " : "", r->item ? r->item->name : "");
		if (r->use == USE_OUT && spare_table[i][0] && spare_table[i][1][0])
			fmt(t, sizeof(t), "%s: %s", r->name, spare_table[i][1]);
	}
	put(win->BorderLeft + 6, note_y, t, 128);
}

static void draw_head(void)
{
	static char t[110];

	fmt(t, sizeof(t), row_format, "Module", "In ROM", "Packed", "Half", b && b->rom ? "3.1" : "", "Ours", "Takes");
	put(win->BorderLeft + 6 + 4, head_y, t, 66);
}

static void draw(void)
{
	draw_head();
	draw_bars();
	draw_note();
}

/* ---- the gadgets show what the build says */

static const char *use_labels[] = {"3.1's", "Ours", "Left out", "Own file", 0};
static const U8 use_order[] = {USE_31, USE_OURS, USE_OUT, USE_FILE};    /* the button's order; its own inverse */

static void show_edit(void)
{
	struct Row *r = b && picked >= 0 && picked < b->nrows ? b->rows + picked : 0;
	static U8 half[MAXROWS];
	int left[2], up = 0;

	if (r && build_halves(b, half, left) && half[picked] < 2)
		up = half[picked];
	GT_SetGadgetAttrs(g[G_USE], win, 0, GTCY_Active, use_order[r ? r->use : USE_OURS], GA_Disabled, !r, TAG_END);
	GT_SetGadgetAttrs(g[G_PACKED], win, 0, GTCB_Checked, r && r->packed, GA_Disabled, !r || r->use == USE_OUT, TAG_END);
	GT_SetGadgetAttrs(g[G_HALF], win, 0, GTCY_Active, up, GA_Disabled, !r || r->use == USE_OUT || !strcmp(r->name, "exec"), TAG_END);
	draw_note();
}

static void refresh(void)
{
	static U8 half[MAXROWS];
	static char num[3][16];
	int i, left[2], ok = 0;

	GT_SetGadgetAttrs(g[G_LIST], win, 0, GTLV_Labels, ~0, TAG_END);
	list_init(&rows);
	busy(1);
	if (b && !(ok = build_halves(b, half, left)))
		tell_error();
	for (i = 0; b && i < b->nrows; i++) {
		struct Row *r = b->rows + i;
		struct Code *c;

		num[0][0] = num[1][0] = num[2][0] = 0;
		if (r->item && b->rom)
			fmt(num[0], 16, "%,d", r->old.n);
		if (ours(r->name, b->machine, b->cpu)) {
			c = row_plain(b, r, USE_OURS);
			fmt(num[1], 16, c ? "%,d" : "missing", c ? c->n : 0);
		}
		if (r->use != USE_OUT) {
			c = row_code(b, r);
			fmt(num[2], 16, c ? "%,d" : "?", c ? c->n : 0);
		}
		fmt(rowline[i].text, sizeof(rowline[i].text), row_format, r->name, use_text[r->use], r->packed && r->use != USE_OUT ? "yes" : "",
		    ok && half[i] < 2 ? half_name[half[i]] : "", num[0], num[1], num[2]);
		rowline[i].n.ln_Name = rowline[i].text;
		AddTail(&rows, &rowline[i].n);
	}
	if (!b || picked >= b->nrows)
		picked = -1;
	GT_SetGadgetAttrs(g[G_LIST], win, 0, GTLV_Labels, (ULONG)&rows, GTLV_Selected, picked < 0 ? ~0 : picked, TAG_END);
	busy(0);
	draw_head();
	draw_bars();
	show_edit();
}

static void show_top(void)
{
	GT_SetGadgetAttrs(g[G_MACHINE], win, 0, GTCY_Active, re.machine, TAG_END);
	GT_SetGadgetAttrs(g[G_CPU], win, 0, GTCY_Active, re.cpu, TAG_END);
	GT_SetGadgetAttrs(g[G_ROM], win, 0, GTST_String, (ULONG)(b ? b->rompath : re.rom), TAG_END);
	GT_SetGadgetAttrs(g[G_PARTS], win, 0, GTST_String, (ULONG)(b ? b->parts : re.parts), TAG_END);
	GT_SetGadgetAttrs(g[G_NAME], win, 0, GTST_String, (ULONG)re.name, TAG_END);
}

/* ---- window */

static const char *half_labels[] = {"Lower", "Upper", 0};
static const char *machine_labels[MACHINES + 1], *cpu_labels[CPUS + 1];

static struct Gadget *last;

static void gad(int id, int kind, int x, int y, int w, int h, const char *text, int place, ULONG tag, ULONG value, ULONG tag2, ULONG value2)
{
	struct NewGadget ng;

	memset(&ng, 0, sizeof(ng));
	ng.ng_LeftEdge = x;
	ng.ng_TopEdge = y;
	ng.ng_Width = w;
	ng.ng_Height = h;
	ng.ng_GadgetText = (UBYTE *)text;
	ng.ng_TextAttr = &font;
	ng.ng_GadgetID = id;
	ng.ng_Flags = place;
	ng.ng_VisualInfo = vi;
	last = CreateGadget(kind, last, &ng, GT_Underscore, '_', tag ? tag : TAG_IGNORE, value, tag2 ? tag2 : TAG_IGNORE, value2, TAG_END);
	if (id < G_COUNT && id > 0)
		g[id] = last;
}

#define BUTTON(id, x, y, w, t) gad(id, BUTTON_KIND, x, y, w, gh, t, PLACETEXT_IN, 0, 0, 0, 0)

/* for a window of this inner size; 0: no memory. *need: the height below which it does not fit */
static int make_gadgets(int left, int top, int w, int h, int *need)
{
	int x0 = left + 6, x1 = left + w - 6, y = top + 4, bw = 11 * fx, x, free_h, list_h, log_h;

	memset(g, 0, sizeof(g));
	glist = 0;
	if (!(last = CreateContext(&glist)))
		return 0;
	gad(G_MACHINE, CYCLE_KIND, x0 + 8 * fx, y, 21 * fx, gh, "Machine", PLACETEXT_LEFT, GTCY_Labels, (ULONG)machine_labels, GTCY_Active, re.machine);
	gad(G_CPU, CYCLE_KIND, x0 + 30 * fx, y, 19 * fx, gh, 0, 0, GTCY_Labels, (ULONG)cpu_labels, GTCY_Active, re.cpu);
	BUTTON(G_OPEN, x1 - 2 * bw - 4, y, bw, "_Open...");
	BUTTON(G_SAVE, x1 - bw, y, bw, "_Save...");
	y += step;
	gad(G_ROM, STRING_KIND, x0 + 8 * fx, y, x1 - 2 * bw - 8 - x0 - 8 * fx, gh, "Old ROM", PLACETEXT_LEFT, GTST_MaxChars, PATHLEN - 1, GTST_String, (ULONG)(b ? b->rompath : re.rom));
	BUTTON(G_ROMASK, x1 - 2 * bw - 4, y, bw, "Choose...");
	BUTTON(G_ROMHERE, x1 - bw, y, bw, "This Amiga");
	y += step;
	gad(G_PARTS, STRING_KIND, x0 + 8 * fx, y, x1 - bw - 4 - x0 - 8 * fx, gh, "Modules", PLACETEXT_LEFT, GTST_MaxChars, PATHLEN - 1, GTST_String, (ULONG)(b ? b->parts : re.parts));
	BUTTON(G_PARTSASK, x1 - bw, y, bw, "Choose...");
	y += step + 1;
	bars_y = y;
	y += fy + 3;
	head_y = y;
	y += fy + 1;
	free_h = top + h - 3 - y - (fy + 3) - 2 * step - 2;
	*need = h - free_h + 7 * fy + 8;                        /* four modules and three messages at least */
	if (free_h < 7 * fy + 8)
		return 1;
	log_h = free_h / 3 / fy * fy + 4;
	if (log_h < 3 * fy + 4)
		log_h = 3 * fy + 4;
	list_h = (free_h - log_h - 4) / fy * fy + 4;
	gad(G_LIST, LISTVIEW_KIND, x0, y, x1 - x0, list_h, 0, 0, GTLV_ShowSelected, 0, 0, 0);
	y += list_h + 2;
	note_y = y;
	y += fy + 1;
	x = x0 + 4 * fx;
	gad(G_USE, CYCLE_KIND, x, y, 14 * fx, gh, "Use", PLACETEXT_LEFT, GTCY_Labels, (ULONG)use_labels, GA_Disabled, TRUE);
	x += 22 * fx;
	gad(G_PACKED, CHECKBOX_KIND, x, y, 26, 11, "Packed", PLACETEXT_LEFT, GA_Disabled, TRUE, GadToolsBase->lib_Version >= 39 ? GTCB_Scaled : 0, FALSE);
	x += 26 + 6 * fx;
	gad(G_HALF, CYCLE_KIND, x, y, 10 * fx, gh, "Half", PLACETEXT_LEFT, GTCY_Labels, (ULONG)half_labels, GA_Disabled, TRUE);
	BUTTON(G_ADD, x1 - 13 * fx - 4 - 8 * fx, y, 8 * fx, "_Add...");
	BUTTON(G_FIT, x1 - 13 * fx, y, 13 * fx, "Make it _fit");
	y += step;
	gad(G_NAME, STRING_KIND, x0 + 5 * fx, y, x1 - 3 * bw - 12 - x0 - 5 * fx, gh, "Name", PLACETEXT_LEFT, GTST_MaxChars, 24, GTST_String, (ULONG)re.name);
	BUTTON(G_OUT, x1 - 3 * bw - 8, y, bw, "O_utput...");
	BUTTON(G_CHECK, x1 - 2 * bw - 4, y, bw, "_Check");
	BUTTON(G_WRITE, x1 - bw, y, bw, "_Write...");
	y += step;
	gad(G_LOG, LISTVIEW_KIND, x0, y, x1 - x0, log_h, 0, 0, GTLV_ReadOnly, TRUE, GTLV_Labels, (ULONG)&logs);
	columns = (x1 - x0 - 16 - 10) / fx;
	return last != 0;
}

static void drop_gadgets(void)
{
	if (glist) {
		if (win)
			RemoveGList(win, glist, -1);
		FreeGadgets(glist);
		glist = 0;
	}
}

static void rebuild(void)                                       /* after a change of size */
{
	int need, w = win->Width - win->BorderLeft - win->BorderRight, h = win->Height - win->BorderTop - win->BorderBottom;

	drop_gadgets();
	SetAPen(win->RPort, 0);
	SetDrMd(win->RPort, JAM1);
	RectFill(win->RPort, win->BorderLeft, win->BorderTop, win->Width - win->BorderRight - 1, win->Height - win->BorderBottom - 1);
	if (!make_gadgets(win->BorderLeft, win->BorderTop, w, h, &need) || !g[G_LOG]) {
		fail("not enough memory for the window");
		return;
	}
	AddGList(win, glist, ~0, -1, 0);
	RefreshGList(glist, win, 0, -1);
	GT_RefreshWindow(win, 0);
	RefreshWindowFrame(win);
	draw();
	refresh();
	log_attach();
}

static int use_font(struct TextAttr *a)
{
	int w, need = 0, top, i;

	if (tf)
		CloseFont(tf);
	font = *a;
	if (!(tf = OpenFont(&font)) || tf->tf_Flags & FPF_PROPORTIONAL)
		return 0;
	fx = tf->tf_XSize;
	fy = tf->tf_YSize;
	gh = fy + 4 < 12 ? 12 : fy + 4;
	step = gh + 2;
	top = scr->WBorTop + scr->Font->ta_YSize + 1;
	w = 75 * fx;
	i = make_gadgets(4, top, w - 24, 400, &need);
	drop_gadgets();
	min_h = need + top + 12;
	return i && w <= scr->Width && min_h <= scr->Height;
}

static int open_window(void)
{
	static struct TextAttr topaz = {"topaz.font", 8, 0, FPF_ROMFONT};
	struct TextAttr sys;
	int h, i;

	if (!(scr = LockPubScreen(0)) || !(vi = GetVisualInfo(scr, TAG_END)))
		return fail("no screen");
	for (i = 0; i < MACHINES; i++)
		machine_labels[i] = machine_title[i];
	for (i = 0; i < CPUS; i++)
		cpu_labels[i] = cpu_title[i];
	sys.ta_Name = GfxBase->DefaultFont->tf_Message.mn_Node.ln_Name;
	sys.ta_YSize = GfxBase->DefaultFont->tf_YSize;
	sys.ta_Style = GfxBase->DefaultFont->tf_Style;
	sys.ta_Flags = GfxBase->DefaultFont->tf_Flags;
	if (!use_font(&sys) && !use_font(&topaz))
		return fail("the screen is too small: %dx%d needed", 75 * fx, min_h);
	h = min_h + 20 * fy;
	if (h > scr->Height - scr->BarHeight - 1)
		h = scr->Height - scr->BarHeight - 1;
	if (h < min_h)
		h = min_h;
	win = OpenWindowTags(0, WA_PubScreen, (ULONG)scr, WA_Title, (ULONG)TITLE, WA_Left, 0, WA_Top, scr->Height - h > scr->BarHeight ? scr->BarHeight + 1 : 0,
		WA_Width, 79 * fx > scr->Width ? scr->Width : 79 * fx, WA_Height, h, WA_MinWidth, 75 * fx, WA_MinHeight, min_h, WA_MaxWidth, ~0, WA_MaxHeight, ~0,
		WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_SizeGadget, TRUE, WA_SizeBBottom, TRUE, WA_Activate, TRUE,
		WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_NEWSIZE | IDCMP_VANILLAKEY | LISTVIEWIDCMP | CYCLEIDCMP | CHECKBOXIDCMP | STRINGIDCMP | BUTTONIDCMP,
		TAG_END);
	if (!win)
		return fail("cannot open the window");
	SetFont(win->RPort, tf);
	return 1;
}

/* ---- recipe and files */

static void take_name(void)                                     /* what stands in the text fields */
{
	fmt(re.name, sizeof(re.name), "%s", (char *)((struct StringInfo *)g[G_NAME]->SpecialInfo)->Buffer);
}

/* build again from re. rom, parts: instead of the recipe's; rom "" = this Amiga's own */
static void load(const char *rom, const char *parts, int fit)
{
	struct Row *moved[3];

	busy(1);
	build_close(b);
	b = build_open(&re, rom, parts);
	if (b && fit)
		if (build_fit(b, moved) == -1) {
			struct Row *r = build_row(b, "icon.library");

			if (r) {
				r->packed = 1;
				if (build_fit(b, moved) < 0)
					r->packed = 0;
				else
					tell(NOTE, "icon.library packed, so that it fits");
			}
		}
	busy(0);
	if (b) {
		static char t[120];

		if (!b->rom)
			strcpy(t, "every module is ours, no old Kickstart ROM is needed");
		else
			fmt(t, sizeof(t), "%s%s: %d modules", b->known->title, b->rompath[0] ? "" : ", this Amiga's own", b->known->count);
		tell(NOTE, t);
	} else
		tell_error();
	show_top();
	refresh();
}

static void fresh(int machine, int cpu)
{
	static char parts[PATHLEN];

	parts[0] = 0;
	strcpy(parts, b ? b->parts : re.parts);
	recipe_free(&re);
	recipe_new(&re, machine, cpu);
	strcpy(re.parts, parts);
	picked = -1;
	load(0, 0, 1);
}

static void keep(void)                                          /* the build's choices into re */
{
	take_name();
	if (b)
		build_recipe(b, &re);
}

static void open_recipe(const char *path, const char *rom, const char *parts)
{
	static struct Recipe r;

	if (!recipe_read(path, &r)) {
		tell_error();
		return;
	}
	recipe_free(&re);
	re = r;
	memset(&r, 0, sizeof(r));
	picked = -1;
	load(rom, parts, 0);
}

static void take_rom(const char *path)
{
	static char p[PATHLEN];
	int m;

	strcpy(p, path);
	log_clear();
	busy(1);
	m = rom_machine(p);
	busy(0);
	if (m < 0) {
		tell_error();
		return;
	}
	if (b && m == re.machine) {                             /* the choices stay */
		keep();
		load(p, 0, 0);
	} else {                                                /* the ROM decides */
		int cpu = re.cpu;
		static char parts[PATHLEN];

		strcpy(parts, b ? b->parts : re.parts);
		recipe_free(&re);
		recipe_new(&re, m, cpu);
		strcpy(re.parts, parts);
		load(p, 0, 1);
	}
}

/* ---- the window with the outputs */

enum { O_ON = 100, O_SIZE = 120, O_LOW = 140, O_TWICE, O_SWAP, O_SPLIT, O_OK };

static void outputs(void)
{
	static const char *sizes[] = {"512 KB", "1 MB", 0}, *lows[] = {"the image again", "empty ($FF)", "own file...", 0};
	static struct ROut o[8];
	static char on[8], lowfile[PATHLEN];
	struct Gadget *list = 0, *lowg, *keepg[G_COUNT];
	struct Window *w = 0;
	struct IntuiMessage *m;
	int i, k, y, x0, width = 74 * fx, low = LOW_COPY, twice = 1, done = 0, top = scr->WBorTop + scr->Font->ta_YSize + 1, n = format_count, height;

	take_name();
	memset(o, 0, sizeof(o));
	memset(on, 0, sizeof(on));
	lowfile[0] = 0;
	for (i = 0; i < n; i++)
		o[i].size = 512;
	for (i = 0; i < re.nouts; i++) {
		k = re.outs[i].format;
		o[k] = re.outs[i];
		on[k] = 1;
		if (o[k].size == 1024) {
			low = o[k].low;
			if (o[k].lowfile)
				strcpy(lowfile, o[k].lowfile);
		}
		if (!strcmp(formats[k].name, "eproms"))
			twice = o[k].twice != 0;
	}
	memcpy(keepg, g, sizeof(g));
	last = CreateContext(&list);
	x0 = 4 + 6;
	y = top + 4;
	for (i = 0; i < n; i++, y += step) {
		gad(O_ON + i, CHECKBOX_KIND, x0, y, 26, 11, formats[i].title, PLACETEXT_RIGHT, GTCB_Checked, on[i], 0, 0);
		if (formats[i].mega)
			gad(O_SIZE + i, CYCLE_KIND, width - 6 - 11 * fx, y, 11 * fx, gh, 0, 0, GTCY_Labels, (ULONG)sizes, GTCY_Active, o[i].size == 1024);
	}
	y += 3;
	gad(O_TWICE, CHECKBOX_KIND, x0, y, 26, 11, "Two EPROMs: each half twice, fills a 27C400", PLACETEXT_RIGHT, GTCB_Checked, twice, 0, 0);
	y += step;
	i = n - 1;                                              /* custom is the last one */
	gad(O_SWAP, CHECKBOX_KIND, x0, y, 26, 11, "Own choice: bytes swapped", PLACETEXT_RIGHT, GTCB_Checked, o[i].swap, 0, 0);
	gad(O_SPLIT, CHECKBOX_KIND, x0 + 36 * fx, y, 26, 11, "high and low half", PLACETEXT_RIGHT, GTCB_Checked, o[i].split, 0, 0);
	y += step;
	gad(O_LOW, CYCLE_KIND, x0 + 38 * fx, y, 20 * fx, gh, "1 MB: in front of the image ($E00000)", PLACETEXT_LEFT, GTCY_Labels, (ULONG)lows, GTCY_Active, low);
	lowg = last;
	gad(O_OK, BUTTON_KIND, width - 6 - 11 * fx, y, 11 * fx, gh, "_OK", PLACETEXT_IN, 0, 0, 0, 0);
	height = y + step + 4;
	memcpy(g, keepg, sizeof(g));
	busy(1);
	if (last)
		w = OpenWindowTags(0, WA_PubScreen, (ULONG)scr, WA_Title, (ULONG)"What to write", WA_Left, win->LeftEdge,
			WA_Top, win->TopEdge + 20 + height > scr->Height ? scr->Height - height : win->TopEdge + 20, WA_Width, width, WA_Height, height,
			WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_Activate, TRUE, WA_Gadgets, (ULONG)list,
			WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_VANILLAKEY | CYCLEIDCMP | CHECKBOXIDCMP | BUTTONIDCMP, TAG_END);
	if (!w) {
		busy(0);
		FreeGadgets(list);
		tell(ERROR, "cannot open the window for the outputs");
		return;
	}
	GT_RefreshWindow(w, 0);
	while (!done) {
		WaitPort(w->UserPort);
		while (!done && (m = GT_GetIMsg(w->UserPort))) {
			ULONG class = m->Class, code = m->Code;
			struct Gadget *x = m->IAddress;

			GT_ReplyIMsg(m);
			if (class == IDCMP_REFRESHWINDOW) {
				GT_BeginRefresh(w);
				GT_EndRefresh(w, TRUE);
			} else if (class == IDCMP_CLOSEWINDOW || (class == IDCMP_VANILLAKEY && (code == 'o' || code == 27 || code == 13)))
				done = 1;
			else if (class == IDCMP_GADGETUP) {
				int id = x->GadgetID, checked = !!(x->Flags & GFLG_SELECTED);

				if (id == O_OK) done = 1;
				else if (id == O_TWICE) twice = checked;
				else if (id == O_SWAP) o[n - 1].swap = checked;
				else if (id == O_SPLIT) o[n - 1].split = checked;
				else if (id == O_LOW) {
					low = code;
					if (low == LOW_FILE) {
						struct Window *mine = win;

						win = w;                /* the requester belongs to this window */
						is_busy = 0;
						i = ask_file(ASK_FILE, "512 KB for $E00000-$E7FFFF", lowfile);
						win = mine;
						is_busy = 1;
						if (!i) {
							low = LOW_COPY;
							GT_SetGadgetAttrs(lowg, w, 0, GTCY_Active, 0, TAG_END);
						}
					}
				} else if (id >= O_SIZE) o[id - O_SIZE].size = code ? 1024 : 512;
				else if (id >= O_ON) on[id - O_ON] = checked;
			}
		}
	}
	CloseWindow(w);
	FreeGadgets(list);
	busy(0);
	for (i = 0; i < re.nouts; i++)
		free(re.outs[i].lowfile);
	for (i = re.nouts = 0; i < n; i++)
		if (on[i]) {
			struct ROut *t = re.outs + re.nouts++;

			*t = o[i];
			t->format = i;
			t->lowfile = 0;
			t->low = LOW_COPY;
			if (t->size == 1024) {
				t->low = low;
				if (low == LOW_FILE)
					t->lowfile = copy_text(lowfile);
			}
			t->twice = !strcmp(formats[i].name, "eproms") && !twice ? 0 : -1;
		}
	if (!re.nouts)
		tell(WARNING, "nothing is chosen that could be written");
}

/* ---- modules */

static struct Row *chosen(void) { return b && picked >= 0 && picked < b->nrows ? b->rows + picked : 0; }

static int file_use(struct Row *r)
{
	static char path[PATHLEN];
	char *old = r->file;
	int was = r->use;

	strcpy(path, r->file ? r->file : b->parts);
	if (!r->file)
		path_add(path, "");
	if (!ask_file(ASK_FILE, "The module, an executable with one hunk", path) || !(r->file = copy_text(path))) {
		r->file = old;
		return 0;
	}
	r->use = USE_FILE;
	if (row_plain(b, r, USE_FILE)) {
		free(old);
		return 1;
	}
	tell_error();
	free(r->file);
	r->file = old;
	r->use = was;
	return 0;
}

static void change_use(int at)                                  /* what a module cannot be is passed over, also a file that is not chosen */
{
	struct Row *r = chosen();
	int i;

	for (i = 0; r && i < 4; i++, at = (at + 1) & 3) {
		int use = use_order[at];

		if ((use == USE_31 && (!r->item || !b->rom)) || (use == USE_OURS && !ours(r->name, b->machine, b->cpu)) || (use == USE_OUT && !strcmp(r->name, "exec")))
			continue;
		if (use == USE_FILE && !file_use(r))
			continue;
		r->use = use;
		break;
	}
	refresh();
}

static void change_packed(int on)
{
	static char t[200];
	struct Row *r = chosen();
	const char *why;

	if (!r)
		return;
	r->packed = 0;
	if (on) {
		if (!row_why_not(b, r, &why))
			tell_error();
		else if (why) {
			fmt(t, sizeof(t), "%s cannot be packed: %s", r->name, why);
			tell(ERROR, t);
		} else {
			fmt(t, sizeof(t), "packing %s...", r->name);
			tell(NOTE, t);
			busy(1);
			r->packed = 1;
			if (!row_code(b, r)) {
				r->packed = 0;
				tell_error();
			}
			busy(0);
		}
	}
	refresh();
}

static void change_half(int up)
{
	struct Row *r = chosen();

	if (!r)
		return;
	r->place = r->item && (r->item->start >= HALF) == up ? PLACE_NONE : up ? PLACE_UP : PLACE_DOWN;
	refresh();
}

static void add_module(void)
{
	static char path[PATHLEN], name[PATHLEN];
	struct Row *r;
	char *dot;

	if (!b)
		return;
	strcpy(path, b->parts);
	path_add(path, "");
	if (!ask_file(ASK_FILE, "One more module, an executable with one hunk", path))
		return;
	strcpy(name, path_file(path));
	if ((dot = strrchr(name, '.')) && dot != name)
		*dot = 0;
	name[NAMELEN - 1] = 0;
	if (build_row(b, name)) {
		tell(ERROR, "there is a module of this name already");
		return;
	}
	if (b->nrows == MAXROWS) {
		tell(ERROR, "too many modules");
		return;
	}
	r = b->rows + b->nrows;
	memset(r, 0, sizeof(*r));
	strcpy(r->name, name);
	r->use = USE_FILE;
	r->file = copy_text(path);
	if (!r->file || !row_plain(b, r, USE_FILE)) {
		tell_error();
		free(r->file);
		return;
	}
	picked = b->nrows++;
	refresh();
}

static void make_fit(void)
{
	static char t[200];
	struct Row *moved[3];
	int n, i, k;

	if (!b)
		return;
	busy(1);
	n = build_fit(b, moved);
	busy(0);
	if (n == -2)
		tell_error();
	else if (n == -1)
		tell(ERROR, "too much for 512 KB: pack modules or leave some out");
	else if (!n)
		tell(NOTE, "it fits already");
	else {
		k = fmt(t, sizeof(t), "moved to the other half:");
		for (i = 0; i < n; i++)
			k += fmt(t + k, sizeof(t) - k, "%s %s", i ? "," : "", moved[i]->name);
		tell(NOTE, t);
	}
	refresh();
}

/* ---- the end */

static int check(void)                                          /* the worst level, or -1 if there is no image at all */
{
	struct Msg *m;
	int ok, level;

	log_clear();
	if (!b) {
		tell(ERROR, "no modules yet: choose the drawer with them");
		return -1;
	}
	busy(1);
	if (!(ok = build_image(b)))
		tell_error();
	level = build_check(b, ok);
	busy(0);
	if (level < 0) {
		tell_error();
		return -1;
	}
	for (m = b->msgs; m; m = m->next)
		tell(m->level, m->text);
	if (!ok)
		return -1;
	tell(NOTE, level == ERROR ? "This image would not work." : level == WARNING ? "Try it in an emulator before you burn it." : "Checks passed.");
	return level;
}

static void written(void *user, int level, const char *text)
{
	if (!strncmp(text, "written ", 8) || !strncmp(text, "read back", 9))
		tell(NOTE, text);
}

static void write_files(void)
{
	static char dir[PATHLEN], t[PATHLEN + 10];
	int level, ok;

	keep();
	if (!re.nouts) {
		outputs();
		if (!re.nouts)
			return;
	}
	level = check();
	if (level < 0 || level == ERROR)
		return;
	if (level == WARNING && !ask_yes("The checks have warnings, see the window.\nWrite all the same?", "Write|Cancel"))
		return;
	if (!ask_file(ASK_DRAWER, "Where to?", dir))
		return;
	busy(1);
	ok = write_all(b, &re, dir, 1, written, 0);
	busy(0);
	if (!ok)
		tell_error();
	else {
		fmt(t, sizeof(t), "done: %s", dir);
		tell(NOTE, t);
	}
}

static void save_recipe(void)
{
	static char path[PATHLEN], t[PATHLEN + 10];

	if (!b)
		return;
	keep();
	if (!path[0]) {
		path_program("recipes", path);
		if (path_exists(path) != 2)
			path_program("", path);
	} else
		path_drawer(path, path);
	path_add(path, re.name);
	fmt(path + strlen(path), PATHLEN - strlen(path), ".json");
	if (!ask_file(ASK_SAVE, "Save the recipe", path))
		return;
	if (path_exists(path) && !ask_yes("This file is there already.\nReplace it?", "Replace|Cancel"))
		return;
	if (!recipe_write(path, &re)) {
		tell_error();
		return;
	}
	fmt(t, sizeof(t), "saved %s", path);
	tell(NOTE, t);
}

/* ---- events */

static char *text_of(int id) { return (char *)((struct StringInfo *)g[id]->SpecialInfo)->Buffer; }

static void action(int id, int code, int checked)
{
	static char path[PATHLEN];

	switch (id) {
	case G_MACHINE:
		take_name();
		log_clear();
		fresh(code, re.cpu);
		break;
	case G_CPU:
		log_clear();
		fresh(re.machine, code);
		break;
	case G_OPEN:
		path_program("recipes", path);
		if (path_exists(path) != 2)
			path_program("", path);
		path_add(path, "");
		if (ask_file(ASK_FILE, "Open a recipe", path)) {
			log_clear();
			open_recipe(path, 0, 0);
		}
		break;
	case G_SAVE: save_recipe(); break;
	case G_ROM:
		strcpy(path, text_of(G_ROM));
		if (path[0])
			take_rom(path);
		break;
	case G_ROMASK:
		strcpy(path, text_of(G_ROM));
		if (ask_file(ASK_FILE, "A 3.1 ROM, to use modules of it", path))
			take_rom(path);
		break;
	case G_ROMHERE: take_rom(""); break;
	case G_PARTSASK: case G_PARTS:
		strcpy(path, text_of(G_PARTS));
		if (id == G_PARTS || ask_file(ASK_DRAWER, "The drawer with OpenKick's built modules", path)) {
			log_clear();
			keep();
			strcpy(re.parts, path);
			load(b && b->rom ? b->rompath[0] ? re.rom : "" : 0, 0, !b);
		}
		break;
	case G_LIST:
		picked = code;
		show_edit();
		break;
	case G_USE: change_use(code); break;
	case G_PACKED: change_packed(checked); break;
	case G_HALF: change_half(code); break;
	case G_ADD: add_module(); break;
	case G_FIT: make_fit(); break;
	case G_OUT: outputs(); break;
	case G_CHECK: check(); break;
	case G_WRITE: write_files(); break;
	}
}

static void events(void)
{
	static const char keys[] = "osafucw";
	static const char ids[] = {G_OPEN, G_SAVE, G_ADD, G_FIT, G_OUT, G_CHECK, G_WRITE};
	struct IntuiMessage *m;

	for (;;) {
		if (Wait(1L << win->UserPort->mp_SigBit | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C)
			return;
		while ((m = GT_GetIMsg(win->UserPort))) {
			ULONG class = m->Class, code = m->Code;
			struct Gadget *x = m->IAddress;
			const char *k;

			GT_ReplyIMsg(m);
			if (class == IDCMP_CLOSEWINDOW)
				return;
			if (class == IDCMP_REFRESHWINDOW) {
				GT_BeginRefresh(win);
				draw();
				GT_EndRefresh(win, TRUE);
			} else if (class == IDCMP_NEWSIZE) {
				take_name();
				rebuild();
			} else if (class == IDCMP_VANILLAKEY) {
				if (code && (k = strchr(keys, code | 32)))
					action(ids[k - keys], 0, 0);
			} else if (class == IDCMP_GADGETUP)
				action(x->GadgetID, code, !!(x->Flags & GFLG_SELECTED));
		}
	}
}

int gui_main(const char *recipe, const char *rom, const char *parts, void *wbstart)
{
	static char full[3][PATHLEN];
	struct WBStartup *wb = wbstart;
	int rc = 20;

	list_init(&rows);
	list_init(&logs);
	IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37);
	GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37);
	GadToolsBase = OpenLibrary("gadtools.library", 37);
	if (!IntuitionBase || !GfxBase || !GadToolsBase)
		goto end;
	if (recipe && path_full(recipe, full[0]))
		recipe = full[0];
	if (wb && wb->sm_NumArgs > 1 && NameFromLock(wb->sm_ArgList[1].wa_Lock, full[0], PATHLEN)) {   /* a recipe's icon */
		path_add(full[0], (char *)wb->sm_ArgList[1].wa_Name);
		recipe = full[0];
	}
	if (rom && rom[0] && path_full(rom, full[1]))
		rom = full[1];
	if (parts && path_full(parts, full[2]))
		parts = full[2];
	recipe_new(&re, 0, 1);
	if (!open_window()) {
		struct EasyStruct e = {sizeof(e), 0, (UBYTE *)TITLE, (UBYTE *)rm_err, (UBYTE *)"OK"};

		EasyRequestArgs(0, &e, 0, 0);
		goto end;
	}
	rebuild();
	if (!g[G_LOG])
		goto end;
	rc = 0;
	if (recipe)
		open_recipe(recipe, rom, parts);
	if (!recipe || !b) {
		int m, cpu;

		if (parts)
			strcpy(re.parts, parts);
		if (rom)
			take_rom(rom);
		else if (!recipe) {
			tell(NOTE, "reading the modules...");
			this_amiga(&m, &cpu);
			fresh(m, cpu);
		}
	}
	events();
end:
	if (win) {
		struct Window *w = win;

		drop_gadgets();
		win = 0;
		CloseWindow(w);
	}
	build_close(b);
	recipe_free(&re);
	if (tf)
		CloseFont(tf);
	if (vi)
		FreeVisualInfo(vi);
	if (scr)
		UnlockPubScreen(0, scr);
	if (AslBase)
		CloseLibrary(AslBase);
	if (GadToolsBase)
		CloseLibrary(GadToolsBase);
	if (GfxBase)
		CloseLibrary(&GfxBase->LibNode);
	if (IntuitionBase)
		CloseLibrary(&IntuitionBase->LibNode);
	return rc;
}
