/* SPDX-License-Identifier: MPL-2.0 */
/* pubscr WIDTH HEIGHT - a screen of that size with topaz 8, where programs open their windows, until Ctrl-C (for tests/setupwin.py) */
#undef NO_INLINE_STDARG
#include <exec/types.h>
#include <intuition/screens.h>
#include <graphics/modeid.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <stdlib.h>

struct IntuitionBase *IntuitionBase;

int main(int c, char **v)
{
    static struct TextAttr topaz = { (STRPTR)"topaz.font", 8, 0, 0 };
    static UWORD pens[] = { 0, 1, 1, 2, 1, 3, 1, 0, 2, (UWORD)~0 };
    LONG w = c > 1 ? atol(v[1]) : 640, h = c > 2 ? atol(v[2]) : 256;
    struct Screen *s;
    if (!(IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37))) return 20;
    s = OpenScreenTags(NULL, SA_Width, w, SA_Height, h, SA_Depth, 2, SA_DisplayID, h > 256 ? HIRESLACE_KEY : HIRES_KEY, SA_Font, (ULONG)&topaz,
        SA_PubName, (ULONG)"TEST", SA_Title, (ULONG)"DiskSetup's test", SA_Pens, (ULONG)pens, SA_Overscan, OSCAN_TEXT, SA_AutoScroll, TRUE, TAG_DONE);
    if (s) {
        PubScreenStatus(s, 0);
        SetDefaultPubScreen("TEST");
        Wait(SIGBREAKF_CTRL_C);
        SetDefaultPubScreen(NULL);
        while (!CloseScreen(s)) Delay(25);
    }
    CloseLibrary((struct Library *)IntuitionBase);
    return s ? 0 : 10;
}
