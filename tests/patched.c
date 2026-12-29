/* SPDX-License-Identifier: MPL-2.0 */
/* patched: calls of the libraries in the ROM that lead somewhere else now, that is to a patch. By offset */
#include <proto/exec.h>
#include <exec/execbase.h>
#include <stdio.h>
int main(void)
{
    static const char *n[] = { "exec.library", "graphics.library", "layers.library", "intuition.library", "icon.library", "workbench.library", "dos.library", "gadtools.library", "utility.library" }; int i, k;
    for (i = 0; i < 9; i++) { struct Library *l = OpenLibrary((STRPTR)n[i], 0); ULONG here = 0; if (!l) { printf("%s none\n", n[i]); continue; }
        printf("%s %d.%d:", n[i], l->lib_Version, l->lib_Revision); for (k = 6; k <= l->lib_NegSize; k += 6) { UWORD *v = (UWORD *)((UBYTE *)l - k); ULONG to = *(ULONG *)(v + 1); if (v[0] != 0x4ef9) continue; if (to < 0xe00000 || to >= 0x1000000) printf(" %d", -k); else here++; } printf(" (%ld in the ROM)\n", here); CloseLibrary(l); }
    return 0;
}
