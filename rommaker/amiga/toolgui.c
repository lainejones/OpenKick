/* SPDX-License-Identifier: MPL-2.0 */
/* toolgui.c - RomTool's window: GadTools, from AmigaOS 2.04 on, 640x200 is enough. All the work is done in split.c and edit.c */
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
#include "rt.h"

/* opened here, not by the startup code: the command line runs without them */
struct IntuitionBase *IntuitionBase = NULL;
struct GfxBase *GfxBase = NULL;
struct Library *GadToolsBase = NULL;
struct Library *AslBase = NULL;

enum { G_OPEN = 1, G_HERE, G_SPLIT, G_SAVE, G_COMPARE, G_LIST, G_ONE, G_REPLACE, G_REMOVE, G_ADD, G_UNDO, G_TOGETHER, G_LOG, G_COUNT };
#define TITLE "Amiga ROM tool"
#define LOGLINES 40

static struct Screen *scr;
static struct Window *win;
static APTR vi;
static struct TextAttr font;
static struct TextFont *tf;
static struct Gadget *glist, *g[G_COUNT], *last;
static int fx, fy, gh, step;                            /* letter, height of a gadget, from one row to the next */
static int title_y, head_y, min_h, columns;

static struct Rom *rom;
static struct Edit edits[MAXPARTS];
static int together;
static struct Shown { struct Node n; char text[90]; struct Edit *e; struct Item *it; } *lines;    /* it 0: free, or a ROM's name */
static int nlines, picked = -1, nlog;
static struct List rows, logs;
static struct Line { struct Node n; char text[110]; } logline[LOGLINES];

static void list_init(struct List *l)
{
	l->lh_Head = (struct Node *)&l->lh_Tail;
	l->lh_Tail = 0;
	l->lh_TailPred = (struct Node *)&l->lh_Head;
}

/* ---- messages */

static void log_show(int on)
{
	if (win && g[G_LOG]) {
		if (on)
			GT_SetGadgetAttrs(g[G_LOG], win, 0, GTLV_Labels, (ULONG)&logs, GTLV_Top, 0, TAG_END);
		else
			GT_SetGadgetAttrs(g[G_LOG], win, 0, GTLV_Labels, ~0, TAG_END);
	}
}

static void more(const char *text)                      /* below what is there; broken into lines where it does not fit */
{
	const char *p = text;
	int w = columns < 30 ? 30 : columns > 105 ? 105 : columns;

	log_show(0);
	while (*p && nlog < LOGLINES) {
		const char *end = strchr(p, '\n');
		int n = end ? end - p : (int)strlen(p), k;
		struct Line *l = logline + nlog++;

		if (n > w) {
			for (k = w; k > w / 2 && p[k] != ' '; k--)
				;
			n = p[k] == ' ' ? k : w;
		}
		memcpy(l->text, p, n);
		l->text[n] = 0;
		l->n.ln_Name = l->text;
		AddTail(&logs, &l->n);
		p += n;
		while (*p == ' ' || (*p == '\n' && p == end))
			p++;
	}
	log_show(1);
}

static void say(const char *text)
{
	log_show(0);
	list_init(&logs);
	nlog = 0;
	log_show(1);
	more(text);
}

static void say_error(void)                             /* a sentence with a capital */
{
	static char t[sizeof(rm_err) + 4];

	fmt(t, sizeof(t), "%s", rm_err);
	if (t[0] >= 'a' && t[0] <= 'z' && !strchr(t, '.'))
		t[0] -= 32;
	say(t);
	DisplayBeep(scr);
}

static int ask_yes(const char *text, const char *gads)
{
	struct EasyStruct e = {sizeof(e), 0, (UBYTE *)TITLE, (UBYTE *)text, (UBYTE *)gads};

	return EasyRequestArgs(win, &e, 0, 0);
}

static struct Requester blocker;
static int is_busy;

static void busy(int on)                                /* no clicks while it works */
{
	if (!on == !is_busy)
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

/* ---- asking for files. The drawer of the last answer is where the next one begins; module files and ROMs each have their own */

enum { ASK_FILE, ASK_SAVE, ASK_DRAWER };
static char rom_dir[PATHLEN], module_dir[PATHLEN];

static int ask_file(int how, const char *title, char *dir, const char *file, char *path)
{
	static char full[PATHLEN];
	struct FileRequester *fr;
	int ok = 0;

	if (!AslBase && !(AslBase = OpenLibrary("asl.library", 37))) {
		say("There is no asl.library. Start RomTool from a shell and name the files there: RomTool ? shows how.");
		return 0;
	}
	busy(1);
	fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_Window, (ULONG)win, ASLFR_TitleText, (ULONG)title, ASLFR_InitialDrawer, (ULONG)dir,
		ASLFR_InitialFile, (ULONG)file, ASLFR_DoSaveMode, how == ASK_SAVE, ASLFR_DrawersOnly, how == ASK_DRAWER, ASLFR_RejectIcons, TRUE, TAG_END);
	if (fr && AslRequest(fr, 0)) {
		fmt(path, PATHLEN, "%s", (char *)fr->fr_Drawer);
		if (path_full(path[0] ? path : "", full))
			strcpy(path, full);
		strcpy(dir, path);
		ok = 1;
		if (how != ASK_DRAWER) {
			ok = fr->fr_File[0] != 0;
			if (strchr((char *)fr->fr_File, ':')) { /* a whole path was typed there */
				fmt(path, PATHLEN, "%s", (char *)fr->fr_File);
				path_drawer(path, dir);
			} else if (strlen(path) + strlen((char *)fr->fr_File) + 2 > PATHLEN) {
				say("This path is too long.");
				ok = 0;
			} else
				path_add(path, (char *)fr->fr_File);
		}
	}
	if (fr)
		FreeAslRequest(fr);
	busy(0);
	return ok;
}

static int may_write(const char *path)                  /* a file that is there already? never the ROM itself */
{
	int there = path_exists(path);

	if (there == 2) {
		say("That is a drawer.");
		return 0;
	}
	if (there && rom->path[0] && path_same(path, rom->path)) {
		say("That is the ROM you opened. Choose another name, so that it stays as it is.");
		return 0;
	}
	return !there || ask_yes("This file is there already.\nReplace it?", "Replace|Cancel");
}

/* ---- drawing */

static void put(int x, int y, const char *t)            /* one line, the rest of it empty */
{
	static char line[130];
	int width = (win->Width - win->BorderRight - x) / fx;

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

static const char row_format[] = "%-23s %-6s %-13s %7s %-10s %s";

static void draw(void)
{
	static char t[260];
	int i, n = 0;

	t[0] = 0;
	if (!rom)
		strcpy(t, "No ROM open");
	else {
		if (rom->nparts > 2)
			n = fmt(t, sizeof(t), "%d ROMs: ", rom->nparts);
		for (i = 0; i < rom->nparts && n < 200; i++)
			n += fmt(t + n, sizeof(t) - n, "%s%s", i ? " + " : "", rom->parts[i].title);
	}
	put(win->BorderLeft + 6, title_y, t);
	fmt(t, sizeof(t), row_format, "Module", "Version", "Where", "Bytes", "How sure", "Change");
	put(win->BorderLeft + 10, head_y, t);
}

static struct Shown *chosen(void)
{
	return picked >= 0 && picked < nlines && lines[picked].it && lines[picked].it->ntags ? lines + picked : 0;
}

static int any_change(void)
{
	int i;

	for (i = 0; rom && i < rom->nparts; i++)
		if (edit_changed(edits + i))
			return 1;
	return 0;
}

static void able(void)
{
	static const char needs_rom[] = {G_SPLIT, G_SAVE, G_COMPARE, G_ADD}, needs_module[] = {G_ONE, G_REPLACE, G_REMOVE};
	int i;

	for (i = 0; i < (int)sizeof(needs_rom); i++)
		GT_SetGadgetAttrs(g[(int)needs_rom[i]], win, 0, GA_Disabled, !rom, TAG_END);
	for (i = 0; i < (int)sizeof(needs_module); i++)
		GT_SetGadgetAttrs(g[(int)needs_module[i]], win, 0, GA_Disabled, !chosen(), TAG_END);
	GT_SetGadgetAttrs(g[G_UNDO], win, 0, GA_Disabled, !any_change(), TAG_END);
	GT_SetGadgetAttrs(g[G_TOGETHER], win, 0, GTCB_Checked, together, GA_Disabled, !rom || !rom->parts->base, TAG_END);
}

static struct Shown *new_row(struct Edit *e, struct Item *it)
{
	struct Shown *r = lines + nlines++;

	r->e = e;
	r->it = it;
	r->n.ln_Name = r->text;
	AddTail(&rows, &r->n);
	return r;
}

static void row(struct Edit *e, struct Item *it, int s, int end)        /* it 0: free; s -1: no room */
{
	char where[24], bytes[16];
	const char *name = "- free -", *change = "";

	fmt(where, sizeof(where), s < 0 ? "does not fit" : "%06X-%06X", e->p->base + s, e->p->base + end - 1);
	fmt(bytes, sizeof(bytes), "%,d", s < 0 ? it->n : end - s);
	if (it) {
		name = it->name;
		if (!it->ntags)
			name = !strcmp(name, "header") ? "- jump, middle -" : !strcmp(name, "footer") ? "- check sum -" : !strcmp(name, "filling") ? "- zeros -" : "- data -";
		change = it->state == REPLACED ? "replaced" : it->state == ADDED ? "added" : it->ntags && s != it->at ? "moved" : "";
	}
	fmt(new_row(e, it)->text, sizeof(lines->text), row_format, name, it ? it->version : "", where, bytes,
	    it && it->ntags && !it->state ? it->sure == UNSURE ? "not sure" : sure_text[it->sure] : "", change);
	if (strlen(name) > 23) {                                /* cut, and the columns stay straight */
		char *t = lines[nlines - 1].text;
		int n = strlen(name);

		memmove(t + 23, t + n, strlen(t + n) + 1);
	}
}

/* the list anew. keep: this one is chosen again. An impossible change says why and stays, to be undone or helped */
static int refresh(struct Item *keep)
{
	static char warn[1200];
	struct Layout l;
	int i, k, n = 2, pos, ok = 1;

	GT_SetGadgetAttrs(g[G_LIST], win, 0, GTLV_Labels, ~0, TAG_END);
	list_init(&rows);
	free(lines);
	lines = 0;
	nlines = 0;
	warn[0] = 0;
	for (i = 0; rom && i < rom->nparts; i++)
		n += 2 * edits[i].n + 3;
	if (!(lines = get_mem(n * sizeof(*lines))))
		ok = 0;
	for (i = 0; lines && rom && i < rom->nparts; i++) {
		struct Edit *e = edits + i;

		if (rom->nparts > 1)
			fmt(new_row(e, 0)->text, sizeof(lines->text), "%s", e->p->title);
		if (!edit_layout(e, together && edit_changed(e), &l))
			ok = 0;
		for (k = pos = 0; l.spots && k < l.n; k++) {
			if (l.spots[k].s >= pos + 4)
				row(e, 0, pos, l.spots[k].s);
			row(e, l.spots[k].it, l.spots[k].s, l.spots[k].e);
			pos = l.spots[k].e;
		}
		if (pos + 4 <= e->p->n)
			row(e, 0, pos, e->p->n);
		for (k = 0; l.left && k < l.nleft; k++)
			row(e, l.left[k], -1, 0);
		k = strlen(warn);
		if (l.warn[0])
			fmt(warn + k, sizeof(warn) - k, "%s%s", k ? "\n" : "", l.warn);
		layout_free(&l);
	}
	picked = -1;
	for (i = 0; keep && i < nlines; i++)
		if (lines[i].it == keep)
			picked = i;
	GT_SetGadgetAttrs(g[G_LIST], win, 0, GTLV_Labels, (ULONG)&rows, GTLV_Selected, picked < 0 ? ~0 : picked, picked < 0 ? TAG_IGNORE :
		GadToolsBase->lib_Version >= 39 ? GTLV_MakeVisible : GTLV_Top, picked, TAG_END);
	draw();
	able();
	if (!ok)
		say_error();
	else if (warn[0])
		say(warn);
	else
		return 1;
	return 0;
}

static void about_module(void)
{
	static const char *const means[] = {
		"In the table of known modules: where it begins and ends and which addresses are in it is certain.",
		"Not in the table. Where it begins and ends was worked out from the code, with clear signs.",
		"Not in the table, and where it begins or ends is a guess. Fine to look at; try a ROM in an emulator before you burn it if this module was moved."};
	static char t[900];
	struct Shown *r = chosen();
	struct Item *it;
	int i, n;

	if (!r)
		return;
	it = r->it;
	n = fmt(t, sizeof(t), "%s   %s\nPriority %d, version %d; %d addresses in it are adjusted when it is moved.", it->name, it->id, it->pri, it->ver, it->nrel);
	for (i = 1; i < it->ntags && n < 600; i++)
		n += fmt(t + n, sizeof(t) - n, "%s%s", i == 1 ? "\nAlso starts " : ", ", it->tags[i].name[0] ? it->tags[i].name : "?");
	for (i = 0; it->mod && i < it->mod->npins && n < 600; i++)
		n += fmt(t + n, sizeof(t) - n, "\nLinked as one piece with %s: both stay where they are, one is of no use without the other.", r->e->p->tags[it->mod->pins[i]].name);
	fmt(t + n, sizeof(t) - n, "\n%s", it->state ? "From your file." : means[it->sure]);
	say(t);
}

/* ---- window */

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

static int buttons(const char *const *text, const int *id, int n, int x0, int x1, int y)        /* a row of them, as wide as their texts */
{
	int i, x = x0, w, all = 0, each;

	for (i = 0; i < n; i++)
		all += strlen(text[i]);
	each = ((x1 - x0) - 4 * (n - 1) - all * fx) / n;        /* what is left of the width */
	if (each > 5 * fx)
		each = 5 * fx;
	for (i = 0; i < n; i++, x += w + 4) {
		w = strlen(text[i]) * fx + each;
		gad(id[i], BUTTON_KIND, x, y, w, gh, text[i], PLACETEXT_IN, GA_Disabled, id[i] != G_OPEN && id[i] != G_HERE, 0, 0);
	}
	return x;
}

/* for a window of this inner size; 0: no memory. *need: the height below which it does not fit */
static int make_gadgets(int left, int top, int w, int h, int *need)
{
	static const char *const up[] = {"_Open a ROM...", "_This Amiga", "Save all _modules...", "_Save ROM...", "_Compare..."};
	static const int up_id[] = {G_OPEN, G_HERE, G_SPLIT, G_SAVE, G_COMPARE};
	static const char *const low[] = {"Save _it...", "_Replace...", "Take o_ut", "_Add...", "U_ndo"};
	static const int low_id[] = {G_ONE, G_REPLACE, G_REMOVE, G_ADD, G_UNDO};
	int x0 = left + 6, x1 = left + w - 6, y = top + 3, free_h, list_h, log_h;

	memset(g, 0, sizeof(g));
	glist = 0;
	if (!(last = CreateContext(&glist)))
		return 0;
	buttons(up, up_id, 5, x0, x1, y);
	y += step + 1;
	title_y = y;
	y += fy + 3;
	head_y = y;
	y += fy + 1;
	free_h = top + h - 3 - y - 4 - step;
	*need = h - free_h + 8 * fy + 8;                        /* five modules and three messages at least */
	if (free_h < 8 * fy + 8)
		return 1;
	log_h = free_h / 4 / fy * fy + 4;
	if (log_h < 3 * fy + 4)
		log_h = 3 * fy + 4;
	list_h = (free_h - log_h - 4) / fy * fy + 4;
	gad(G_LIST, LISTVIEW_KIND, x0, y, x1 - x0, list_h, 0, 0, GTLV_ShowSelected, 0, 0, 0);
	y += list_h + 3;
	gad(G_TOGETHER, CHECKBOX_KIND, x1 - 26, y, 26, 11, "Move together", PLACETEXT_LEFT, GTCB_Checked, together, GA_Disabled, TRUE);
	buttons(low, low_id, 5, x0, x1 - 26 - 15 * fx, y);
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

static int rebuild(void)                                /* after a change of size */
{
	int need, w = win->Width - win->BorderLeft - win->BorderRight, h = win->Height - win->BorderTop - win->BorderBottom;
	struct Shown *r = chosen();
	struct Item *keep = r ? r->it : 0;

	drop_gadgets();
	SetAPen(win->RPort, 0);
	SetDrMd(win->RPort, JAM1);
	RectFill(win->RPort, win->BorderLeft, win->BorderTop, win->Width - win->BorderRight - 1, win->Height - win->BorderBottom - 1);
	if (!make_gadgets(win->BorderLeft, win->BorderTop, w, h, &need) || !g[G_LOG]) {
		drop_gadgets();
		memset(g, 0, sizeof(g));
		return fail("not enough memory for the window");
	}
	AddGList(win, glist, ~0, -1, 0);
	RefreshGList(glist, win, 0, -1);
	GT_RefreshWindow(win, 0);
	RefreshWindowFrame(win);
	refresh(keep);
	return 1;
}

static int use_font(struct TextAttr *a)
{
	int need = 0, top, i, w;

	if (tf)
		CloseFont(tf);
	font = *a;
	if (!(tf = OpenFont(&font)) || tf->tf_Flags & FPF_PROPORTIONAL)
		return 0;
	fx = tf->tf_XSize;
	fy = tf->tf_YSize;
	gh = fy + 4 < 12 ? 12 : fy + 4;
	step = gh + 3;
	top = scr->WBorTop + scr->Font->ta_YSize + 1;
	w = 78 * fx;
	i = make_gadgets(4, top, w - 24, 400, &need);
	drop_gadgets();
	min_h = need + top + 12;
	return i && w <= scr->Width && min_h <= scr->Height;
}

static int open_window(void)
{
	static struct TextAttr topaz = {"topaz.font", 8, 0, FPF_ROMFONT};
	struct TextAttr sys;
	int h;

	if (!(scr = LockPubScreen(0)) || !(vi = GetVisualInfo(scr, TAG_END)))
		return fail("no screen");
	sys.ta_Name = GfxBase->DefaultFont->tf_Message.mn_Node.ln_Name;
	sys.ta_YSize = GfxBase->DefaultFont->tf_YSize;
	sys.ta_Style = GfxBase->DefaultFont->tf_Style;
	sys.ta_Flags = GfxBase->DefaultFont->tf_Flags;
	if (!use_font(&sys) && !use_font(&topaz))
		return fail("the screen is too small: %dx%d needed", 78 * fx, min_h);
	h = min_h + 20 * fy;
	if (h > scr->Height - scr->BarHeight - 1)
		h = scr->Height - scr->BarHeight - 1;
	if (h < min_h)
		h = min_h;
	win = OpenWindowTags(0, WA_PubScreen, (ULONG)scr, WA_Title, (ULONG)TITLE, WA_Left, 0, WA_Top, scr->Height - h > scr->BarHeight ? scr->BarHeight + 1 : 0,
		WA_Width, 82 * fx > scr->Width ? scr->Width : 82 * fx, WA_Height, h, WA_MinWidth, 78 * fx, WA_MinHeight, min_h, WA_MaxWidth, ~0, WA_MaxHeight, ~0,
		WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_SizeGadget, TRUE, WA_SizeBBottom, TRUE, WA_Activate, TRUE,
		WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_NEWSIZE | IDCMP_VANILLAKEY | LISTVIEWIDCMP | CHECKBOXIDCMP | BUTTONIDCMP, TAG_END);
	if (!win)
		return fail("cannot open the window");
	SetFont(win->RPort, tf);
	return 1;
}

/* ---- opening */

static void close_rom(void)
{
	int i;

	GT_SetGadgetAttrs(g[G_LIST], win, 0, GTLV_Labels, ~0, TAG_END);
	list_init(&rows);                                       /* the rows name what goes away now */
	nlines = 0;
	picked = -1;
	for (i = 0; rom && i < rom->nparts; i++)
		edit_close(edits + i);
	rom_close(rom);
	rom = 0;
}

static void show_rom(struct Rom *r)                     /* r 0: say why */
{
	static char t[700];
	int i, k, n, count[3] = {0, 0, 0}, ok = 1;

	if (!r) {
		say_error();
		return;
	}
	close_rom();
	rom = r;
	together = 0;
	for (i = 0; i < rom->nparts; i++)
		if (!edit_open(edits + i, rom->parts + i))
			ok = 0;
	if (!ok) {
		close_rom();
		refresh(0);
		fail("not enough memory for this ROM");
		say_error();
		return;
	}
	if (!refresh(0))
		return;
	for (i = 0; i < rom->nparts; i++)
		for (k = 0; k < rom->parts[i].nmods; k++)
			if (rom->parts[i].mods[k].ntags)
				count[rom->parts[i].mods[k].sure]++;
	n = fmt(t, sizeof(t), "%s: %d modules, %d known, %d worked out, %d not sure.", rom->path[0] ? path_file(rom->path) : "This Amiga's ROM", count[0] + count[1] + count[2], count[0], count[1], count[2]);
	for (i = 0; i < rom->ndid; i++)
		n += fmt(t + n, sizeof(t) - n, "%s%s", i ? ", " : "\nThe file: ", rom->did[i]);
	for (i = 0; i < rom->nparts; i++)
		if (rom->parts[i].problem[0])
			n += fmt(t + n, sizeof(t) - n, "\nNote: %s.", rom->parts[i].problem);
	fmt(t + n, sizeof(t) - n, "\nChoose a module to see more about it.");
	say(t);
}

static int may_lose(void)
{
	return !any_change() || ask_yes("The changes are not saved.\nGo on all the same?", "Go on|Cancel");
}

static struct Rom *read_file(const char *path, const char *second)
{
	static char other[PATHLEN];
	struct Rom *r;

	say("Taking it apart...");
	busy(1);
	r = rom_open(path, second, 1);
	busy(0);
	if (!r && rt_one_chip && !second && ask_yes("This looks like one of two chips' files.\nChoose the other one, too?", "Choose...|Cancel")
	    && ask_file(ASK_FILE, "The other chip's file", rom_dir, "", other)) {
		busy(1);
		r = rom_open(path, other, 1);
		busy(0);
	}
	return r;
}

static int ask_rom(const char *title, struct Rom **r)
{
	static char path[PATHLEN];

	if (!ask_file(ASK_FILE, title, rom_dir, "", path))
		return 0;
	*r = read_file(path, 0);
	return 1;
}

/* this Amiga's own ROM: $F80000, and in front of it what a second ROM at $E00000 holds (CD32, A4000T with a 1 MB ROM...) */
static struct Rom *own_rom(void)
{
	const U8 *low = (const U8 *)0xE00000, *high = (const U8 *)0xF80000;
	int two = low[0] == 0x11 && (low[1] == 0x11 || low[1] == 0x14 || low[1] == 0x16) && memcmp(low, high, 4096);
	U8 *d = get_mem(two ? 2 * SIZE : SIZE);
	struct Rom *r;

	if (!d)
		return 0;
	say("Taking it apart...");
	busy(1);
	if (two)
		CopyMem((APTR)low, d, SIZE);
	CopyMem((APTR)high, d + (two ? SIZE : 0), SIZE);
	r = rom_take(d, two ? 2 * SIZE : SIZE, "This Amiga", 1);
	busy(0);
	if (r)
		r->path[0] = 0;
	return r;
}

/* ---- saving */

static void stem(char *out, int max, const char *end)   /* the ROM's name without what is behind the last dot */
{
	const char *f = rom->path[0] ? path_file(rom->path) : "ThisAmiga";
	const char *dot = strrchr(f, '.');
	int n = dot && dot != f && strlen(dot) <= 6 ? dot - f : (int)strlen(f);

	if (n > max)
		n = max;
	fmt(out, n + 1, "%s", f);
	strcat(out, end);
}

static void save_all(void)
{
	static char dir[PATHLEN], name[40], t[PATHLEN + 200];
	int n;

	if (!ask_file(ASK_DRAWER, "Where to? A drawer with the ROM's name is made there", module_dir, "", dir))
		return;
	stem(name, 22, "-modules");
	path_add(dir, name);
	if (path_exists(dir)) {
		fmt(t, sizeof(t), "%s is there already. Choose another place, or rename it.", dir);
		say(t);
		return;
	}
	say("Saving the modules...");
	busy(1);
	n = rom_split(rom, dir);
	busy(0);
	if (!n) {
		say_error();
		return;
	}
	fmt(t, sizeof(t), "%d files in %s\nEvery module is an Amiga executable with its relocations. layout.txt says where each one was.%s", n, dir,
	    any_change() ? "\nThese are the modules of the ROM as it was opened, without your changes." : "");
	say(t);
}

static void save_one(void)
{
	static char path[PATHLEN], name[48], t[PATHLEN + 80];
	struct Item *it = chosen()->it;

	file_name(it->name, it->version, 1, name);
	if (!ask_file(ASK_SAVE, "Save this module", module_dir, name, path) || !may_write(path))
		return;
	if (!hunk_write(path, it->code, it->n, it->rel, it->nrel, it->org)) {
		say_error();
		return;
	}
	fmt(t, sizeof(t), "%s saved: %s", it->name, path);
	say(t);
}

enum { S_WAY = 100, S_TWICE, S_PART, S_OK, S_CANCEL };

static int ask_how(int *way, int *twice, int *part)     /* the window with what the file is for */
{
	static const char *ways[WAYS + 1];
	static char names[MAXPARTS][40];
	static const char *parts[MAXPARTS + 2];
	struct Gadget *list = 0, *keepg[G_COUNT];
	struct Window *w = 0;
	struct IntuiMessage *m;
	int i, y, done = 0, top = scr->WBorTop + scr->Font->ta_YSize + 1, width = 56 * fx, x0 = 10, height;

	for (i = 0; i < WAYS; i++)
		ways[i] = way_text[i];
	parts[0] = "Everything, as it was";
	for (i = 0; i < rom->nparts; i++) {
		fmt(names[i], 40, "Only the one at $%06X", rom->parts[i].base);
		parts[i + 1] = names[i];
	}
	parts[i + 1] = 0;
	*way = FOR_PLAIN;
	*twice = 0;
	*part = -1;
	memcpy(keepg, g, sizeof(g));
	last = CreateContext(&list);
	y = top + 5;
	gad(S_WAY, CYCLE_KIND, x0 + 9 * fx, y, width - 2 * x0 - 9 * fx, gh, "For", PLACETEXT_LEFT, GTCY_Labels, (ULONG)ways, 0, 0);
	y += step + 1;
	if (rom->nparts > 1) {
		gad(S_PART, CYCLE_KIND, x0 + 9 * fx, y, width - 2 * x0 - 9 * fx, gh, "Which", PLACETEXT_LEFT, GTCY_Labels, (ULONG)parts, 0, 0);
		y += step + 1;
	}
	gad(S_TWICE, CHECKBOX_KIND, x0, y, 26, 11, "Everything twice, for a larger chip", PLACETEXT_RIGHT, 0, 0, 0, 0);
	y += step + 3;
	gad(S_OK, BUTTON_KIND, x0, y, 12 * fx, gh, "_Save...", PLACETEXT_IN, 0, 0, 0, 0);
	gad(S_CANCEL, BUTTON_KIND, width - x0 - 12 * fx, y, 12 * fx, gh, "_Cancel", PLACETEXT_IN, 0, 0, 0, 0);
	height = y + step + 4;
	memcpy(g, keepg, sizeof(g));
	busy(1);
	if (last)
		w = OpenWindowTags(0, WA_PubScreen, (ULONG)scr, WA_Title, (ULONG)"Save the ROM", WA_Left, win->LeftEdge + 40,
			WA_Top, win->TopEdge + 30 + height > scr->Height ? scr->Height - height : win->TopEdge + 30, WA_Width, width, WA_Height, height,
			WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_Activate, TRUE, WA_Gadgets, (ULONG)list,
			WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_VANILLAKEY | CYCLEIDCMP | CHECKBOXIDCMP | BUTTONIDCMP, TAG_END);
	if (!w) {
		busy(0);
		FreeGadgets(list);
		say("Not enough memory for this window.");
		return 0;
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
			} else if (class == IDCMP_CLOSEWINDOW || (class == IDCMP_VANILLAKEY && (code == 'c' || code == 27)))
				done = 2;
			else if (class == IDCMP_VANILLAKEY && (code == 's' || code == 13))
				done = 1;
			else if (class == IDCMP_GADGETUP)
				switch (x->GadgetID) {
				case S_WAY: *way = code; break;
				case S_PART: *part = (int)code - 1; break;
				case S_TWICE: *twice = !!(x->Flags & GFLG_SELECTED); break;
				case S_OK: done = 1; break;
				case S_CANCEL: done = 2; break;
				}
		}
	}
	CloseWindow(w);
	FreeGadgets(list);
	busy(0);
	return done == 1;
}

static void save_rom(void)
{
	static char path[PATHLEN], name[40], said[1200], t[1700], files[80];
	int way, twice, part, n, ok;
	U8 *d;

	if (!ask_how(&way, &twice, &part))
		return;
	stem(name, 15, any_change() ? "-changed" : "-copy");    /* with -hi and .bin 30 letters at most */
	strcat(name, way == FOR_PLAIN ? ".rom" : ".bin");
	if (!ask_file(ASK_SAVE, "Save the ROM", rom_dir, name, path) || !may_write(path))
		return;
	say("Writing...");
	busy(1);
	d = rom_changed(rom, edits, part, together, &n, said, sizeof(said));
	ok = d && save_image(d, n, path, way, twice, files, sizeof(files));
	free(d);
	busy(0);
	if (!ok) {
		say_error();
		return;
	}
	fmt(t, sizeof(t), "Written and read back: %s\nin %s%s%s", files, rom_dir, said[0] ? "\n" : "", said);
	say(t);
}

/* ---- changing */

static struct Item *ask_module(struct Edit *e, const char *title)
{
	static char path[PATHLEN];
	struct Item *it;

	if (!ask_file(ASK_FILE, title, module_dir, "", path))
		return 0;
	busy(1);
	it = edit_take(e, path);
	busy(0);
	if (!it)
		say_error();
	return it;
}

static void replace(void)
{
	static char t[500];
	struct Shown *r = chosen();
	struct Item *old = r->it, *it = ask_module(r->e, "The new module, an executable");

	if (!it)
		return;
	edit_replace(r->e, old, it);
	if (refresh(it)) {
		fmt(t, sizeof(t), "%s %s takes the place of %s %s.%s", it->name, it->version, old->name, old->version,
		    same_text(it->name, old->name) ? "" : "\nIt is another module by its name: is that what you want?");
		say(t);
	}
}

static void take_out(void)
{
	static char t[200];
	struct Shown *r = chosen();
	struct Item *it = r->it;

	edit_remove(r->e, it);
	if (refresh(0)) {
		fmt(t, sizeof(t), "Taken out: %s", it->name);
		say(t);
	}
}

static void add(void)
{
	static char t[200];
	struct Edit *e = picked >= 0 && picked < nlines ? lines[picked].e : edits + rom->nparts - 1;
	struct Item *it = ask_module(e, "One more module, an executable");

	if (!it)
		return;
	if (!edit_add(e, it)) {
		say_error();
		return;
	}
	if (refresh(it)) {
		fmt(t, sizeof(t), "%s %s added.", it->name, it->version);
		say(t);
	}
}

static void undo(void)
{
	int i, ok = 1;

	GT_SetGadgetAttrs(g[G_LIST], win, 0, GTLV_Labels, ~0, TAG_END);
	list_init(&rows);
	nlines = 0;
	for (i = 0; i < rom->nparts; i++)
		ok &= edit_reset(edits + i);
	together = 0;
	if (!ok) {
		close_rom();
		refresh(0);
		fail("not enough memory, the ROM is closed");
		say_error();
	} else if (refresh(0))
		say("Everything is as it was opened.");
}

/* ---- comparing */

static void compare_window(struct Diff *l, int n, const char *other)
{
	static struct List list;
	static char t[2][120], title[80];
	struct Shown *r = get_mem((n + 1) * sizeof(*r));
	struct Gadget *gads = 0, *keepg[G_COUNT];
	struct Window *w = 0;
	struct IntuiMessage *m;
	int i, k, same = 0, done = 0, top = scr->WBorTop + scr->Font->ta_YSize + 1, width = 70 * fx, height = win->Height - 20, y = top + 4 + 2 * fy + 6;

	if (!r) {
		say_error();
		return;
	}
	list_init(&list);
	for (k = 0; k < 2; k++)                                 /* what differs first */
		for (i = 0; i < n; i++)
			if ((l[i].how == SAME) == k) {
				struct Shown *x = r + i;
				char name[25], a[10], b[10];

				same += k;
				fmt(name, sizeof(name), "%s", l[i].name);
				fmt(a, sizeof(a), "%s", l[i].a);
				fmt(b, sizeof(b), "%s", l[i].b);
				fmt(x->text, sizeof(x->text), "%-24s %-9s %-9s %s", name, a, b, how_text[l[i].how]);
				x->n.ln_Name = x->text;
				AddTail(&list, &x->n);
			}
	fmt(title, sizeof(title), "%d modules the same, %d not", same, n - same);
	fmt(t[0], sizeof(t[0]), "First: %s   Second: %s", rom->path[0] ? path_file(rom->path) : "this Amiga", other);
	fmt(t[1], sizeof(t[1]), "%-24s %-9s %-9s", "Module", "First", "Second");
	memcpy(keepg, g, sizeof(g));
	last = CreateContext(&gads);
	gad(S_WAY, LISTVIEW_KIND, 8, y, width - 16, (height - y - 6 - 4) / fy * fy + 4, 0, 0, GTLV_ReadOnly, TRUE, GTLV_Labels, (ULONG)&list);
	memcpy(g, keepg, sizeof(g));
	busy(1);
	if (last)
		w = OpenWindowTags(0, WA_PubScreen, (ULONG)scr, WA_Title, (ULONG)title, WA_Left, win->LeftEdge + 20, WA_Top, win->TopEdge + 10, WA_Width, width,
			WA_Height, height, WA_AutoAdjust, TRUE, WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_Activate, TRUE, WA_Gadgets, (ULONG)gads,
			WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_VANILLAKEY | LISTVIEWIDCMP, TAG_END);
	if (!w)
		say("Not enough memory for this window.");
	else {
		SetFont(w->RPort, tf);
		GT_RefreshWindow(w, 0);
		for (i = 1; !done; i = 0) {
			if (i)
				goto text;
			WaitPort(w->UserPort);
			while (!done && (m = GT_GetIMsg(w->UserPort))) {
				ULONG class = m->Class, code = m->Code;

				GT_ReplyIMsg(m);
				if (class == IDCMP_CLOSEWINDOW || (class == IDCMP_VANILLAKEY && code == 27))
					done = 1;
				if (class == IDCMP_REFRESHWINDOW) {
					GT_BeginRefresh(w);
					GT_EndRefresh(w, TRUE);
text:
					SetAPen(w->RPort, 1);
					SetDrMd(w->RPort, JAM1);
					for (k = 0; k < 2; k++) {
						int len = strlen(t[k]);

						if (len > 67)
							len = 67;
						Move(w->RPort, 12, top + 3 + k * (fy + 2) + tf->tf_Baseline);
						Text(w->RPort, t[k], len);
					}
					if (i)
						break;
				}
			}
		}
		CloseWindow(w);
		say(title);
	}
	busy(0);
	FreeGadgets(gads);
	free(r);
}

static void compare(void)
{
	struct Rom *r;
	struct Diff *l;
	int n;

	if (!ask_rom("Compare with which ROM?", &r))
		return;
	if (!r) {
		say_error();
		return;
	}
	busy(1);
	n = rom_compare(rom, r, &l);
	busy(0);
	if (n < 0)
		say_error();
	else {
		compare_window(l, n, path_file(r->path));
		free(l);
	}
	rom_close(r);
}

/* ---- events */

static void action(int id, int code, int checked)
{
	struct Rom *r;

	switch (id) {
	case G_OPEN:
		if (may_lose() && ask_rom("Open a ROM", &r))
			show_rom(r);
		break;
	case G_HERE:
		if (may_lose())
			show_rom(own_rom());
		break;
	case G_LIST:
		picked = code;
		able();
		about_module();
		break;
	case G_SPLIT: if (rom) save_all(); break;
	case G_SAVE: if (rom) save_rom(); break;
	case G_COMPARE: if (rom) compare(); break;
	case G_ONE: if (chosen()) save_one(); break;
	case G_REPLACE: if (chosen()) replace(); break;
	case G_REMOVE: if (chosen()) take_out(); break;
	case G_ADD: if (rom) add(); break;
	case G_UNDO: if (any_change()) undo(); break;
	case G_TOGETHER:
		together = checked;
		if (refresh(chosen() ? chosen()->it : 0))
			say(together ? "As soon as something is changed, the modules move together, so that the free space is in one piece." : "Every module stays where it was.");
		break;
	}
}

static void events(void)
{
	static const char keys[] = "otmsciruan";
	static const char ids[] = {G_OPEN, G_HERE, G_SPLIT, G_SAVE, G_COMPARE, G_ONE, G_REPLACE, G_REMOVE, G_ADD, G_UNDO};
	struct IntuiMessage *m;

	for (;;) {
		if (Wait(1L << win->UserPort->mp_SigBit | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C)
			return;
		while ((m = GT_GetIMsg(win->UserPort))) {
			ULONG class = m->Class, code = m->Code;
			struct Gadget *x = m->IAddress;
			const char *k;

			GT_ReplyIMsg(m);
			if (class == IDCMP_CLOSEWINDOW) {
				if (may_lose())
					return;
			} else if (class == IDCMP_REFRESHWINDOW) {
				GT_BeginRefresh(win);
				draw();
				GT_EndRefresh(win, TRUE);
			} else if (class == IDCMP_NEWSIZE) {
				if (!rebuild())
					return;
			} else if (class == IDCMP_VANILLAKEY) {
				if (code && (k = strchr(keys, code | 32)))
					action(ids[k - keys], 0, 0);
			} else if (class == IDCMP_GADGETUP)
				action(x->GadgetID, code, !!(x->Flags & GFLG_SELECTED));
		}
	}
}

int gui_main(const char *file, const char *second, void *wbstart)
{
	static char full[2][PATHLEN];
	struct WBStartup *wb = wbstart;
	int i, n = 0, rc = 20;

	list_init(&rows);
	list_init(&logs);
	IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37);
	GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37);
	GadToolsBase = OpenLibrary("gadtools.library", 37);
	if (!IntuitionBase || !GfxBase || !GadToolsBase)
		goto end;
	if (file && path_full(file, full[0]))
		n = 1 + (second && path_full(second, full[1]));
	for (i = 1; wb && i < wb->sm_NumArgs && n < 2; i++)     /* a ROM's icon, or two chips' */
		if (NameFromLock(wb->sm_ArgList[i].wa_Lock, full[n], PATHLEN)) {
			path_add(full[n], (char *)wb->sm_ArgList[i].wa_Name);
			n++;
		}
	path_program("", module_dir);
	strcpy(rom_dir, path_exists("DEVS:Kickstarts") == 2 ? "DEVS:Kickstarts" : module_dir);
	if (!open_window()) {
		struct EasyStruct e = {sizeof(e), 0, (UBYTE *)TITLE, (UBYTE *)rm_err, (UBYTE *)"OK"};

		EasyRequestArgs(0, &e, 0, 0);
		goto end;
	}
	if (!rebuild())
		goto end;
	rc = 0;
	if (n)
		show_rom(read_file(full[0], n > 1 ? full[1] : 0));
	else
		say("Open any Kickstart or other Amiga ROM image: it is taken apart into its modules, also when nobody has seen it before. "
		    "It may be plain, byte-swapped, one of a pair of chips, a file with two ROMs, or an Amiga Forever file with your rom.key next to it.");
	events();
end:
	if (win) {
		struct Window *w = win;

		drop_gadgets();
		win = 0;
		CloseWindow(w);
	}
	for (i = 0; rom && i < rom->nparts; i++)
		edit_close(edits + i);
	rom_close(rom);
	free(lines);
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
