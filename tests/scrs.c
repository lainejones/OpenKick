/* SPDX-License-Identifier: MPL-2.0 */
/* scrs: the screens that are open, front one first */
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <intuition/intuitionbase.h>
#include <stdio.h>
int main(void)
{
    ULONG l = LockIBase(0); struct Screen *s = ((struct IntuitionBase *)IntuitionBase)->FirstScreen; static struct { LONG w, h, d, id, f; char t[40]; } r[8]; int n = 0, i, k;
    for (; s && n < 8; s = s->NextScreen, n++) { r[n].w = s->Width; r[n].h = s->Height; r[n].d = GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH); r[n].id = GetVPModeID(&s->ViewPort); r[n].f = s->Flags; for (k = 0; k < 39 && s->Title && s->Title[k]; k++) r[n].t[k] = s->Title[k]; }
    UnlockIBase(l); for (i = 0; i < n; i++) printf("%dx%dx%d mode %x flags %x '%s'\n", (int)r[i].w, (int)r[i].h, (int)r[i].d, (int)r[i].id, (int)r[i].f, r[i].t); printf("screens %d\n", n); return 0;
}
