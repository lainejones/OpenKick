/* SPDX-License-Identifier: MPL-2.0 */
/* winflags: which flags of a window a program can set itself, one after the other, in NewWindow and in WA_Flags */
#include <proto/exec.h>
#include <proto/intuition.h>
#include <stdio.h>
int main(void)
{
    int k, i; ULONG none = 0;
    for (k = 0; k < 3; k++) for (i = 0; i < 33; i++) {
        static struct NewWindow nw; struct Window *w; ULONG f = i < 32 ? 1UL << i : 0; if (f == WFLG_BACKDROP && 0) continue;
        nw.LeftEdge = 10; nw.TopEdge = 20; nw.Width = 200; nw.Height = 80; nw.MinWidth = nw.MinHeight = 50; nw.MaxWidth = nw.MaxHeight = 400; nw.Type = WBENCHSCREEN; nw.Flags = f & ~WFLG_NW_EXTENDED;
        if (k == 0) w = OpenWindow(&nw); else if (k == 1) { nw.Flags = 0; w = OpenWindowTags(&nw, WA_Flags, f, TAG_END); } else w = OpenWindowTags(NULL, WA_Width, 200, WA_Height, 80, WA_Flags, f, TAG_END);
        if (!w) { printf("%d %08lx none\n", k, f); continue; }
        if (i == 32) none = w->Flags;
        printf("%d %08lx -> %08lx\n", k, f, w->Flags & ~(WFLG_WINDOWACTIVE)); CloseWindow(w);
    }
    (void)none; return 0;
}
