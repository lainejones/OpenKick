/* SPDX-License-Identifier: MPL-2.0 */
/* menufree - what FreeMenus() of gadtools.library gives back when a program has changed the lists: items and submenus made by another CreateMenus() and hung in, or its own taken out.
 * Prints for each case how much memory is still missing after FreeMenus() of the menu, and what the lists look like in between. The numbers in bytes depend on the version; "all", "none" and "some" do not */
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <stdio.h>

struct Library *GadToolsBase; struct IntuitionBase *IntuitionBase;
static struct NewMenu menu1[] = {{NM_TITLE, "One"}, {NM_ITEM, "a"}, {NM_ITEM, "b"}, {NM_END}}, menusub[] = {{NM_TITLE, "One"}, {NM_ITEM, "a"}, {NM_SUB, "s1"}, {NM_SUB, "s2"}, {NM_ITEM, "b"}, {NM_END}},
	items[] = {{NM_ITEM, "x"}, {NM_ITEM, "y"}, {NM_ITEM, "z"}, {NM_END}}, other[] = {{NM_TITLE, "Two"}, {NM_ITEM, "c"}, {NM_END}};
static ULONG mem(void) { return AvailMem(0); }
static struct Menu *mk(struct NewMenu *n) { return CreateMenus(n, TAG_DONE); }

int main(void)
{
	static const char *name[] = {"nothing changed", "items as submenu of a", "items as submenu of b, the last", "items behind b", "a second menu behind the first", "own submenu taken out", "own item b taken out",
		"own submenu replaced by items", "only items, submenu hung in", "items alone", "first item cleared"};
	ULONG m0, one, two, m; struct Menu *a, *b; struct MenuItem *i; int k, own;

	GadToolsBase = OpenLibrary("gadtools.library", 37); IntuitionBase = (APTR)OpenLibrary("intuition.library", 37);
	for (k = 0; k < 2; k++) { FreeMenus(mk(menusub)); FreeMenus(mk(items)); }
	for (k = 0; k < 11; k++) {
		own = k == 5 || k == 7;
		Forbid();
		m0 = mem(); a = mk(k == 8 || k == 9 ? items : own || k == 10 ? menusub : menu1); one = m0 - mem(); b = k == 0 || k == 5 || k == 6 || k == 9 || k == 10 ? NULL : mk(k == 4 ? other : items); two = m0 - mem() - one;
		i = k == 8 || k == 9 ? (struct MenuItem *)a : a->FirstItem;
		switch (k) {
		case 1: case 7: case 8: i->SubItem = (struct MenuItem *)b; break;
		case 2: i->NextItem->SubItem = (struct MenuItem *)b; break;
		case 3: i->NextItem->NextItem = (struct MenuItem *)b; break;
		case 4: a->NextMenu = b; break;
		case 5: i->SubItem = NULL; break;
		case 6: i->NextItem = NULL; break;
		case 10: a->FirstItem = NULL; break;
		}
		FreeMenus(a); m = m0 - mem();
		Permit();
		printf("%-34s the menu %4ld, the other %4ld, missing afterwards %4ld: %s\n", name[k], one, two, m, !m ? "all freed" : m == two ? "the other is still there" : m == one + two ? "nothing freed" : m < one && !two ? "a part is lost" : "something else");
		if (b && m >= two) { Forbid(); FreeMenus(b); m = m0 - mem(); Permit(); printf("%-34s   the other freed too: missing %ld\n", "", m); }
	}
	CloseLibrary((struct Library *)IntuitionBase); CloseLibrary(GadToolsBase);
	return 0;
}
