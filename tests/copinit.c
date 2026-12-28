/* SPDX-License-Identifier: MPL-2.0 */
/* copinit [MODE]: the list the copper starts every frame with (blanking, sync), after a screen in that mode was opened */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <graphics/copper.h>
#include <intuition/screens.h>
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v)
{
    int k; for (k = 1; k < c; k++) { struct Screen *s = OpenScreenTags(NULL, SA_DisplayID, strtoul(v[k], 0, 16), SA_Depth, 2, TAG_DONE); UWORD *w = (UWORD *)((struct GfxBase *)GfxBase)->copinit; int i; struct GfxBase *g = (struct GfxBase *)GfxBase; if (!s) { printf("%s: no screen\n", v[k]); continue; } Delay(10);
        printf("%s: rows %d of %d, first %d, beamcon %04x\n", v[k], g->current_tot_rows, g->MaxDisplayRow, g->ActiView->DyOffset, g->ActiView ? (UWORD)g->current_monitor->BeamCon0 : 0); for (i = 0; i < (int)sizeof(struct copinit) / 4; i++) if (w[i * 2] < 0x120 || w[i * 2] > 0x140) printf(" %03x=%04x", w[i * 2], w[i * 2 + 1]); printf("\n"); CloseScreen(s); }
    return 0;
}
