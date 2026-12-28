/* SPDX-License-Identifier: MPL-2.0 */
/* nocfg: the preferences, fonts and pointer a disk without devs/system-configuration gets (delete the file from the test drawer first) */
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#include <intuition/preferences.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase;
static void hex(const char *t, void *p, int n) { UBYTE *b = p; int i; printf("%s", t); for (i = 0; i < n; i++) printf("%s%02x", i % 32 ? "" : "\n  ", b[i]); printf("\n"); }
int main(void)
{
	static struct Preferences d, g; struct Screen *s; struct TextAttr ta; BPTR l;
	IntuitionBase = (APTR)OpenLibrary("intuition.library", 0); GfxBase = (APTR)OpenLibrary("graphics.library", 0);
	l = Lock("SYS:devs/system-configuration", -2); printf("file: %s\n", l ? "yes" : "no"); if (l) UnLock(l);
	GetDefPrefs(&d, sizeof d); GetPrefs(&g, sizeof g);
	hex("default", &d, sizeof d); hex("now", &g, sizeof g);
	printf("default font %s %d\n", GfxBase->DefaultFont->tf_Message.mn_Node.ln_Name, GfxBase->DefaultFont->tf_YSize);
	s = LockPubScreen(0);
	if (s) { printf("screen %d,%d %dx%d depth %d bar %d font %s %d rp %s %d title %s\n", s->LeftEdge, s->TopEdge, s->Width, s->Height, s->BitMap.Depth, s->BarHeight, s->Font->ta_Name, s->Font->ta_YSize, s->RastPort.Font->tf_Message.mn_Node.ln_Name, s->RastPort.Font->tf_YSize, s->Title);
		{ int i; ULONG c[3]; for (i = 0; i < 4; i++) { GetRGB32(s->ViewPort.ColorMap, i, 1, c); printf("colour %d %08lx %08lx %08lx\n", i, c[0], c[1], c[2]); } for (i = 17; i < 20; i++) { GetRGB32(s->ViewPort.ColorMap, i, 1, c); printf("colour %d %08lx %08lx %08lx\n", i, c[0], c[1], c[2]); } }
		UnlockPubScreen(0, s); }
	return 0;
}
