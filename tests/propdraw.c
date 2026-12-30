/* propdraw - propgclass in a window: which changes are drawn at once (OM_SET, OM_UPDATE), how often it is told to draw, and what the method returns */
#include <exec/types.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <intuition/icclass.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <intuition/classes.h>
#include <stdio.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase;
static struct Window *w; static struct Gadget *g; static int calls;
typedef ULONG (*disp)(register struct IClass *cl __asm("a0"), register Object *o __asm("a2"), register Msg m __asm("a1"));
static ULONG count(register struct IClass *cl __asm("a0"), register Object *o __asm("a2"), register Msg m __asm("a1")) { if (m->MethodID == GM_RENDER) calls++; return ((disp)cl->cl_Super->cl_Dispatcher.h_Entry)(cl->cl_Super, o, m); }
static ULONG sum(void) { ULONG s = 0; int x, y; WaitBlit(); for (y = 20; y < 110; y++) for (x = 20; x < 40; x += 3) s = s * 31 + ReadPixel(w->RPort, x, y); return s; }
static void go(const char *n, ULONG m, ULONG t1, ULONG v1, ULONG t2, ULONG v2)
{
    ULONG a = sum(), b, r, c; struct TagItem t[3]; struct opUpdate u; t[0].ti_Tag = t1; t[0].ti_Data = v1; t[1].ti_Tag = t2; t[1].ti_Data = v2; t[2].ti_Tag = TAG_DONE;
    u.MethodID = m; u.opu_AttrList = t; u.opu_GInfo = 0; u.opu_Flags = 0; calls = 0; r = DoGadgetMethodA(g, w, NULL, (Msg)&u); b = sum(); { int k = calls; RefreshGList(g, w, NULL, 1); c = sum(); calls = k; }
    printf("%-26s returns %lu, told %d, %s%s\n", n, r, calls, a != b ? "drawn" : "not drawn", b != c ? ", a refresh changes it" : "");
}
int main(void)
{
    struct IClass *cl; int k;
    IntuitionBase = (void *)OpenLibrary("intuition.library", 39); GfxBase = (void *)OpenLibrary("graphics.library", 39);
    w = OpenWindowTags(NULL, WA_Left, 20, WA_Top, 20, WA_Width, 200, WA_Height, 130, WA_Activate, 1, TAG_DONE);
    cl = MakeClass(NULL, "propgclass", NULL, 0, 0); cl->cl_Dispatcher.h_Entry = (ULONG (*)())count;
    for (k = 0; k < 2; k++) {
    printf(k ? "a class of its own on top: 3.1 returns 1 and does not draw, ours draws and returns 0\n" : "propgclass\n");
    g = NewObject(k ? cl : NULL, k ? NULL : "propgclass", GA_Left, 20, GA_Top, 20, GA_Width, 20, GA_Height, 90, PGA_Freedom, FREEVERT, PGA_NewLook, 1, PGA_Total, 1, PGA_Visible, 1, PGA_Top, 0, TAG_DONE);
    AddGList(w, g, -1, 1, NULL); RefreshGList(g, w, NULL, 1);
    go("SET total 96 visible 45", OM_SET, PGA_Total, 96, PGA_Visible, 45); go("SET visible 20", OM_SET, PGA_Visible, 20, TAG_IGNORE, 0); go("SET visible 20 again", OM_SET, PGA_Visible, 20, TAG_IGNORE, 0);
    go("SET total 40", OM_SET, PGA_Total, 40, TAG_IGNORE, 0); go("SET top 5", OM_SET, PGA_Top, 5, TAG_IGNORE, 0); go("SET top 5 again", OM_SET, PGA_Top, 5, TAG_IGNORE, 0); go("SET top 9 total 80", OM_SET, PGA_Top, 9, PGA_Total, 80);
    go("UPDATE total 60 visible 30", OM_UPDATE, PGA_Total, 60, PGA_Visible, 30); go("UPDATE visible 10", OM_UPDATE, PGA_Visible, 10, TAG_IGNORE, 0); go("UPDATE top 20", OM_UPDATE, PGA_Top, 20, TAG_IGNORE, 0); go("UPDATE visible 10 again", OM_UPDATE, PGA_Visible, 10, TAG_IGNORE, 0); go("UPDATE total 25", OM_UPDATE, PGA_Total, 25, TAG_IGNORE, 0);
    /* the direction with and without the numbers; numbers that leave the knob where it is */
    go("total 90 visible 30", OM_SET, PGA_Total, 90, PGA_Visible, 30); go("free horiz", OM_SET, PGA_Freedom, FREEHORIZ, TAG_IGNORE, 0); go("free horiz again", OM_SET, PGA_Freedom, FREEHORIZ, TAG_IGNORE, 0); go("total 90 again", OM_SET, PGA_Total, 90, TAG_IGNORE, 0); go("free vert, total 90", OM_SET, PGA_Freedom, FREEVERT, PGA_Total, 90);
    go("free horiz, total 50", OM_SET, PGA_Freedom, FREEHORIZ, PGA_Total, 50); go("free vert, visible 20", OM_SET, PGA_Freedom, FREEVERT, PGA_Visible, 20); go("visible 10, free horiz", OM_SET, PGA_Visible, 10, PGA_Freedom, FREEHORIZ); go("free vert, top same", OM_SET, PGA_Freedom, FREEVERT, PGA_Top, 20); go("free horiz, top 7", OM_SET, PGA_Freedom, FREEHORIZ, PGA_Top, 7); go("free both", OM_SET, PGA_Freedom, FREEHORIZ | FREEVERT, TAG_IGNORE, 0); go("free both, total 60", OM_SET, PGA_Freedom, FREEHORIZ | FREEVERT, PGA_Total, 60); go("free vert, visible 11", OM_SET, PGA_Freedom, FREEVERT, PGA_Visible, 11);
    go("total 5 visible 10", OM_SET, PGA_Total, 5, PGA_Visible, 10); go("total 6", OM_SET, PGA_Total, 6, TAG_IGNORE, 0); go("visible 12", OM_SET, PGA_Visible, 12, TAG_IGNORE, 0); go("top 3, all visible", OM_SET, PGA_Top, 3, TAG_IGNORE, 0); go("borderless", OM_SET, PGA_Borderless, 1, TAG_IGNORE, 0); go("newlook off", OM_SET, PGA_NewLook, 0, TAG_IGNORE, 0);
    RemoveGList(w, g, 1); DisposeObject(g); }
    FreeClass(cl); CloseWindow(w); return 0;
}
