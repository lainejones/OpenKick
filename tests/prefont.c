/* SPDX-License-Identifier: MPL-2.0 */
/* prefont: does SetPrefs() with another FontHeight change the default font, and which font new screens and windows get. args: any = without telling */
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase;
static void look(const char *n)
{
	static struct NewScreen ns = { 0, 0, 640, 200, 2, 0, 1, HIRES, CUSTOMSCREEN | SCREENBEHIND }; struct Preferences p; struct Screen *s = OpenScreen(&ns), *w = LockPubScreen(0); struct RastPort rp; struct Window *v;
	GetPrefs(&p, sizeof p); InitRastPort(&rp); v = OpenWindowTags(0, WA_Width, 100, WA_Height, 50, WA_CustomScreen, (ULONG)s, TAG_DONE);
	printf("%s: prefs %d default %d rastport %d screen %d bar %d rp %d window rp %d", n, p.FontHeight, GfxBase->DefaultFont->tf_YSize, rp.Font->tf_YSize, s->Font->ta_YSize, s->BarHeight, s->RastPort.Font->tf_YSize, v->RPort->Font->tf_YSize);
	if (w) { printf("; Workbench %d bar %d", w->Font->ta_YSize, w->BarHeight); UnlockPubScreen(0, w); }
	printf("\n"); fflush(stdout); CloseWindow(v); CloseScreen(s);
}
int main(int c, char **v)
{
	struct Preferences p; int i; static const BYTE h[] = { 8, 9, 8, 9 }; char b[20];
	IntuitionBase = (APTR)OpenLibrary("intuition.library", 36); GfxBase = (APTR)OpenLibrary("graphics.library", 36); look("start");
	for (i = 0; i < 4; i++) { GetPrefs(&p, sizeof p); p.FontHeight = h[i]; SetPrefs(&p, sizeof p, c < 2); sprintf(b, "set %d", h[i]); look(b); }
	CloseWorkBench(); OpenWorkBench(); look("reopened"); return 0;
}
