/* SPDX-License-Identifier: MPL-2.0 */
/* the tables GfxBase points to: how much a fetch mode shifts */
#include <proto/graphics.h>
#include <graphics/gfxbase.h>
#include <stdio.h>
int main(void) { struct GfxBase *g = (struct GfxBase *)GfxBase; WORD *w[5]; int i, k; static const char *n[] = { "bwshifts", "StrtFetchMasks", "StopFetchMasks", "Overrun", "RealStops" }; w[0] = g->bwshifts; w[1] = (WORD *)g->StrtFetchMasks; w[2] = (WORD *)g->StopFetchMasks; w[3] = (WORD *)g->Overrun; w[4] = (WORD *)g->RealStops; for (i = 0; i < 5; i++) { printf("%-16s", n[i]); if (!w[i]) printf(" none"); else for (k = 0; k < 4; k++) printf(" %04x", (UWORD)w[i][k]); printf("\n"); } return 0; }
