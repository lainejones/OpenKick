/* SPDX-License-Identifier: MPL-2.0 */
/* setkm FILE - makes a keymap file the default keymap (3.1 has no SetMap), and lists keymap.resource */
#include <exec/types.h>
#include <devices/keymap.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/keymap.h>
#include <stdio.h>

struct Library *KeymapBase;

int main(int argc, char **argv)
{
    struct KeyMapResource *r = OpenResource("keymap.resource");
    struct Node *n;
    BPTR seg;

    if (r)
        for (n = r->kr_List.lh_Head; n->ln_Succ; n = n->ln_Succ)
            printf("resource: %s\n", n->ln_Name);
    KeymapBase = OpenLibrary("keymap.library", 36);
    if (argc < 2 || !KeymapBase || !(seg = LoadSeg(argv[1])))
        return 20;
    SetKeyMapDefault(&((struct KeyMapNode *)BADDR(seg + 1))->kn_KeyMap);     /* stays loaded */
    printf("default: %s\n", ((struct Node *)BADDR(seg + 1))->ln_Name);
    CloseLibrary(KeymapBase);
    return 0;
}
