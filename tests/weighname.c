/* SPDX-License-Identifier: MPL-2.0 */
/* weighname: WeighTAMatch() where a name is missing, empty, in other letters or somewhere else in memory. diskfont.library asks without a name */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <graphics/text.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    static char h[] = "helvetica.font", h2[] = "helvetica.font", H[] = "Helvetica.font", e[] = "", e2[] = "", o[] = "topaz.font", s[] = "helvetica", p[] = "Fonts:helvetica.font"; static char *n[] = { NULL, e, e2, h, h2, H, o, s, p }; static const char *t[] = { "NULL", "empty", "empty2", "helv", "helv2", "Helv", "topaz", "short", "path" }; int i, j;
    printf("wanted\\there"); for (j = 0; j < 9; j++) printf("%8s", t[j]); printf("\n");
    for (i = 0; i < 9; i++) { printf("%-12s", t[i]); for (j = 0; j < 9; j++) { struct TextAttr a = { n[i], 13, 0, 0x40 }, b = { n[j], 11, 0, 0x62 }; printf("%8d", WeighTAMatch((void *)&a, &b, NULL)); } printf("\n"); }
    { struct TextAttr b = { h, 11, 0, 0x62 }; struct TextAttr a = { h, 13, 0, 0x42 }; UBYTE f; printf("name missing there, flags wanted and there:"); b.ta_Name = NULL; for (f = 1; f; f <<= 1) { a.ta_Flags = f; b.ta_Flags = 0; printf(" %d", WeighTAMatch((void *)&a, &b, NULL)); a.ta_Flags = 0; b.ta_Flags = f; printf("/%d", WeighTAMatch((void *)&a, &b, NULL)); } printf("\n"); }
    return 0;
}
