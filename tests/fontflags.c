/* SPDX-License-Identifier: MPL-2.0 */
/* fontflags NAME SIZE: OpenDiskFont() with each flag wanted, and what comes back; then the same from memory with OpenFont() */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/diskfont.h>
#include <graphics/text.h>
#include <stdio.h>
#include <stdlib.h>
struct Library *DiskfontBase;
int main(int c, char **v)
{
    static const UBYTE f[] = { 0, 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x22, 0x42, 0x60, 0x62 }; int i, k; if (c < 3 || !(DiskfontBase = OpenLibrary("diskfont.library", 0))) return 20;
    for (k = 0; k < 2; k++) for (i = 0; i < 13; i++) {
        struct TextAttr a = { v[1], atoi(v[2]), 0, f[i] }; struct TextFont *t = k ? OpenFont(&a) : OpenDiskFont(&a);
        printf("%s flags %02x: ", k ? "OpenFont" : "OpenDiskFont", f[i]); if (t) printf("size %d style %02x flags %02x, %d users\n", t->tf_YSize, t->tf_Style, t->tf_Flags, t->tf_Accessors); else printf("none\n"); if (t) CloseFont(t); if (!k) { struct TextFont *r; Forbid(); if ((r = (struct TextFont *)FindName(&GfxBase->TextFonts, v[1])) && !r->tf_Accessors) RemFont(r), (void)0; Permit(); }
    }
    return 0;
}
