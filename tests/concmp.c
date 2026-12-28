/* SPDX-License-Identifier: MPL-2.0 */
/* concmp: what console.device draws, answers and keeps in its unit, for comparing two ROMs. It reads the window back as text with colours.
 * concmp fixed [FROM TO] | fixed4 [FROM TO] (16 colours) | split [FROM TO] (byte by byte) | calls | keys | resize | rest | stack | snip | noclip (without ConClip) | rand SEED COUNT */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/errors.h>
#include <devices/console.h>
#include <devices/conunit.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <graphics/gfxbase.h>
#include <utility/hooks.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/alib.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase;
static struct Screen *scr; static struct Window *win; static struct TextFont *font; static struct MsgPort *port, *rport; static struct IOStdReq *io, *rd, *in; static struct ConUnit *cu;
static struct RastPort tmp; static UBYTE pix[8][700]; static UBYTE glyph[256][8]; static char rbuf[600]; static int reading;
static UWORD wflags_unit = 0; static ULONG wextra = 0; static int ww = 330, wh = 90;

#include "conlook.h"
static void unit(void)
{
    int i, l = -1, n = 0; UBYTE *p;
    printf(" xcp %d ycp %d max %d %d rsize %d %d org %d %d ext %d %d shrink %d %d ccp %d %d\n", cu->cu_XCP, cu->cu_YCP, cu->cu_XMax, cu->cu_YMax, cu->cu_XRSize, cu->cu_YRSize, cu->cu_XROrigin, cu->cu_YROrigin, cu->cu_XRExtant, cu->cu_YRExtant, cu->cu_XMinShrink, cu->cu_YMinShrink, cu->cu_XCCP, cu->cu_YCCP);
    printf(" pens %d %d %d mask %02x dm %d style %d tx %d %d %d %d fl %x modes %02x%02x%02x%02x raw %02x%02x%02x tabs", cu->cu_FgPen, cu->cu_BgPen, cu->cu_AOLPen, (UBYTE)cu->cu_Mask, cu->cu_DrawMode, cu->cu_AlgoStyle, cu->cu_TxHeight, cu->cu_TxWidth, cu->cu_TxBaseline, cu->cu_TxSpacing, cu->cu_TxFlags, 0, cu->cu_Modes[0], sizeof(cu->cu_Modes) > 1 ? cu->cu_Modes[1] : 0, sizeof(cu->cu_Modes) > 2 ? cu->cu_Modes[2] : 0, cu->cu_RawEvents[0], cu->cu_RawEvents[1], cu->cu_RawEvents[2]);
    for (i = 0; i < MAXTABS && cu->cu_TabStops[i] != 0xffff; i++) { if (cu->cu_TabStops[i] != i * 8) { printf(" %d", cu->cu_TabStops[i]); n = 1; } l = cu->cu_TabStops[i]; } printf("%s last %d count %d\n", n ? "" : " by 8", l, i);
    p = cu->cu_Minterms; printf(" minterms "); for (i = 0; i < 8; i++) printf("%02x", p[i]); printf("\n");
}
static void startread(void) { rd->io_Command = CMD_READ; rd->io_Data = rbuf; rd->io_Length = sizeof(rbuf) - 1; SendIO((APTR)rd); reading = 1; }
/* a raw event without its time, an address as "ptr" */
static void quoteraw(char *s, int n)
{
    int i = 0; while (i < n) { int j = i, f = 0; if ((UBYTE)s[i] == 0x9b) { while (j < n && s[j] != '|' && s[j] != 'R' && s[j] != 'v' && s[j] != '~') { if (s[j] == ';') f++; j++; } }
        if (f >= 7) { char c = s[j]; int cl, sub, code, q, x, y; s[j] = 0; sscanf(s + i + 1, "%d;%d;%d;%d;%d;%d", &cl, &sub, &code, &q, &x, &y); printf("<%d;%d;%d;%d;", cl, sub, code, q); if ((((ULONG)x << 16) | (y & 0xffff)) == (ULONG)win) printf("window>"); else printf("%d;%d>", x, y); s[j] = c; i = j + 1; } else quote(s + i++, 1); }
}
static void answers(void)
{
    int i; for (i = 0; i < 8; i++) { WaitTOF(); while (CheckIO((APTR)rd)) { WaitIO((APTR)rd); printf(" read err %d %ld: ", rd->io_Error, (long)(memchr(rbuf, '|', rd->io_Actual) ? 0 : rd->io_Actual)); quoteraw(rbuf, rd->io_Actual); printf("\n"); startread(); } }
}
static int put(const char *s, long n) { io->io_Command = CMD_WRITE; io->io_Data = (APTR)s; io->io_Length = n; io->io_Actual = 77; io->io_Error = 0; DoIO((APTR)io); return io->io_Error; }
static int start(const char *name)
{
    int r; win = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Left, 20, WA_Top, 20, WA_Width, ww, WA_Height, wh, WA_Activate, TRUE, WA_SizeGadget, TRUE, WA_DragBar, TRUE, WA_MinWidth, 50, WA_MinHeight, 40, WA_MaxWidth, 600, WA_MaxHeight, 170, wextra ? wextra : WA_SmartRefresh, TRUE, WA_RMBTrap, TRUE, TAG_DONE);
    if (!win) { printf("no window\n"); return 0; }
    io = CreateIORequest(port, sizeof(*io)); rd = CreateIORequest(rport, sizeof(*rd)); io->io_Data = win; io->io_Length = sizeof(*win);
    r = OpenDevice("console.device", wflags_unit, (APTR)io, 0); if (r) { printf("%s: open error %d\n", name, r); CloseWindow(win); return 0; }
    cu = (APTR)io->io_Unit; rd->io_Device = io->io_Device; rd->io_Unit = io->io_Unit; startread(); return 1;
}
static void stop(void)
{
    fflush(stdout); if (!CheckIO((APTR)rd)) AbortIO((APTR)rd); WaitIO((APTR)rd); CloseDevice((APTR)io); DeleteIORequest((APTR)io); DeleteIORequest((APTR)rd); CloseWindow(win);
}
struct Case { const char *name, *s; int n; };
#define C(n, s) { n, s, sizeof(s) - 1 }
#define E "\x1b"
#define S "\x9b"
#define NEG FILL S ">3m" S "31;42;7m" S "4;3H"
#define FILL "AAAA1\nBBBB2\nCCCC3\nDDDD4\nEEEE5\nFFFF6\nGGGG7\nHHHH8\nIIII9"
#define LONGL "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
static const struct Case cases[] = {
    C("nothing", ""), C("hello", "hello"), C("lines", "one\ntwo\r\nthree\rTH\n"), C("wrap", LONGL), C("wrap exactly", "0123456789abcdefghijklmnopqrstuvwxyzABC"), C("wrap exactly nl", "0123456789abcdefghijklmnopqrstuvwxyzABC\nx"),
    C("fill", FILL), C("scroll", FILL "\nJJJJ10\nKKKK11"), C("scroll nl at end", FILL "\n"), C("bs", "abc\b\bX"), C("bs at 0", "abc\n\b\bX"), C("tab", "\ta\tb\tc\td\te\tf"), C("tab over", "ab\tc" S "7Cd\te"),
    C("vt", "ab\x0b" "c"), C("vt at top", "\x0b" "c"), C("ff", FILL "\x0cnew"), C("so", "\x0e" "ABCabc123 \x0f" "ABCabc"), C("ind", "ab\x84" "c"), C("nel", "ab\x85" "c"), C("ri", FILL S "3;3H\x8dx"), C("ri top", FILL S "1;3H\x8dx"), C("hts", "abc\x88\n\tx"),
    C("ctrl", "a\x01\x02\x03\x04\x05\x06\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1a\x1c\x1d\x1e\x1f" "b"), C("del", "a\x7f" "b"), C("c1", "a\x80\x81\x82\x83\x86\x87\x89\x8a\x8b\x8c\x8e\x8f\x90\x91\x92\x93\x94\x95\x96\x97\x98\x99\x9a\x9c\x9d\x9e\x9f" "b"), C("nul", "a\0b"), C("latin", "\xa0\xa1\xc4\xe4\xff"),
    C("esc c", S "33;42mabc" E "cdef"), C("esc [", E "[33mabc" E "[0mx"), C("esc others", "a" E "Ab" E "7c" E "8d" E "(Be" E "Df" E "Eg" E "Hh" E "Mi"), C("esc csi", E S "33mx"),
    C("ich", FILL S "3;3H" S "2@x"), C("ich 0", FILL S "3;3H" S "0@x"), C("ich many", FILL S "3;3H" S "99@x"),
    C("up", FILL S "2Ax"), C("up over", FILL S "99Ax"), C("down", FILL S "2;2H" S "2Bx"), C("down over", FILL S "2;2H" S "99Bx"), C("right", "ab" S "3Cx"), C("right over", "ab" S "99Cx"), C("left", "abcdef" S "3Dx"), C("left over", "abcdef" S "99Dx"),
    C("zero moves", FILL S "0A" S "0Cx"), C("next line", FILL S "3;4H" S "2Ex"), C("prev line", FILL S "5;4H" S "2Fx"), C("next line over", FILL S "3;4H" S "20Ex"), C("cup", S "4;7Hx"), C("cup none", "abc" S "Hx"), C("cup row", "abc" S "3Hx"), C("cup col", "abc" S ";5Hx"), C("cup over", S "99;99Hx"), C("cup 0", "abc" S "0;0Hx"),
    C("cht", S "2Ix"), C("cbt", LONGL S "1;30H" S "2Zx"), C("ed", FILL S "4;3H" S "Jx"), C("ed 1", FILL S "4;3H" S "1Jx"), C("ed 2", FILL S "4;3H" S "2Jx"), C("el", FILL S "4;3H" S "Kx"), C("el 1", FILL S "4;3H" S "1Kx"), C("el 2", FILL S "4;3H" S "2Kx"),
    C("il", FILL S "4;3H" S "Lx"), C("il 3", FILL S "4;3H" S "3Lx"), C("il 99", FILL S "4;3H" S "99Lx"), C("dl", FILL S "4;3H" S "Mx"), C("dl 3", FILL S "4;3H" S "3Mx"), C("dl 99", FILL S "4;3H" S "99Mx"), C("dch", FILL S "4;2H" S "Px"), C("dch 2", FILL S "4;2H" S "2Px"), C("dch 99", FILL S "4;2H" S "99Px"),
    C("su", FILL S "4;3H" S "Sx"), C("su 3", FILL S "4;3H" S "3Sx"), C("sd", FILL S "4;3H" S "Tx"), C("sd 3", FILL S "4;3H" S "3Tx"), C("su 99", FILL S "99Sx"), C("sd 99", FILL S "99Tx"),
    C("ctc", "abc" S "0Wd" S "2;1H\tx"), C("ctc 2", S "9C" S "D" S "2W\r\tx"), C("ctc 5", S "5W\tx"), C("tbc", S "8C" S "g\r\tx"), C("tbc 3", S "3g\tx"), C("hvp", S "3;5fx"),
    C("lnm", S "20hab\ncd"), C("lnm off", S "20lab\ncd\r\nef"), C("asm off", S ">1l" FILL "\nJJJJ" "\nKKKK"), C("asm off on", S ">1l" FILL "\nJJJJ" S ">1h\nKKKK"), C("awm off", S "?7l" LONGL), C("awm off more", S "?7l" LONGL "\nx"), C("awm on", S "?7l" S "?7h" LONGL), C("unknown modes", S "4h" S "?25l" S ">5h" "x"),
    C("sgr pens", S "31ma" S "32mb" S "33mc" S "30md" S "43me" S "42;31mf" S "mg"), C("sgr styles", S "1mbold" S "3mital" S "4mund" S "7mneg" S "0mx"), C("sgr off", S "1;3;4;7mab" S "22mc" S "23md" S "24me" S "27mf"), C("sgr 8", S "8mab" S "28mcd"), C("sgr 39", S "33;42mab" S "39mcd" S "49mef"),
    C("sgr bg", S ">2mab" S "Kc" S "J" S ">0md"), C("sgr bg ff", S ">1m\x0c" "abc"), C("sgr bg scroll", S ">2m" FILL "\nJ\nK"), C("sgr 42 clear", S "42mab" S "Kcd\nx" S "J"), C("sgr 42 scroll", S "42m" FILL "\nJ\nK"), C("sgr many", S "0;1;33;41;4mab" S "0;0mcd"), C("sgr 90", S "5;6;9;10;21;38;48;90;97mx"), C("sgr neg colors", S "31;43;7mab" S "27mcd"),
    C("dsr", "abc\nde" S "6n"), C("dsr 5", S "5nx"), C("dsr 0", S "nx"), C("dsr at end", "0123456789abcdefghijklmnopqrstuvwxyzABCD" S "6n"), C("status", S "0 q"), C("status 1", S " q" S "1 q"), C("cursor off", "ab" S "0 pcd"), C("cursor on", "ab" S "0 p" S " pcd"), C("cursor 1", "ab" S "0 p" S "1 pcd"), C("da", S "cx" S "0cy"),
    C("page length", FILL S "5t" "\nx\ny"), C("line length", S "10u" LONGL), C("left offset", S "20xabc\ndef"), C("top offset", S "16yabc\ndef"), C("page 0", S "4t" S "t" FILL), C("line reset", S "10u" S "uabc" LONGL), C("offsets reset", S "20x" S "xabc" S "9y" S "yde"), C("page big", S "99t" S "200uabc"),
    C("raw on", S "1{" S "2;11{ab"), C("raw off", S "1{" S "2{" S "1}x"), C("raw odd", S "0{" S "99{" S "24{x"),
    C("csi odd", "a" S "1;2;3;4;5;6;7;8;9;10;11;12;13;14;15;16;17;18;33mb"), C("csi blank", S "3 1mx"), C("csi unknown", "a" S "5xb" S "5Xc" S "5zd" S "5!e" S "5\"f" S "?f" S "=5hg"), C("csi ctrl", "a" S "3\n1mb"), C("csi csi", "a" S "3" S "33mb"), C("csi esc", "a" S "3" E "[33mb"), C("csi high", "a" S "3\xa0" "b" S "3\x7f" "c"), C("csi big", "a" S "65537Cb" S "300Cc"), C("csi empty", "a" S ";;33mb"), C("csi minus", "a" S "-3Cb"), C("csi plus", "a" S "+3Cb"), C("csi gt", "a" S ">33mb"), C("csi unfinished", "a" S "3"),
    C("snd", "a\x07" "b"), C("wrap col 40 back", LONGL "\b\b\bX"), C("last col", S "1;39Hab"), C("last col 1", S "1;39Ha"), C("last col cr", S "1;39Ha\rb"), C("last col lf", S "1;39Ha\nb"), C("last col up", S "2;39Hab" S "Ac"), C("last cell", S "9;39Habc"), C("last cell lf", S "9;39Ha\nb"), C("last cell bs", S "3;39Ha\bb"), C("last col k", LONGL S "1;39HX" S "KY"), C("last col 6n", S "3;39Ha" S "6n"), C("last col tab", S "3;39Ha\tb"), C("zeros 1", FILL S "3;3H" S "0L" S "0Mx"), C("zeros 2", FILL S "3;3H" S "0Px" S "0Sy"), C("zeros 3", FILL S "3;3H" S "0Tx" S "0Ey"), C("zeros 4", FILL S "3;3H" S "0Fx" S "0Iy" S "0Zz"), C("zeros 5", FILL S "3;3H" S "0Bx" S "0Dy"), C("faint", S "2mab" S "22mc" S "0m" S "32;2md"), C("faint 0", S "33;42;2mab"), C("neg stays", S "33;41;7mab"), C("bold stays", S "1;3;4mab"), C("conceal stays", S "33;41;8mab"),
    C("sgr default", S "33;41m" S " sa" S "0mb" S "32mc" S "39md" S "49me" E "cf"), C("mask back", S "33ma" S "0m\x0c" "b"), C("mask 2", S "32ma"), C("last cell cr lf", S "3;38Hab" "\r\n" "c"), C("wrapped lf lf", S "3;38Ha\n\nc"), C("wrapped cr lf", S "3;38Ha\r\nc"), C("wrapped sgr lf", S "3;38Ha" S "1m\nc"), C("wrapped el lf", S "3;38Ha" S "K\nc"), C("wrapped tab", S "3;38Ha\t\nc"), C("wrapped ind", S "3;38Ha\x84" "c"), C("wrapped nel", S "3;38Ha\x85" "c"), C("wrapped so lf", S "3;38Ha\x0f\nc"), C("wrapped cuu lf", S "3;38Ha" S "A\nc"), C("wrapped 6n lf", S "3;38Ha" S "6n\nc"), C("asm off wrap", S ">1l" S "9;37Habcd"), C("asm off cub", S ">1l" S "3Dx" S "Ay"), C("asm off cud", S ">1l" S "20Bx" S "200Cy"),
    C("awm off tab", S "?7l" S "35Ca\tb\tc"), C("awm off cuf", S "?7l" S "99Cx" S "99Dy"), C("awm off bs", S "?7lab\n\b\bc"), C("bs home", "\b\bx"), C("offset small", S "2x" S "3yab"), C("offset mid", "abc" S "20x" S "30ydef"), C("offset cursor", FILL S "60y"), C("line cursor", LONGL S "10ux"), C("csi q f", "abc" S "?fx"), C("csi quote f", "abc" S "5\"fx"), C("raw 23", S "20;21;22;23{"),
    C("ed at eol", FILL S "3;39Ha" S "J"),
    C("neg k", NEG S "K"), C("neg 1k", NEG S "1K"), C("neg j", NEG S "J"), C("neg 2j", NEG S "2J"), C("neg l", NEG S "L"), C("neg m", NEG S "M"), C("neg 2m at 8", NEG S "8;1H" S "2M"), C("neg m all", NEG S "1;1H" S "99M"), C("neg l all", NEG S "1;1H" S "99L"), C("neg s", NEG S "S"), C("neg t", NEG S "T"), C("neg s all", NEG S "99S"), C("neg t all", NEG S "99T"), C("neg lf", NEG "\n\n\n\n\n\n\n\n"), C("neg ri", NEG S "1;1H\x8d"), C("neg bs", NEG S "1;1H\b"), C("neg wrap", NEG S "9;38Habcd"), C("neg ich", NEG S "2@"), C("neg dch", NEG S "2P"), C("neg ff", NEG "\x0c"), C("neg esc c", NEG E "c"),
    C("conceal k", FILL S ">3m" S "31;42;8m" S "4;3H" S "K" S "L"), C("bg m", FILL S ">3m" S "31;42m" S "4;3H" S "M" S "K"),
};
static void one(const char *name, const char *s, long n, int split)
{
    int e = 0; printf("== %s%s\n", name, split ? " (byte by byte)" : ""); if (!start(name)) return;
    if (split) { long i; for (i = 0; i < n; i++) e |= put(s + i, 1); } else e = put(s, n);
    if (e || io->io_Actual != (split ? 1 : n)) printf(" write error %d actual %ld of %ld\n", e, (long)io->io_Actual, n);
    answers(); unit(); picture(); stop(); fflush(stdout);
}
/* ---- input: events through input.device, so that they come at the same places each time */
static void event(int class, int code, int qual, int x, int y)
{
    struct InputEvent e; memset(&e, 0, sizeof(e)); e.ie_Class = class; e.ie_Code = code; e.ie_Qualifier = qual; e.ie_X = x; e.ie_Y = y;
    in->io_Command = IND_WRITEEVENT; in->io_Data = &e; in->io_Length = sizeof(e); DoIO((APTR)in);
}
static void key(int code, int qual) { event(IECLASS_RAWKEY, code, qual, 0, 0); event(IECLASS_RAWKEY, code | 0x80, qual, 0, 0); }
static void got(const char *t) { printf(" %s:\n", t); answers(); }
static int held;
static void where(int x, int y)
{
    struct InputEvent e; struct IEPointerPixel px; memset(&e, 0, sizeof(e)); px.iepp_Screen = scr; px.iepp_Position.X = x; px.iepp_Position.Y = y; e.ie_Class = IECLASS_NEWPOINTERPOS; e.ie_SubClass = IESUBCLASS_PIXEL; e.ie_Code = IECODE_NOBUTTON; e.ie_Qualifier = held; e.ie_EventAddress = &px;
    in->io_Command = IND_WRITEEVENT; in->io_Data = &e; in->io_Length = sizeof(e); DoIO((APTR)in); WaitTOF(); WaitTOF();
}
static void cell(int c, int r) { where(win->LeftEdge + cu->cu_XROrigin + c * cu->cu_XRSize + 3, win->TopEdge + cu->cu_YROrigin + r * cu->cu_YRSize + 4); }
static void down(void) { held = IEQUALIFIER_LEFTBUTTON; event(IECLASS_RAWMOUSE, IECODE_LBUTTON, IEQUALIFIER_LEFTBUTTON | IEQUALIFIER_RELATIVEMOUSE, 0, 0); WaitTOF(); }
static void up(void) { held = 0; event(IECLASS_RAWMOUSE, IECODE_LBUTTON | 0x80, IEQUALIFIER_RELATIVEMOUSE, 0, 0); WaitTOF(); }
static void show(const char *t) { printf(" -- %s\n", t); answers(); unit(); picture(); fflush(stdout); }
static void size(int dx, int dy) { SizeWindow(win, dx, dy); Delay(10); }
static void p(const char *s) { put(s, strlen(s)); }
static int cmd(int c, APTR data, long n) { io->io_Command = c; io->io_Data = data; io->io_Length = n; io->io_Actual = 77; io->io_Error = 0; io->io_Flags = 0; DoIO((APTR)io); return io->io_Error; }

static void calls(void)
{
    int u; struct IOStdReq *q = CreateIORequest(port, sizeof(*q)); struct KeyMap km; struct Library *lib;
    for (u = -1; u < 6; u++) {
        int r; printf("== unit %d\n", u); win = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Width, 200, WA_Height, 60, WA_SmartRefresh, TRUE, TAG_DONE);
        q->io_Data = win; q->io_Length = sizeof(*win); q->io_Error = 0; r = OpenDevice("console.device", u, (APTR)q, 0); lib = (APTR)q->io_Device;
        printf(" open %d error %d unit %d\n", r, q->io_Error, r ? 9 : q->io_Unit == 0 ? 0 : (LONG)q->io_Unit == -1 ? -1 : 1);
        if (!r) { if (u < 0) printf(" %s %d neg %d flags %x cnt %d\n", lib->lib_Node.ln_Name, lib->lib_Version, lib->lib_NegSize, lib->lib_Flags, lib->lib_Node.ln_Type); CloseDevice((APTR)q); } CloseWindow(win);
    }
    { static const int fl[] = { 1, 2, 3 }; for (u = 0; u < 3; u++) { int r; printf("== flags %d\n", fl[u]); win = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Width, 200, WA_Height, 60, WA_SimpleRefresh, TRUE, TAG_DONE); q->io_Data = win; q->io_Length = sizeof(*win); r = OpenDevice("console.device", 1, (APTR)q, fl[u]); printf(" open %d\n", r); if (!r) CloseDevice((APTR)q); CloseWindow(win); } }
    printf("== no window\n"); q->io_Data = 0; { int r = OpenDevice("console.device", -1, (APTR)q, 0); printf(" lib %d\n", r); if (!r) CloseDevice((APTR)q); }
    printf("== commands\n"); if (!start("commands")) return;
    for (u = 0; u < 18; u++) { if (u == CMD_READ || u == CMD_WRITE || (u >= 9 && u <= 14)) continue; if (u == CMD_RESET || u == CMD_STOP || u == CMD_START) continue; printf(" command %d: error %d actual %ld\n", u, cmd(u, 0, 0), (long)io->io_Actual); }
    memset(&km, 0x55, sizeof(km)); printf(" ask %d", cmd(CD_ASKKEYMAP, &km, sizeof(km))); printf(" actual %ld lo %d\n", (long)io->io_Actual, km.km_LoKeyMapTypes != (APTR)0x55555555);
    printf(" same as unit %d\n", !memcmp(&km, &cu->cu_KeyMapStruct, sizeof(km)));
    printf(" ask short %d", cmd(CD_ASKKEYMAP, &km, 8)); printf(" actual %ld\n", (long)io->io_Actual);
    printf(" default %d", cmd(CD_ASKDEFAULTKEYMAP, &km, sizeof(km))); printf(" actual %ld same %d\n", (long)io->io_Actual, !memcmp(&km, &cu->cu_KeyMapStruct, sizeof(km)));
    printf(" set %d", cmd(CD_SETKEYMAP, &km, sizeof(km))); printf(" actual %ld\n", (long)io->io_Actual);
    printf(" set short %d", cmd(CD_SETKEYMAP, &km, 8)); printf(" actual %ld\n", (long)io->io_Actual);
    { struct KeyMap k2 = km; static UBYTE ty[64]; static ULONG mp[64]; memcpy(ty, km.km_LoKeyMapTypes, 64); memcpy(mp, km.km_LoKeyMap, 256); mp[0x20] = 0x5A5A7A7A; ty[0x20] = 0; k2.km_LoKeyMapTypes = ty; k2.km_LoKeyMap = mp; printf(" set mine %d\n", cmd(CD_SETKEYMAP, &k2, sizeof(k2))); key(0x20, 0); got("a is z now"); }
    printf(" write 0: %d", cmd(CMD_WRITE, "abc", 0)); printf(" actual %ld\n", (long)io->io_Actual);
    printf(" write -1: %d", cmd(CMD_WRITE, "abc", -1)); printf(" actual %ld\n", (long)io->io_Actual);
    AbortIO((APTR)rd); WaitIO((APTR)rd); printf(" aborted read: error %d actual %ld\n", rd->io_Error, (long)rd->io_Actual);
    key(0x21, 0); key(0x22, 0); key(0x23, 0); WaitTOF();
    rd->io_Length = 2; rd->io_Command = CMD_READ; rd->io_Data = rbuf; DoIO((APTR)rd); printf(" read 2: %ld ", (long)rd->io_Actual); quote(rbuf, rd->io_Actual); printf("\n");
    rd->io_Length = 0; rd->io_Command = CMD_READ; SendIO((APTR)rd); WaitTOF(); printf(" read 0: %s\n", CheckIO((APTR)rd) ? "back" : "waits"); if (!CheckIO((APTR)rd)) AbortIO((APTR)rd); WaitIO((APTR)rd); printf("  %d %ld\n", rd->io_Error, (long)rd->io_Actual);
    key(0x24, 0); WaitTOF(); printf(" clear %d\n", cmd(CMD_CLEAR, 0, 0)); startread(); got("after clear"); key(0x25, 0); got("one more");
    { struct IOStdReq r2 = *rd; static char b2[40]; r2.io_Data = b2; r2.io_Length = 40; r2.io_Command = CMD_READ; r2.io_Message.mn_ReplyPort = port; SendIO((APTR)&r2); key(0x26, 0); got("two reads"); printf("  second %s\n", CheckIO((APTR)&r2) ? "back" : "waits"); key(0x27, 0); got("two reads"); if (CheckIO((APTR)&r2)) { WaitIO((APTR)&r2); printf("  second: "); quote(b2, r2.io_Actual); printf("\n"); } else { AbortIO((APTR)&r2); WaitIO((APTR)&r2); } }
    rd->io_Error = 0; printf(" flush %d", cmd(CMD_FLUSH, 0, 0)); WaitTOF(); printf(" read %s", CheckIO((APTR)rd) ? "back" : "waits"); if (CheckIO((APTR)rd)) { WaitIO((APTR)rd); printf(" %d", rd->io_Error); startread(); } printf("\n");
    io->io_Command = CMD_WRITE; io->io_Data = "quick"; io->io_Length = 5; io->io_Flags = IOF_QUICK; BeginIO((APTR)io); printf(" quick write: %d\n", io->io_Flags & 1); if (!(io->io_Flags & 1)) WaitIO((APTR)io);
    key(0x28, 0); WaitTOF(); stop();
    DeleteIORequest((APTR)q);
}
static void keys(void)
{
    static const UBYTE some[] = { 0, 1, 0x0c, 0x20, 0x31, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x4c, 0x4d, 0x4e, 0x4f, 0x50, 0x55, 0x59, 0x5f, 0x0f, 0x3f, 0x5a, 0x5d, 0x47, 0x48, 0x49, 0x67, 0x60, 0x7a, 0x7f, 0x30, 0x2b, 0x69 };
    static const UWORD qu[] = { 0, 1, 2, 4, 8, 0x10, 0x20, 0x11, 0x18, 9, 0x100, 0x40, 0x80 }; int i, j; static const char *const ev[] = { "1", "2", "3", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23" };
    printf("== keys\n"); if (!start("keys")) return;
    for (j = 0; j < sizeof(qu) / 2; j++) { for (i = 0; i < sizeof(some); i++) { if ((qu[j] & 0xc0) && some[i] != 0x20 && some[i] != 0x31 && some[i] != 0x4c) continue; if (qu[j] == 0x80 && some[i] == 0x33) continue; printf(" q%x k%x", qu[j], some[i]); key(some[i], qu[j]); answers(); printf("\n"); } fflush(stdout); }
    stop();
    printf("== raw keys\n"); if (!start("raw")) return; p("\x9b" "1{"); key(0x20, 0); got("a"); key(0x20, 1); got("A"); key(0x4c, 0); got("up"); key(0x60, 1); got("shift"); event(IECLASS_RAWKEY, 0x20, 0x200, 0x2000, 0x1080); got("with an address"); p("\x9b" "1}"); key(0x20, 0); got("off"); stop();
    for (i = 0; i < sizeof(ev) / sizeof(ev[0]); i++) {
        char b[8]; printf("== raw event %s\n", ev[i]); if (!start("ev")) return; b[0] = 0x9b; strcpy(b + 1, ev[i]); strcat(b, "{"); p(b); got("asked");
        cell(3, 3); down(); cell(6, 4); up(); got("mouse");
        event(IECLASS_DISKINSERTED, 0, 0, 0, 0); got("disk"); event(IECLASS_DISKREMOVED, 0, 0, 0, 0); got("no disk"); event(IECLASS_NEWPREFS, 0, 0, 0, 0); got("prefs"); size(-20, -10); got("size"); MoveWindow(win, 5, 3); Delay(5); got("move");
        { struct Window *w2 = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Left, 400, WA_Width, 60, WA_Height, 30, WA_Activate, TRUE, TAG_DONE); Delay(5); got("inactive"); key(0x20, 0); got("key elsewhere"); CloseWindow(w2); } ActivateWindow(win); Delay(5); got("active"); stop(); fflush(stdout);
    }
    printf("== two events\n"); if (start("ev2")) { p("\x9b" "11;12{"); size(10, 10); got("size"); p("\x9b" "11}"); size(-10, -10); got("size, 11 off"); stop(); }
    printf("== inactive\n"); if (start("ina")) { struct Window *w2; p("text"); show("active"); w2 = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Left, 400, WA_Width, 60, WA_Height, 30, WA_Activate, TRUE, TAG_DONE); Delay(5); show("not active"); p("more\x9b" "0 pxx\x9b pyy"); show("more"); CloseWindow(w2); ActivateWindow(win); Delay(5); show("active again"); stop(); }
}
static void resize(void)
{
    static const UWORD us[] = { 0, 1, 3, 1, 3 }; int k;
    for (k = 0; k < 5; k++) {
        wflags_unit = us[k]; wextra = k > 2 ? WA_SimpleRefresh : 0; printf("== resize unit %d %s\n", us[k], k > 2 ? "simple" : "smart"); if (!start("size")) continue;
        p("The first line which is long enough to wrap around once\nshort\n\x9b" "33mcolours\x9b" "0m \x9b" "1mbold\x9b" "0m\n\nafter an empty one\n0123456789012345678901234567890123456789\nend"); show("start");
        size(-80, 0); show("narrower"); size(80, 0); show("wide again"); size(0, -30); show("lower"); size(0, 30); show("high again"); size(100, 20); show("bigger"); p("x\ny\nz\n"); show("written");
        size(-200, -40); show("small"); size(200, 40); show("big"); p("\x9b" "5t\x9b" "20u"); size(-50, -10); show("with a page length"); p("\x9bt\x9bu"); show("without");
        { struct Window *w2 = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Left, win->LeftEdge + 30, WA_Top, win->TopEdge + 20, WA_Width, 150, WA_Height, 40, TAG_DONE); Delay(5); p("under\nneath\n"); CloseWindow(w2); Delay(10); show("covered"); }
        stop();
    }
    wflags_unit = 0; wextra = 0;
}
static void drag(int a, int b, int c, int d) { cell(a, b); down(); cell((a + c) / 2, (b + d) / 2); Delay(4); cell(c, d); event(IECLASS_RAWMOUSE, IECODE_NOBUTTON, held | IEQUALIFIER_RELATIVEMOUSE, 1, 0); Delay(4); up(); }
static char *getsnip(void) { register char *r __asm("d0"); register APTR a6 __asm("a6") = io->io_Device; __asm volatile("jsr a6@(-54:W)" : "=r"(r) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return r; }
static int setsnip(const char *t) { register LONG r __asm("d0"); register const char *a0 __asm("a0") = t; register APTR a6 __asm("a6") = io->io_Device; __asm volatile("jsr a6@(-60:W)" : "=r"(r), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory"); return r; }
static void hookcall(int off, struct Hook *h) { register struct Hook *a0 __asm("a0") = h; register APTR a6 __asm("a6") = io->io_Device; if (off == 66) __asm volatile("jsr a6@(-66:W)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory"); else __asm volatile("jsr a6@(-72:W)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory"); }
static ULONG hooks, hobj, hmsg[4];
static ULONG hookfn(register struct Hook *h __asm("a0"), register APTR o __asm("a2"), register ULONG *m __asm("a1")) { int i; hooks++; hobj = (ULONG)o; for (i = 0; i < 4; i++) hmsg[i] = m ? m[i] : 0; return 0; }
static struct Hook myhook;
static void snipped(const char *t)
{
    char *q; ULONG before = 0; long n = 0; hooks = 0; key(0x33, 0x80); Delay(3); q = getsnip(); printf(" %s: hook %lu", t, hooks); if (hooks) printf(" obj %s msg %lx %lx", hobj == (ULONG)io->io_Device ? "device" : hobj == (ULONG)cu ? "unit" : hobj == (ULONG)win ? "window" : hobj == 0 ? "0" : "other", hmsg[0], hmsg[1] > 0xffff ? 0xadd : hmsg[1]); (void)before; (void)n;
    printf(" snip "); if (q) { quote(q, strlen(q)); printf(" (memory %ld)", (long)(TypeOfMem(q) ? 1 : 0)); FreeVec(q); } else printf("none"); printf("\n");
}
static void snip(int first)
{
    int k; myhook.h_Entry = (APTR)hookfn;
    for (k = first; k < 4; k++) {
        wflags_unit = k & 1 ? 3 : 1; wextra = k > 1 ? WA_SimpleRefresh : 0; printf("== snip unit %d %s\n", wflags_unit, k > 1 ? "simple" : "smart"); if (!start("snip")) continue;
        { char *q = getsnip(); printf(" at first: %s\n", q ? q : "none"); if (q) FreeVec(q); }
        p("first line here\nsecond one\nthird line which is a long one that wraps around\nlast"); drag(2, 0, 7, 0); show("one line"); snipped("copied"); show("copied"); key(0x34, 0x80); show("pasted");
        hookcall(66, &myhook);
        drag(3, 0, 5, 2); show("three lines"); snipped("three"); drag(5, 3, 2, 2); show("backwards, wrapped"); snipped("wrapped"); key(0x34, 0x80); got("pasted with a hook");
        cell(2, 1); down(); up(); down(); up(); show("double click"); snipped("word"); cell(1, 0); down(); up(); show("click"); snipped("click"); drag(2, 0, 30, 0); show("past the text"); snipped("past"); drag(0, 0, 37, 0); snipped("whole line"); drag(3, 1, 3, 6); show("below"); snipped("below");
        drag(2, 0, 9, 1); p("x"); show("written while marked"); snipped("written"); drag(2, 0, 9, 1); key(0x20, 0); show("key while marked"); snipped("key"); snipped("nothing marked");
        hooks = 0; printf(" set %d", setsnip("given\ntext")); printf(" hook %lu\n", hooks); { char *q = getsnip(); printf(" get %s\n", q ? q : "none"); if (q) FreeVec(q); } hookcall(72, &myhook); key(0x34, 0x80); got("pasted without a hook"); printf(" set 0: %d", setsnip(0)); { char *q = getsnip(); printf(" get %s\n", q ? q : "none"); if (q) FreeVec(q); } key(0x34, 0x80); got("nothing to paste"); stop();
    }
    wflags_unit = 0; wextra = 0;
}
/* how much of input.device's stack is never used */
static void fillstack(void) { struct Task *t = FindTask("input.device"); UBYTE *q, *e; Forbid(); e = (UBYTE *)t->tc_SPReg - 100; for (q = t->tc_SPLower; q < e; q++) *q = 0x5a; Permit(); }
static void leftstack(const char *n) { struct Task *t = FindTask("input.device"); UBYTE *q = t->tc_SPLower; long k = 0; while (q[k] == 0x5a) k++; printf(" %s: stack %ld, never used %ld\n", n, (long)((UBYTE *)t->tc_SPUpper - (UBYTE *)t->tc_SPLower), k); fflush(stdout); }
static void stacks(void)
{
    int k; for (k = 0; k < 2; k++) { wflags_unit = k ? 3 : 0; wextra = k ? WA_SimpleRefresh : 0; printf("== stack, unit %d\n", wflags_unit); fillstack(); if (!start("stack")) continue; leftstack("open"); p("one line\n"); leftstack("a line"); p("second one\nthird line which is a long one that wraps around\nlast"); leftstack("more"); key(0x20, 0); leftstack("key"); size(-20, -10); leftstack("size");
        { struct Window *w2 = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Left, 40, WA_Top, 30, WA_Width, 60, WA_Height, 30, WA_Activate, TRUE, TAG_DONE); Delay(5); leftstack("covered"); CloseWindow(w2); Delay(5); leftstack("uncovered"); } if (k) { drag(2, 0, 7, 2); leftstack("marked"); key(0x33, 0x80); leftstack("copied"); } stop(); }
}
static ULONG hcode[1]; static void rem(void)
{
    struct RastPort *rp; struct Interrupt h; struct Node *n; int i; static struct TextAttr t9 = { "topaz.font", 9, 0, FPF_ROMFONT }; struct TextFont *f9 = OpenFont(&t9);
    printf("== rastport\n"); if (start("rp")) { rp = win->RPort; printf(" fg %d bg %d dm %d mask %x style %d font %d\n", (UBYTE)rp->FgPen, (UBYTE)rp->BgPen, rp->DrawMode, rp->Mask, rp->AlgoStyle, rp->Font->tf_YSize); SetAPen(rp, 2); SetBPen(rp, 3); SetDrMd(rp, JAM1); Move(rp, 7, 9);
        p("abc\x9b" "33;42mdef"); printf(" fg %d bg %d dm %d mask %x style %d font %d cp %d %d\n", (UBYTE)rp->FgPen, (UBYTE)rp->BgPen, rp->DrawMode, rp->Mask, rp->AlgoStyle, rp->Font->tf_YSize, rp->cp_x, rp->cp_y); show("pens changed"); SetFont(rp, f9); p("\nxyz"); show("font changed"); size(-10, 0); show("and size"); p("\x1b" "cq"); show("and reset"); stop(); }
    printf("== another font\n"); { struct Window *w; static const char *const t[] = { "one", "two" }; (void)t; if (start("f9")) { stop(); } w = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Width, 330, WA_Height, 90, WA_Activate, TRUE, TAG_DONE); SetFont(w->RPort, f9); SetAPen(w->RPort, 3); SetBPen(w->RPort, 2); win = w; io = CreateIORequest(port, sizeof(*io)); rd = CreateIORequest(rport, sizeof(*rd)); io->io_Data = win; io->io_Length = sizeof(*win); if (!OpenDevice("console.device", 0, (APTR)io, 0)) { cu = (APTR)io->io_Unit; rd->io_Device = io->io_Device; rd->io_Unit = io->io_Unit; startread(); p("text in nine"); unit(); { unsigned long k = ~0UL; int yy; for (yy = 0; yy < win->Height; yy++) { ReadPixelLine8(win->RPort, 0, yy, win->Width, pix[0], &tmp); k = crc(k, pix[0], win->Width); } printf(" window %08lx\n", k & 0xffffffff); } stop(); } }
    fflush(stdout); printf("== handlers\n"); memset(&h, 0, sizeof(h)); h.is_Node.ln_Pri = 1; h.is_Node.ln_Name = "me"; hcode[0] = 0x20084e75; h.is_Code = (APTR)hcode; CacheClearU(); in->io_Command = IND_ADDHANDLER; in->io_Data = &h; DoIO((APTR)in);
    Forbid(); for (n = &h.is_Node; n->ln_Pred; n = n->ln_Pred); for (n = n->ln_Succ; n && n->ln_Succ; n = n->ln_Succ) printf(" %d %s\n", n->ln_Pri, n->ln_Name ? n->ln_Name : "-"); Permit(); in->io_Command = IND_REMHANDLER; in->io_Data = &h; DoIO((APTR)in);
    fflush(stdout); printf("== buffer\n"); if (start("buf")) { AbortIO((APTR)rd); WaitIO((APTR)rd); for (i = 0; i < 1500; i++) key(0x10 + i % 10, 0); startread(); for (i = 0; i < 20 && CheckIO((APTR)rd); i++) { WaitIO((APTR)rd); printf(" %ld ", (long)rd->io_Actual); quote(rbuf, 12); printf(" "); quote(rbuf + rd->io_Actual - 5, 5); printf("\n"); startread(); } stop(); }
    printf("== after a write\n"); if (start("len")) { static char t[] = "abc"; put(t, 3); printf(" length %ld data +%ld\n", (long)io->io_Length, (long)((char *)io->io_Data - t)); put(t, -1); printf(" length %ld data +%ld\n", (long)io->io_Length, (long)((char *)io->io_Data - t)); key(0x34, 0x80); got("unit 0, paste"); key(0x33, 0x80); got("unit 0, copy"); p("\x9b" "1{"); key(0x34, 0x80); got("raw, paste"); event(IECLASS_RAWKEY, 0x20, 0x8000, 0x9000, 0xa000); got("large address");
        p("\x9b" "16;12;15{"); { struct Window *w2 = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Left, 400, WA_Width, 60, WA_Height, 30, WA_Activate, TRUE, TAG_DONE); Delay(5); event(IECLASS_DISKINSERTED, 0, 0, 0, 0); got("disk, not active"); size(5, 5); got("size, not active"); CloseWindow(w2); } stop(); }
    printf("== history\n"); for (i = 0; i < 3; i++) { int j; wflags_unit = 1; wextra = WA_SimpleRefresh; wh = 50; if (!start("his")) continue; for (j = 0; j < 40; j++) { char b[20]; sprintf(b, "line %d\n", j); p(b); } if (i == 1) p("\x0c" "new"); if (i == 2) p("\x9b" "4T\x9b" "2SX"); size(0, 110); show(i == 0 ? "forty lines, then higher" : i == 1 ? "after a clear" : "after scrolling"); stop(); } wh = 90;
    printf("== narrow\n"); for (i = 0; i < 2; i++) { wflags_unit = i; wextra = i ? WA_SimpleRefresh : 0; if (!start("nar")) continue; p("0123456789\nabcdefghijklmnopqrstuvwxyz012345678"); size(-150, 0); show("cursor outside"); size(150, 0); show("wide"); p("Z\x9b" "3;3Hdown\n\x9b" "2;2H"); size(0, -40); show("lower, cursor above"); stop(); } wflags_unit = 0; wextra = 0;
}
/* ---- random: the same for a seed */
static ULONG seed; static int rnd(int n) { seed = seed * 1103515245 + 12345; return (seed >> 16 & 0x7fff) % n; }
static void randoms(int s, int count)
{
    static const char fin[] = "@@ABCDEFGHIJJKKLLMMPPSTWZfgmmmmmmmmmnpxtuyhl"; static const char ctl[] = "\b\b\t\t\n\n\n\r\r\x0b\x0c\x0e\x0f\x84\x85\x88\x8d"; int i;
    for (i = 0; i < count; i++) {
        static char b[700]; char name[40]; int n = 0, k = 5 + rnd(40); seed = s * 7919 + i; rnd(9); k = 5 + rnd(40); ww = 120 + rnd(300); wh = 50 + rnd(90); wflags_unit = 0;
        while (k-- && n < 600) switch (rnd(5)) {
        case 0: { int l = 1 + rnd(30); while (l--) b[n++] = 33 + rnd(94); break; }
        case 1: { int l = 1 + rnd(6); while (l--) b[n++] = 'a' + rnd(26); b[n++] = ' '; break; }
        case 2: b[n++] = ctl[rnd(sizeof(ctl) - 1)]; break;
        default: { char f = fin[rnd(sizeof(fin) - 1)]; b[n++] = 0x9b;
            if (f == 'h' || f == 'l') { static const char *const m[] = { ">1", "?7", "20" }; n += sprintf(b + n, "%s%c", m[rnd(3)], f); break; }
            if (f == 'm') { static const char *const m[] = { "0", "1", "3", "4", "7", "22", "23", "24", "27", "30", "31", "32", "33", "39", "40", "41", "42", "43", "49", ">1", ">2", ">0", "" }; int q = 1 + rnd(3); while (q--) n += sprintf(b + n, "%s%s", m[rnd(23)], q ? ";" : ""); b[n++] = f; break; }
            if (f == 'n') { n += sprintf(b + n, "6n"); break; } if (f == 'p') { n += sprintf(b + n, rnd(2) ? "0 p" : " p"); break; }
            if (f == 'x' || f == 'y') { n += sprintf(b + n, "%d%c", rnd(30), f); break; } if (f == 't' || f == 'u') { if (rnd(2)) n += sprintf(b + n, "%d", 1 + rnd(20)); b[n++] = f; break; }
            if (f == 'W') { n += sprintf(b + n, "%dW", "0025"[rnd(4)] - '0'); break; }
            if (rnd(4)) n += sprintf(b + n, "%d", rnd(4) ? rnd(6) : rnd(50)); if ((f == 'H' || f == 'f') && rnd(4)) n += sprintf(b + n, ";%d", rnd(50)); b[n++] = f; }
        }
        b[n] = 0; sprintf(name, "rand %d.%d", s, i); one(name, b, n, 0); { printf(" text "); quote(b, n); printf("\n"); }
    }
}
int main(int argc, char **argv)
{
    int i; const char *what = argc > 1 ? argv[1] : "fixed"; int depth = 2; struct TextAttr ta = { "topaz.font", 8, 0, FPF_ROMFONT };
    IntuitionBase = (APTR)OpenLibrary("intuition.library", 37); GfxBase = (APTR)OpenLibrary("graphics.library", 37); font = OpenFont(&ta);
    if (!strcmp(what, "fixed4")) { what = "fixed"; depth = 4; }
    scr = OpenScreenTags(0, SA_Width, 640, SA_Height, 200, SA_Depth, depth, SA_DisplayID, 0x8000, SA_Font, (ULONG)&ta, SA_Title, (ULONG)"concmp", SA_Quiet, TRUE, TAG_DONE);
    port = CreateMsgPort(); rport = CreateMsgPort(); if (!scr || !font) { printf("no screen\n"); return 20; } glyphs();
    InitRastPort(&tmp); tmp.BitMap = AllocBitMap(704, 1, depth, BMF_CLEAR, 0);
    in = CreateIORequest(port, sizeof(*in)); OpenDevice("input.device", 0, (APTR)in, 0);
    if (!strcmp(what, "fixed")) for (i = argc > 2 ? atoi(argv[2]) : 0; i < sizeof(cases) / sizeof(cases[0]) && i < (argc > 3 ? atoi(argv[3]) : 999); i++) one(cases[i].name, cases[i].s, cases[i].n, 0);
    else if (!strcmp(what, "split")) for (i = argc > 2 ? atoi(argv[2]) : 0; i < sizeof(cases) / sizeof(cases[0]) && i < (argc > 3 ? atoi(argv[3]) : 9999); i++) { if (cases[i].n < 25) one(cases[i].name, cases[i].s, cases[i].n, 1); }
    else if (!strcmp(what, "calls")) calls(); else if (!strcmp(what, "keys")) keys(); else if (!strcmp(what, "resize")) resize(); else if (!strcmp(what, "snip")) snip(0); else if (!strcmp(what, "rest")) rem(); else if (!strcmp(what, "stack")) stacks(); else if (!strcmp(what, "noclip")) { Execute("ConClip >NIL: OFF", 0, Output()); Delay(25); snip(3); }
    else if (!strcmp(what, "rand")) randoms(argc > 2 ? atoi(argv[2]) : 1, argc > 3 ? atoi(argv[3]) : 100);
    CloseDevice((APTR)in); CloseScreen(scr); printf("ended\n"); fflush(stdout); return 0;
}
