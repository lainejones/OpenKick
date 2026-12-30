/* SPDX-License-Identifier: MPL-2.0 */
/* usamaps - the keymaps in keymap.resource against each other: every key with every qualifier through MapRawKey(), and whether it repeats and is caps-lockable */
#include <exec/types.h>
#include <exec/lists.h>
#include <devices/keymap.h>
#include <devices/inputevent.h>
#include <proto/exec.h>
#include <proto/keymap.h>
#include <stdio.h>
#include <string.h>
struct Library *KeymapBase;
static int map(struct KeyMap *m, int c, int q, char *b) { struct InputEvent e; memset(&e, 0, sizeof(e)); e.ie_Class = IECLASS_RAWKEY; e.ie_Code = c; e.ie_Qualifier = q; return MapRawKey(&e, b, 40, m); }
static void out(int n, char *b) { int i; for (i = 0; i < n; i++) printf(" %02x", (UBYTE)b[i]); if (n < 1) printf(" (%d)", n); }
int main(void)
{
    struct KeyMapResource *r = OpenResource("keymap.resource"); struct Node *n; struct KeyMap *m[8]; char *nm[8]; int k = 0, i, c, q, bad = 0; unsigned long h; char a[40], b[40]; static int qs[] = { 0, 1, 4, 8, 9, 16, 17, 24, 25, 0x100, 0x80 };
    KeymapBase = OpenLibrary("keymap.library", 36); for (n = r->kr_List.lh_Head; n->ln_Succ && k < 8; n = n->ln_Succ) { nm[k] = n->ln_Name; m[k++] = &((struct KeyMapNode *)n)->kn_KeyMap; }
    for (i = 0; i < k; i++) { for (h = 0, c = 0; c < 0x78; c++) for (q = 0; q < 11; q++) { int l = map(m[i], c, qs[q], a), x; h = h * 31 + l; for (x = 0; x < l; x++) h = h * 31 + (UBYTE)a[x]; }
        for (c = 0; c < 8; c++) h = h * 31 + m[i]->km_LoCapsable[c]; for (c = 0; c < 8; c++) h = h * 31 + m[i]->km_LoRepeatable[c]; for (c = 0; c < 7; c++) h = h * 31 + m[i]->km_HiCapsable[c]; for (c = 0; c < 7; c++) h = h * 31 + m[i]->km_HiRepeatable[c]; printf("%s sum %08lx\n", nm[i], h); }
    for (i = 1; i < k; i++) { for (c = 0; c < 0x78; c++) for (q = 0; q < 11; q++) { int l = map(m[0], c, qs[q], a), o = map(m[i], c, qs[q], b); if ((l != o || (l > 0 && memcmp(a, b, l))) && bad++ < 60) { printf("key %02x qual %03x %s", c, qs[q], nm[0]); out(l, a); printf("  %s", nm[i]); out(o, b); printf("\n"); } }
        if (memcmp(m[0]->km_LoCapsable, m[i]->km_LoCapsable, 8) || memcmp(m[0]->km_HiCapsable, m[i]->km_HiCapsable, 7)) printf("capsable differs\n"); if (memcmp(m[0]->km_LoRepeatable, m[i]->km_LoRepeatable, 8) || memcmp(m[0]->km_HiRepeatable, m[i]->km_HiRepeatable, 7)) printf("repeatable differs\n"); }
    printf("%d differences\n", bad); return 0;
}
