/* SPDX-License-Identifier: MPL-2.0 */
/* grab FILE: the screen in front, as it is in memory: width, height (WORDs), 256 colours of 3 bytes, then a byte for each pixel. tests/grab.py makes a PNG of it */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <intuition/intuitionbase.h>
#include <string.h>
int main(int c, char **v)
{
    struct IntuitionBase *b = (struct IntuitionBase *)IntuitionBase; struct Screen *s = b->FirstScreen; static UBYTE line[2064], pal[768]; static ULONG rgb[768]; struct RastPort rp; struct BitMap *t; UWORD size[2]; BPTR f; LONG y, i; if (c < 2 || !s || s->Width > 2048) return 20;
    InitRastPort(&rp); rp.BitMap = s->RastPort.BitMap; if (!(t = AllocBitMap(s->Width + 16, 1, 8, 0, NULL))) return 20; { struct RastPort tmp; InitRastPort(&tmp); tmp.BitMap = t; if (!(f = Open(v[1], MODE_NEWFILE))) { FreeBitMap(t); return 20; } size[0] = s->Width; size[1] = s->Height; Write(f, size, 4); i = s->ViewPort.ColorMap->Count; if (i > 256) i = 256; GetRGB32(s->ViewPort.ColorMap, 0, i, rgb); for (i = 0; i < 768; i++) pal[i] = rgb[i] >> 24; Write(f, pal, 768); for (y = 0; y < s->Height; y++) { memset(line, 0, sizeof(line)); ReadPixelLine8(&rp, 0, y, s->Width, line, &tmp); Write(f, line, s->Width); } Close(f); }
    WaitBlit(); FreeBitMap(t); return 0;
}
