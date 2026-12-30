/* SPDX-License-Identifier: MPL-2.0 */
/* reqsize - EasyRequest windows on screens of every kind: window, buttons, ground, frame and text, by the size of the screen's pixels. Modes without a monitor say "no screen". tests/reqsize.py */
#include <exec/types.h>
#include <intuition/intuition.h>
#include <graphics/modeid.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <stdio.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase;
int main(void)
{
    static const struct { const char *n; ULONG id; WORD w, h; } m[] = { {"lores",0,320,200},{"hires",HIRES_KEY,640,200},{"super",SUPER_KEY,1280,200},{"superlace",SUPERLACE_KEY,1280,400},{"dblpalsh",DBLPAL_MONITOR_ID|0x8020,1280,256},{"vgasuper72l",SUPER72_MONITOR_ID|0x8000,400,300},{"vgalores",VGA_MONITOR_ID|0x0004,160,480},{"vgaproduct",VGAPRODUCT_KEY,640,480},{"vgaproductlace",VGAPRODUCTLACE_KEY,640,960},{"dblpallores",DBLPALLORES_KEY,320,256},{"dblpalhires",DBLPALHIRES_KEY,640,256},{"dblpalhiresff",DBLPALHIRESFF_KEY,640,512},{"dblpallace",DBLPALHIRESLACE_KEY,640,1024},{"dblpalloresff",DBLPALLORESFF_KEY,320,512},{"euro72",EURO72PRODUCT_KEY,640,400},{"euro72dbl",EURO72PRODUCTDBL_KEY,640,200},{"super72",SUPER72_MONITOR_ID|0x8020,800,300},{"euro36lace",EURO36_MONITOR_ID|0x8004,640,400} };
    static const struct { const char *title, *text, *gad; } c[] = { {"Title","One line","Yes|No"},{"Title","One\nTwo\nThree","Yes|No"},{"Title","A rather long line of text to be wider than all","Ok"},{"Title","x","Ok"},{"A long title that decides the width","x","Ok"},{"T","x","One|Two|Three|Four"},{"T","","A|"},{"T","a\n\nb","Yes|No"}, {"Twelve chars","","A"}, {"Twenty characters ab","","A"} };
    static struct TextAttr fa[3] = { {"topaz.font",8,0,0},{"topaz.font",9,0,0},{"topaz.font",11,0,0} }; int i, k, q; struct Library *DiskfontBase = OpenLibrary("diskfont.library", 0);
    if (DiskfontBase) { extern struct TextFont *odf(struct Library *, struct TextAttr *); odf(DiskfontBase, &fa[2]); }
    IntuitionBase = (void *)OpenLibrary("intuition.library", 39); GfxBase = (void *)OpenLibrary("graphics.library", 39);
    for (i = 0; i < 18; i++) for (q = 0; q < 1; q++) {
        struct Screen *s = OpenScreenTags(NULL, SA_DisplayID, m[i].id, SA_Width, m[i].w, SA_Height, m[i].h, SA_Depth, 2, SA_Font, (ULONG)&fa[q], SA_Pens, (ULONG)"\377\377", SA_Title, (ULONG)"t", TAG_DONE); struct Window *w; struct DrawInfo *d;
        if (!s) { printf("%s: no screen\n", m[i].n); continue; }
        w = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Width, 100, WA_Height, 50, TAG_DONE); d = GetScreenDrawInfo(s);
        for (k = 0; k < 10; k++) {
            struct EasyStruct e = { sizeof(e), 0, (STRPTR)c[k].title, (STRPTR)c[k].text, (STRPTR)c[k].gad }; struct Window *r = BuildEasyRequestArgs(w, &e, 0, NULL);
            if ((ULONG)r > 1) { struct Gadget *g = r->FirstGadget; printf("%s res %d,%d flags %x modes %x f%d case %d: %dx%d bot %d", m[i].n, d->dri_Resolution.X, d->dri_Resolution.Y, s->Flags, s->ViewPort.Modes, d->dri_Font->tf_YSize, k, r->Width, r->Height, r->BorderBottom); for (; g; g = g->NextGadget) if (g->GadgetType & GTYP_SYSTYPEMASK) printf(" sys%x %d", g->GadgetType, g->Width); else { if (g->Width) { printf(" [%d,%d %dx%d]", g->LeftEdge, g->TopEdge, g->Width, g->Height); } else { struct Image *im = g->GadgetRender; for (; im; im = im->NextImage) printf(" (%d,%d %dx%d d%d)", im->LeftEdge, im->TopEdge, im->Width, im->Height, im->Depth); } } printf("\n"); FreeSysRequest(r); }
        }
        FreeScreenDrawInfo(s, d); CloseWindow(w); CloseScreen(s);
    }
    return 0;
}
struct TextFont *odf(struct Library *b, struct TextAttr *t) { register struct Library *a6 __asm("a6") = b; register struct TextAttr *a0 __asm("a0") = t; register struct TextFont *d0 __asm("d0"); __asm volatile("jsr a6@(-30:W)" : "=r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory"); return d0; }
