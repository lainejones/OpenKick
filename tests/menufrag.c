/* SPDX-License-Identifier: MPL-2.0 */
/* menufrag - what CreateMenus() makes of tables that are only a part of a menu, or in a wrong order: T title, I item, S subitem, each with its place in the table as the label.
 * Prints the lists, the error and where LayoutMenuItems() puts the first ones. Lupe builds its submenus from tables of one S */
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <stdio.h>
#include <string.h>

struct Library *GadToolsBase; struct IntuitionBase *IntuitionBase;
static const char *cases[] = { "", "T", "I", "S", "SS", "SSS", "SI", "SIS", "SIIS", "SSI", "ST", "STI", "SIT", "IS", "ISS", "ISI", "ISIS", "IT", "IST", "TS", "TSS", "TSI", "TSIS", "TIS", "TISTS", "TISTIS", NULL };
static char names[16][4];
static const char *label(struct MenuItem *i) { return i->Flags & ITEMTEXT && i->ItemFill ? (char *)((struct IntuiText *)i->ItemFill)->IText : "?"; }
static void list(struct MenuItem *i) { int n = 0; for (; i && n < 20; i = i->NextItem, n++) { struct IntuiText *t = i->ItemFill; printf("%s%s%s", n ? " " : "", label(i), t->NextText ? ">" : ""); if (i->SubItem) { printf("("); list(i->SubItem); printf(")"); } } }

int main(void)
{
	struct Screen *s; APTR vi; int k, j, full;
	GadToolsBase = OpenLibrary("gadtools.library", 37); IntuitionBase = (APTR)OpenLibrary("intuition.library", 37);
	s = LockPubScreen(NULL); vi = GetVisualInfo(s, TAG_DONE);
	for (full = 0; full < 2; full++) for (k = 0; cases[k]; k++) {
		struct NewMenu n[17]; ULONG err = 99; struct Menu *m, *r; LONG was, now;
		memset(n, 0, sizeof(n));
		for (j = 0; cases[k][j]; j++) { sprintf(names[j], "%c%d", cases[k][j], j); n[j].nm_Type = cases[k][j] == 'T' ? NM_TITLE : cases[k][j] == 'I' ? NM_ITEM : NM_SUB; n[j].nm_Label = names[j]; n[j].nm_UserData = (APTR)(j + 1); }
		n[j].nm_Type = NM_END;
		was = AvailMem(0);
		m = CreateMenus(n, GTMN_SecondaryError, (ULONG)&err, full ? GTMN_FullMenu : TAG_IGNORE, TRUE, TAG_DONE);
		printf("%-7s%s error %lu: ", cases[k], full ? " full" : "", err);
		if (!m) printf("nothing");
		else if (cases[k][0] == 'T') for (r = m; r; r = r->NextMenu) { printf("[%s: ", r->MenuName); list(r->FirstItem); printf("]"); }
		else {
			struct MenuItem *i = (struct MenuItem *)m; list(i);
			printf(", layout %ld", LayoutMenuItems(i, vi, TAG_DONE)); for (j = 0; i && j < 3; i = i->NextItem, j++) printf(" %d,%d %dx%d user %ld", i->LeftEdge, i->TopEdge, i->Width, i->Height, (LONG)GTMENUITEM_USERDATA(i));
		}
		if (m) FreeMenus(m);
		now = AvailMem(0); printf("%s\n", now == was ? "" : " MEMORY");
	}
	FreeVisualInfo(vi); UnlockPubScreen(NULL, s); CloseLibrary((struct Library *)IntuitionBase); CloseLibrary(GadToolsBase);
	return 0;
}
