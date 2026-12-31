/* SPDX-License-Identifier: MPL-2.0 */
/* gtshow - list views whose chosen line is shown in another gadget (GTLV_ShowSelected): a STRING or an INTEGER gadget, as asl.library's font requester has it for the sizes; other kinds and widths; what stands in it */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <stdio.h>
#include <string.h>
static struct Node n[6]; static struct List list; static const char *const text[6] = { "8", "11", "abc", "12x", "", "-7" };
static void say(const char *what, struct Gadget *s) { struct StringInfo *i = s->SpecialInfo; printf("%s: \"%s\" long %ld pos %d disp %d chars %d\n", what, i->Buffer, i->LongInt, i->BufferPos, i->DispPos, i->MaxChars); }
int main(void)
{
    struct Screen *s = LockPubScreen(NULL); APTR vi = GetVisualInfoA(s, NULL); static const struct TextAttr topaz = { "topaz.font", 8 }; struct NewGadget g; struct Gadget *first, *c, *in, *l; int k, w, i; struct Window *win; char b[40];
    list.lh_Head = (struct Node *)&list.lh_Tail; list.lh_TailPred = (struct Node *)&list.lh_Head; for (i = 0; i < 6; i++) { n[i].ln_Name = (char *)text[i]; AddTail(&list, &n[i]); }
    for (k = 0; k < NUM_KINDS; k++) for (w = -8; w <= 8; w += 8) {
        static const char *cy[] = { "a", "b", NULL }; if (k == 10) continue; memset(&g, 0, sizeof(g)); g.ng_VisualInfo = vi; g.ng_TextAttr = (struct TextAttr *)&topaz; g.ng_LeftEdge = 20; g.ng_TopEdge = 20; g.ng_Width = 100 + w; g.ng_Height = 14; first = NULL; c = CreateContext(&first);
        in = CreateGadget(k, c, &g, GTCY_Labels, (ULONG)cy, GTMX_Labels, (ULONG)cy, TAG_DONE); g.ng_Width = 100; g.ng_Height = 80; l = in ? CreateGadget(LISTVIEW_KIND, in, &g, GTLV_Labels, (ULONG)&list, GTLV_ShowSelected, (ULONG)in, TAG_DONE) : NULL; if (!in || k == STRING_KIND || k == INTEGER_KIND) printf("kind %d width %d: %s, list %s\n", k, 100 + w, in ? "made" : "not made", l ? "made" : "refused"); if (l && (k == STRING_KIND || k == INTEGER_KIND)) printf("  at %d %d %d %d\n", in->LeftEdge, in->TopEdge, in->Width, in->Height); FreeGadgets(first);
    }
    for (k = INTEGER_KIND; k <= STRING_KIND; k++) {
        if (k != STRING_KIND && k != INTEGER_KIND) continue;
        memset(&g, 0, sizeof(g)); g.ng_VisualInfo = vi; g.ng_TextAttr = (struct TextAttr *)&topaz; g.ng_LeftEdge = 20; g.ng_TopEdge = 20; g.ng_Width = 100; g.ng_Height = 14; first = NULL; c = CreateContext(&first);
        in = CreateGadget(k, c, &g, GTIN_MaxChars, 2, GTST_MaxChars, 2, GTIN_Number, 5, GTST_String, (ULONG)"5", TAG_DONE); g.ng_Height = 80; l = CreateGadget(LISTVIEW_KIND, in, &g, GTLV_Labels, (ULONG)&list, GTLV_ShowSelected, (ULONG)in, TAG_DONE); printf("kind %d\n", k); if (!l) { printf("refused\n"); continue; } say("made", in);
        win = OpenWindowTags(NULL, WA_Width, 200, WA_Height, 150, WA_Gadgets, (ULONG)first, WA_IDCMP, LISTVIEWIDCMP, TAG_DONE); GT_RefreshWindow(win, NULL);
        for (i = 0; i < 7; i++) { GT_SetGadgetAttrs(l, win, NULL, GTLV_Selected, i == 6 ? ~0UL : i, TAG_DONE); sprintf(b, "line %d", i == 6 ? -1 : i); say(b, in); }
        GT_SetGadgetAttrs(l, win, NULL, GTLV_Selected, 1, TAG_DONE); GT_SetGadgetAttrs(l, win, NULL, GTLV_Labels, ~0UL, TAG_DONE); say("no list", in); GT_SetGadgetAttrs(l, win, NULL, GTLV_Labels, (ULONG)&list, TAG_DONE); say("back", in); GT_SetGadgetAttrs(l, win, NULL, GTLV_Labels, (ULONG)&list, GTLV_Selected, 0, TAG_DONE); say("both", in);
        GT_SetGadgetAttrs(in, win, NULL, GTST_String, (ULONG)"77", TAG_DONE); say("GTST_String", in); GT_SetGadgetAttrs(in, win, NULL, GTIN_Number, 33, TAG_DONE); say("GTIN_Number", in); GT_SetGadgetAttrs(l, win, NULL, GTLV_Selected, 0, TAG_DONE); say("same line", in);
        CloseWindow(win); FreeGadgets(first);
    }
    FreeVisualInfo(vi); UnlockPubScreen(NULL, s); return 0;
}
