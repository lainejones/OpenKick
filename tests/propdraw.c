/* proptest - propgclass in a window: which changes are drawn at once (OM_SET, OM_UPDATE), and what the method returns */
#include <exec/types.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <intuition/icclass.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <stdio.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase;
static struct Window *w; static struct Gadget *g;
static ULONG sum(void) { ULONG s = 0; int x, y; WaitBlit(); for (y = 20; y < 110; y++) for (x = 20; x < 40; x += 3) s = s * 31 + ReadPixel(w->RPort, x, y); return s; }
static void go(const char *n, ULONG m, ULONG t1, ULONG v1, ULONG t2, ULONG v2)
{
    ULONG a = sum(), b, r, c; struct TagItem t[3]; struct opUpdate u; t[0].ti_Tag = t1; t[0].ti_Data = v1; t[1].ti_Tag = t2; t[1].ti_Data = v2; t[2].ti_Tag = TAG_DONE;
    u.MethodID = m; u.opu_AttrList = t; u.opu_GInfo = 0; u.opu_Flags = 0; r = DoGadgetMethodA(g, w, NULL, (Msg)&u); b = sum(); RefreshGList(g, w, NULL, 1); c = sum();
    printf("%-26s returns %ld, %s%s\n", n, r, a != b ? "drawn" : "not drawn", b != c ? ", a refresh changes it" : "");
}
int main(void)
{
    IntuitionBase = (void *)OpenLibrary("intuition.library", 39); GfxBase = (void *)OpenLibrary("graphics.library", 39);
    w = OpenWindowTags(NULL, WA_Left, 20, WA_Top, 20, WA_Width, 200, WA_Height, 130, WA_Activate, 1, TAG_DONE);
    g = NewObject(NULL, "propgclass", GA_Left, 20, GA_Top, 20, GA_Width, 20, GA_Height, 90, PGA_Freedom, FREEVERT, PGA_NewLook, 1, PGA_Total, 1, PGA_Visible, 1, PGA_Top, 0, TAG_DONE);
    AddGList(w, g, -1, 1, NULL); RefreshGList(g, w, NULL, 1);
    go("SET total 96 visible 45", OM_SET, PGA_Total, 96, PGA_Visible, 45); go("SET visible 20", OM_SET, PGA_Visible, 20, TAG_IGNORE, 0); go("SET visible 20 again", OM_SET, PGA_Visible, 20, TAG_IGNORE, 0);
    go("SET total 40", OM_SET, PGA_Total, 40, TAG_IGNORE, 0); go("SET top 5", OM_SET, PGA_Top, 5, TAG_IGNORE, 0); go("SET top 5 again", OM_SET, PGA_Top, 5, TAG_IGNORE, 0); go("SET top 9 total 80", OM_SET, PGA_Top, 9, PGA_Total, 80);
    go("UPDATE total 60 visible 30", OM_UPDATE, PGA_Total, 60, PGA_Visible, 30); go("UPDATE visible 10", OM_UPDATE, PGA_Visible, 10, TAG_IGNORE, 0); go("UPDATE top 20", OM_UPDATE, PGA_Top, 20, TAG_IGNORE, 0); go("UPDATE visible 10 again", OM_UPDATE, PGA_Visible, 10, TAG_IGNORE, 0); go("UPDATE total 25", OM_UPDATE, PGA_Total, 25, TAG_IGNORE, 0);
    RemoveGList(w, g, 1); DisposeObject(g); CloseWindow(w); return 0;
}
