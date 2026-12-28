/* SPDX-License-Identifier: MPL-2.0 */
/* hancmp: what the console handler (CON: and RAW:) answers and shows, for comparing two ROMs. Keys go through input.device, packets are sent without waiting.
 * hancmp open | packets | edit [FROM TO] | raw | rest | rand SEED COUNT | look TEXT (one script, \xx = a byte)
 * A script: characters are typed; codes from E0 up are special keys and actions (see step()). */
#include <exec/types.h>
#include <exec/memory.h>
#include <devices/conunit.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/filehandler.h>
#include <graphics/gfxbase.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/alib.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase; struct Library *KeymapBase;
static struct Screen *scr; static struct Window *win; static struct TextFont *font; static struct ConUnit *cu; static struct MsgPort *port, *rport; static struct IOStdReq *in;
static struct RastPort tmp; static UBYTE pix[8][700]; static UBYTE glyph[256][8];
#include "conlook.h"

struct Pk { struct StandardPacket sp; const char *name; int busy; char buf[700]; };
static struct Pk pk[24]; static struct MsgPort *han; static LONG arg1; static int brk;

static struct Pk *post(const char *name, LONG type, LONG a1, LONG a2, LONG a3)
{
    int i; struct Pk *p; for (i = 0; i < 24 && pk[i].busy; i++) ; if (i == 24) { printf(" (too many packets)\n"); return 0; }
    p = &pk[i]; memset(&p->sp, 0, sizeof(p->sp)); p->busy = 1; p->name = name; p->sp.sp_Msg.mn_Node.ln_Name = (char *)&p->sp.sp_Pkt; p->sp.sp_Msg.mn_ReplyPort = rport; p->sp.sp_Msg.mn_Length = sizeof(p->sp);
    p->sp.sp_Pkt.dp_Link = &p->sp.sp_Msg; p->sp.sp_Pkt.dp_Port = rport; p->sp.sp_Pkt.dp_Type = type; p->sp.sp_Pkt.dp_Arg1 = a1; p->sp.sp_Pkt.dp_Arg2 = a2; p->sp.sp_Pkt.dp_Arg3 = a3;
    PutMsg(han, &p->sp.sp_Msg); return p;
}
static struct Pk *rd(int n) { struct Pk *p = post("read", ACTION_READ, arg1, 0, n); return p; }
static struct Pk *reading(int n)       /* the buffer is in the packet: fill in before it goes */
{
    int i; struct Pk *p; for (i = 0; i < 24 && pk[i].busy; i++) ; if (i == 24) return 0; p = &pk[i]; Forbid(); p = rd(n); p->sp.sp_Pkt.dp_Arg2 = (LONG)p->buf; Permit(); return p;
}
static struct Pk *writing(const char *s, int n)
{
    struct Pk *p; Forbid(); p = post("write", ACTION_WRITE, arg1, 0, n); if (p) { memcpy(p->buf, s, n); p->sp.sp_Pkt.dp_Arg2 = (LONG)p->buf; } Permit(); return p;
}
static int waiting(const char *n) { int i, k = 0; for (i = 0; i < 24; i++) if (pk[i].busy && (!n || !strcmp(pk[i].name, n))) k++; return k; }
static void answers(int frames)
{
    struct Message *m; ULONG s; int quiet = 0;
    while (quiet < frames) {
        WaitTOF(); quiet++;
        while ((m = GetMsg(rport))) { struct Pk *p = (struct Pk *)m; LONG r = p->sp.sp_Pkt.dp_Res1; quiet = 0; printf(" %s: %ld %ld", p->name, (long)r, (long)p->sp.sp_Pkt.dp_Res2); if (!strcmp(p->name, "read") && r > 0) { printf(" \""); quote(p->buf, r > 600 ? 600 : r); printf("\""); } printf("\n"); p->busy = 0; }
        s = SetSignal(0, 0xf000) & 0xf000; if (s) { printf(" break %lx\n", (long)s >> 12); quiet = 0; }
    }
}
static LONG ask(LONG type, LONG a1, LONG a2, LONG a3) { SetIoErr(0); return DoPkt(han, type, a1, a2, a3, 0, 0); }

static void event(int class, int code, int qual, APTR addr)
{
    struct InputEvent e; memset(&e, 0, sizeof(e)); e.ie_Class = class; e.ie_Code = code; e.ie_Qualifier = qual; e.ie_EventAddress = addr;
    in->io_Command = IND_WRITEEVENT; in->io_Data = &e; in->io_Length = sizeof(e); DoIO((APTR)in);
}
static void key(int code, int qual) { event(IECLASS_RAWKEY, code, qual, 0); event(IECLASS_RAWKEY, code | 0x80, qual, 0); }
static void type(UBYTE c)
{
    UBYTE b[8]; char s = c; LONG n; int i; if (c == 13) { key(0x44, 0); return; } if (c == 8) { key(0x41, 0); return; } if (c == 9) { key(0x42, 0); return; } if (c == 27) { key(0x45, 0); return; }
    if (c < 32) { char l = c + 0x40; if (l >= 'A' && l <= 'Z') l += 32; n = MapANSI(&l, 1, b, 3, 0); if (n == 1) { key(b[0], b[1] | IEQUALIFIER_CONTROL); return; } printf(" (no key %d)\n", c); return; }
    n = MapANSI(&s, 1, b, 3, 0); for (i = 0; i < n; i++) key(b[2 * i], b[2 * i + 1]); if (n < 1) printf(" (no key for %02x)\n", c);
}
static void window(void)
{
    struct InfoData *id = AllocVec(sizeof(*id), MEMF_PUBLIC | MEMF_CLEAR); LONG r = ask(ACTION_DISK_INFO, MKBADDR(id), 0, 0);
    win = 0; cu = 0; if (r) { win = (APTR)id->id_VolumeNode; if (id->id_InUse) cu = (APTR)((struct IOStdReq *)id->id_InUse)->io_Unit; } FreeVec(id);
}
static void picshow(const char *t) { printf(" -- %s\n", t); if (cu) { printf(" cursor %d %d\n", cu->cu_XCP, cu->cu_YCP); picture(); } fflush(stdout); }
#define L(a) (a) & 1 ? 1 : 0
static int step(UBYTE c)
{
    switch (c) {
    case 0xe0: key(0x4c, 0); break; case 0xe1: key(0x4d, 0); break; case 0xe2: key(0x4e, 0); break; case 0xe3: key(0x4f, 0); break;            /* up down right left */
    case 0xe4: key(0x4c, 1); break; case 0xe5: key(0x4d, 1); break; case 0xe6: key(0x4e, 1); break; case 0xe7: key(0x4f, 1); break;            /* the same with shift */
    case 0xe8: key(0x46, 0); break; case 0xe9: key(0x5f, 0); break; case 0xea: key(0x50, 0); break; case 0xeb: key(0x50, 1); break;            /* del help f1 shift-f1 */
    case 0xec: answers(8); picshow("now"); break;
    case 0xed: reading(600); break; case 0xee: reading(3); break; case 0xef: writing("out\n", 4); break; case 0xf0: writing("<w>", 3); break;
    case 0xf1: post("mode 1", ACTION_SCREEN_MODE, -1, 0, 0); break; case 0xf2: post("mode 0", ACTION_SCREEN_MODE, 0, 0, 0); break; case 0xf3: post("mode 2", ACTION_SCREEN_MODE, 2, 0, 0); break;
    case 0xf4: event(IECLASS_CLOSEWINDOW, 0, 0, 0); break; case 0xf5: key(0x34, IEQUALIFIER_RCOMMAND); break;
    case 0xf6: post("wait", ACTION_WAIT_CHAR, 300000, 0, 0); break; case 0xf7: post("wait long", ACTION_WAIT_CHAR, 3000000, 0, 0); break; case 0xf8: key(0x46, 1); break; case 0xf9: key(0x41, 1); break; case 0xfa: key(0x42, 1); break;
    case 0xfb: Delay(25); break; case 0xfc: SizeWindow(win, -60, 0); Delay(10); break; case 0xfd: SizeWindow(win, 60, 0); Delay(10); break; case 0xfe: post("wait 0", ACTION_WAIT_CHAR, 0, 0, 0); break; case 0xff: reading(0); break;
    default: type(c);
    }
    return 0;
}
static BPTR opened(const char *name)
{
    BPTR f; struct FileHandle *h; f = Open((char *)name, MODE_OLDFILE); if (!f) { printf(" open %s: error %ld\n", name, (long)IoErr()); return 0; }
    h = BADDR(f); han = h->fh_Type; arg1 = h->fh_Arg1; ask(ACTION_CHANGE_SIGNAL, arg1, (LONG)&((struct Process *)FindTask(0))->pr_MsgPort, 0); win = 0; cu = 0; return f;
}
static void finish(BPTR f)
{
    int i; printf(" finish\n"); for (i = 0; i < 60 && waiting(0); i++) { if (waiting("wait long") && i > 40) Delay(50); if (i == 20) ask(ACTION_SCREEN_MODE, 0, 0, 0); if (waiting("read") || i < 5) type(i % 3 ? 13 : 28); answers(3); }
    if (waiting(0)) printf(" STILL WAITING: %d\n", waiting(0)); Close(f); Delay(3); if (SetSignal(0, 0xf000) & 0xf000) printf(" break at the end\n");
}
static void script(const char *name, const char *con, const char *s, int n, int shots)
{
    BPTR f; char b[200]; int i; printf("== %s\n", name); sprintf(b, "%s/SCREENHAN", con); f = opened(b); if (!f) return; window(); Delay(2); SetSignal(0, 0xf000);
    for (i = 0; i < n; i++) step(s[i]); answers(12); if (shots) picshow("end"); printf(" ending\n"); finish(f); fflush(stdout);
}
#define W "CON:20/20/330/90/t"
#define RW "RAW:20/20/330/90/t"
#define R "\xed"
struct Case { const char *name, *s; int n; };
#define C(n, s) { n, s, sizeof(s) - 1 }
static const struct Case edits[] = {
    C("line", R "hello\r"), C("typed before", "ab\r" "cd\r" "ef" R R R), C("bs", R "abc\b\bX\r"), C("bs too many", R "abc\b\b\b\b\bX\r"), C("left right", R "abcdef\xe3\xe3X\xe3\xe3\xe3Y\xe2Z\r"), C("left too far", R "ab\xe3\xe3\xe3\xe3X\xe2\xe2\xe2\xe2Y\r"),
    C("shift left right", R "abcdef\xe7X\xe6Y\r"), C("ctrl a z", R "abcdef\x01X\x1aY\r"), C("del", R "abcdef\xe3\xe3\xe8\xe8\xe8X\r"), C("ctrl x", R "abcdef\xe3\x18X\r"), C("ctrl u", R "abcdef\xe3\xe3\x15X\r"), C("ctrl k", R "abcdef\xe3\xe3\x0bX\r"), C("ctrl k y", R "abcdef\xe3\xe3\x0b\x01\x19X\r"),
    C("ctrl w", R "one two  three\x17X\r"), C("ctrl w w", R "one two  three  \x17\x17X\r"), C("ctrl w middle", R "one two three\xe3\xe3\x17X\r"), C("ctrl w start", R "one\x01\x17X\r"),
    C("ctrl b", R "ab\x02" "c\r"), C("ctrl e", R "ab\x05" "c\r"), C("ctrl g", R "ab\x07" "c\r"), C("ctrl j", R "ab\x0a" "cd\r"), C("ctrl l", R "ab\x0c" "cd\r"), C("ctrl n", R "ab\x0e" "cd\x0f" "ef\r"), C("ctrl p", R "ab\x10" "cd\r"), C("ctrl q", R "ab\x11" "cd\r"), C("ctrl r", R "one\r" R "two\r" R "o\x12" "cd\r"), C("ctrl s", R "ab\x13" "cd\x11" "ef\r"), C("ctrl t", R "ab\x14" "cd\r"), C("ctrl v", R "ab\x16" "cd\r"), C("ctrl [", R "ab\x1b" "cd\r"), C("ctrl ]", R "ab\x1d" "cd\r"), C("ctrl ^", R "ab\x1e" "cd\r"), C("ctrl _", R "ab\x1f" "cd\r"),
    C("tab", R "ab\tcd\r"), C("tab back", R "ab\tcd\b\b\bX\r"), C("eof", R "\x1c"), C("eof after text", R "abc\x1c" R "def\r"), C("eof twice", R R "\x1c\x1c"), C("eof before", "\x1c" R), C("eof text then read", "abc\x1c" R R "x\r"),
    C("breaks", R "ab\x03" "cd\x04" "ef\x05" "gh\x06" "ij\r"), C("break before", "ab\x03" R "cd\r"),
    C("history", R "one\r" R "two\r" R "three\r" R "\xe0\xe0\xec\xe0\xe0\xe0\xec\xe1\xec\r"), C("history down", R "one\r" R "two\r" R "\xe0\xe0\xe1\xe1\xe1x\r"), C("history edit", R "one\r" R "two\r" R "\xe0\xe0X\r" R "\xe0\xec\xe0\xec\xe0\xec\r"), C("history same", R "one\r" R "one\r" R "\xe0\xe0\xec\r"), C("history empty", R "one\r" R "\r" R "\xe0\xec\r"), C("history typed", R "one\r" R "abc\xe0\xec\xe1\xec\r"), C("history again", R "one\r" R "two\r" R "three\r" R "\xe0\xe0\r" R "\xe0\xec\xe0\xec\r"), C("history again down", R "one\r" R "two\r" R "three\r" R "\xe0\xe0\r" R "\xe1\xec\xe1\xec\r"), C("history none", R "\xe0\xe1x\r"),
    C("history search", R "one\r" R "two\r" R "other\r" R "o\xe4\xec\xe4\xec\xe4\xec\r"), C("history search down", R "one\r" R "two\r" R "ab\xe5\xec\r"), C("history search up none", R "one\r" R "two\r" R "x\xe4\xec\r"), C("history search empty", R "one\r" R "two\r" R "\xe4\xec\xe4\xec\r"), C("history search middle", R "one\r" R "oxe\r" R "onx\xe3\xe3\xe4\xec\r"), C("history search case", R "One\r" R "two\r" R "o\xe4\xec\r"),
    C("history not read", "one\rtwo\r" "\xe0\xec\r" R R R), C("history long", R "a\r" R "0123456789abcdefghijklmnopqrstuvwxyz0123456789abcdef\r" R "\xe0\xec\xe0\xec\r"),
    C("wrap", R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\r"), C("wrap exactly", R "0123456789abcdefghijklmnopqrstuvwxyzAB\xec" "C\xec\r"), C("wrap back", R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\b\b\b\b\b\b\bX\r"), C("wrap insert", R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\x01" "XY\xec\x1aZ\r"), C("wrap left", R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\xe3\xe3\xe3\xe3\xe3\xe3\xe3\xe3\xe3X\xec\r"), C("wrap ctrl x", R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\x18" "x\r"), C("wrap ctrl k", R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\xe7\xe2\xe2\x0bx\r"), C("wrap at the bottom", R "1\r" R "2\r" R "3\r" R "4\r" R "5\r" R "6\r" R "7\r" R "8\r" R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\x01" "XY\xec\x1aZ\r"),
    C("prompt", "\xf0" R "abc\x01X\r"), C("prompt wrap", "\xf0" R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\x01X\r"), C("prompt after", R "ab\xf0" "cd\r"), C("write while typed", R "ab\xef\xec" "cd\r"), C("write while typed no read", "ab\xef\xec" "cd\r" R), C("write bs", "ab\xef\xec\b\b\xec" "x\r" R), C("write then return", R "ab\xef\r"), C("write two", "ab\xef\xef\xec\r" R), C("space holds", "\xef \xef\xec\b\xec" R "\r"), C("write no text", "\xef\xef"),
    C("latin", R "\xc4\xdf" "abc\r"), C("cr only", R "\r"), C("cr cr", R R "\r\r"), C("small reads", "\xee" "abcdefg\r" "\xee\xee\xee"), C("small read exact", "\xee" "ab\r" "\xee" "c\r"), C("small read 3", "\xee" "abc\r" "\xee"), C("read 0", "\xff" "ab\r" R), C("read 0 after", "ab\r\xff" R), C("two reads", R R "ab\rcd\r"), C("read lines", "ab\rcd\ref\r\xee\xee\xee\xee\xee"),
    C("help", R "ab\xe9" "c\r"), C("f1", R "ab\xea" "c\xeb" "d\r"), C("shift del bs tab", R "abcd\xe3\xf8\xec" "x\xf9\xec" "y\xfa" "z\r"),
    C("raw switch", "\xf1" "ab" R R "c\r\xf2" R "de\r"), C("raw switch typed", "ab\xf1" R R "c\xec\xf2" "d\r" R), C("raw typed lines", "ab\rcd\xf1" R R R), C("raw keys", "\xf1" "\xed\xe0\xed\xe7\xed\x03\xed\x1c\xed\x0d\xed\xf4\xed\xf5"), C("raw small", "\xf1" "abcdef\xee\xee\xee"), C("raw ctrl s", "\xf1" "\xed\x13\xef\xed\x11"), C("raw back", "\xf1" "abc\xf2" R "d\r"), C("raw reading then on", R "ab\xf1" "c\xec" "d"), C("raw off reading", "\xf1" R "\xf2" "ab\r"), C("mode 2", "\xf3" "ab" R R "c\r"), C("mode 2 up", "\xf3" "\xe0" R "\x03" R "\x1c" R),
    C("wait", "\xf6"), C("wait typed", "\xf6" "a\xec\r" R), C("wait line", "\xf6" "a\r" R), C("wait after line", "a\r\xf6" R), C("wait 0", "\xfe" "a\xfe\r\xfe" R "\xfe"), C("wait raw", "\xf1\xfe\xf6" "a" R "\xfe"), C("wait raw after", "\xf1" "a\xfe\xf6" R), C("wait and read", R "\xf6" "a\r"), C("wait long", "\xf7\xfb" "ab\r" R), C("wait eof", "\xf7" "\x1c" R),
    C("size", R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\xfc\xec\bX\xfd\xec\r"), C("size early", "\xfc" R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\x01X\r"), C("size history", R "one\r" "\xfc" R "\xe0\r"),
    C("paste nothing", R "ab\xf5\r"), C("ctrl \\ middle", R "abcd\xe3\xe3\x1c" R "x\r"), C("return middle", R "abcd\xe3\xe3\r"), C("nbsp", R "a\xa0" "b\r"),
    C("many lines", "1\r2\r3\r4\r5\r6\r7\r8\r9\ra\rb\rc\r" R R R R R R R R R R R R), C("ctrl x empties", "ab\rcd\r\x18" R R "x\r"), C("ctrl x ahead", "ab\rcd\x18" R "ef\r" R), C("bs ahead", "ab\r\b\b\bcd\r" R R), C("ctrl s reads", R "a\x13" "b\r" R "c\r\xec\x11"), C("ctrl s write", "\x13\xef\xec\x11"), C("ctrl s key", "\x13\xef\xec" "a\xec\r" R),
    C("ctrl s key bs", "\x13\xef" "a\b\xec\x11"), C("ctrl s ctrl a", "\x13\xef\x01\xec\x11"), C("ctrl b history", R "one\r" R "ab\x02\xe0\xec\r"), C("ctrl b y", R "abc\x02x\x19\r"), C("ctrl x y", R "abc\x18x\x19\r"), C("ctrl u y", R "abc de\x15x\x19\r"), C("ctrl w y", R "abc de\x17x\x19\r"), C("ctrl w w y", R "abc de fg\x17\x17x\x19\r"), C("ctrl y nothing", R "abc\x19\r"), C("ctrl y next line", R "abc\x01\x0b\r" R "x\x19\r"), C("ctrl y twice", R "abcd\xe3\xe3\x0b\x19\x19\r"), C("ctrl k twice y", R "abcd\xe3\x0b\xe3\x0b\x19\r"), C("ctrl j recalled", R "ab\x0a" "cd\r" R R "\xe0\r"), C("mode raw write", "ab\xf1\xef\xec" R "c"), C("mode raw held write", "ab\xef\xec\xf1\xec\xf2" "\r" R), C("ctrl s mode raw", "\x13\xef\xf1\xec"), C("read 0 eof", "\xff\x1c" R), C("wait raw line", "\xf1" "a\r\xfe" "b\xfe" R R), C("bs in raw", "\xf1" "ab\b" R), C("search tail", R "one\r" R "xyz\x01\xe4\xec\r"), C("cut then empty cut", R "abcd\xe3\xe3\x0b\x0b\x19\r"), C("ctrl y history", R "abc\x0b\r" R "x\x19\r"), C("ctrl k end y", R "ab cd\x17\x0b\x19\r"), C("shl up", R "one\r" R "two\r" R "six\r" R  "\xe6\xe0" "\xec" "\r"), C("up shl down", R "one\r" R "two\r" R "six\r" R  "\xe0\xe6\xe1" "\xec" "\r"), C("up shr down", R "one\r" R "two\r" R "six\r" R  "\xe0\xe7\xe1" "\xec" "\r"), C("up shl up", R "one\r" R "two\r" R "six\r" R  "\xe0\xe6\xe0" "\xec" "\r"), C("up shr up", R "one\r" R "two\r" R "six\r" R  "\xe0\xe7\xe0" "\xec" "\r"), C("up x down", R "one\r" R "two\r" R "six\r" R  "\xe0x\xe1" "\xec" "\r"), C("up x up", R "one\r" R "two\r" R "six\r" R  "\xe0x\xe0" "\xec" "\r"), C("up up x down", R "one\r" R "two\r" R "six\r" R  "\xe0\xe0x\xe1" "\xec" "\r"), C("up left down", R "one\r" R "two\r" R "six\r" R  "\xe0\xe3\xe1" "\xec" "\r"), C("up ctrl a down", R "one\r" R "two\r" R "six\r" R  "\xe0\x01\xe1" "\xec" "\r"), C("up del down", R "one\r" R "two\r" R "six\r" R  "\xe0\xe8\xe1" "\xec" "\r"), C("up bs down", R "one\r" R "two\r" R "six\r" R  "\xe0\b\xe1" "\xec" "\r"), C("up up shl down", R "one\r" R "two\r" R "six\r" R  "\xe0\xe0\xe6\xe1" "\xec" "\r"), C("up up shl up", R "one\r" R "two\r" R "six\r" R  "\xe0\xe0\xe6\xe0" "\xec" "\r"),
    C("ctrl j middle", R "abcd\xe3\xe3\x0a\xec" "x\r" R), C("ctrl j history", R "ab\x0a" "cd\r" R "\xe0\xec\xe0\xec\r"), C("wait lines", "a\rb\r\xfe" R "\xfe" R "\xfe"), C("wait eof 0", "\x1c\xfe" R "\xfe"), C("wait part", "a\r\xee\xfe" "bcdef\r\xee\xfe\xee\xfe"), C("mode in between", R "ab\xf1\xf2" "c\r"), C("raw then edit", "\xf1" "ab\xf2" "cd\r" R R), C("raw eof", "\xf1\x1c\xf2" R R "\r"), C("up in middle", R "one\r" R "abc\xe3\xe3\xe0\xec\r"), C("shift up twice edit", R "one\r" R "only\r" R "o\xe4z\xec\xe4\xec\r"), C("search then up", R "one\r" R "x\r" R "two\r" R "o\xe4\xe0\xec\r"), C("up then search", R "one\r" R "two\r" R "ox\r" R "\xe0\xe0\xe3\xe3\xe4\xec\r"), C("search empty after typing", R "one\r" R "two\r" R "a\b\xe4\xec\xe4\xec\r"), C("down first", R "one\r" R "ab\xe1\xec\r"), C("up at top typed", R "one\r" R "\xe0\xe0" "ab\xe1\xec\r"), C("history blanks", R " \r" R "a \r" R "a\r" R "\xe0\xec\xe0\xec\xe0\xec\r"),
    C("return in wrapped", R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\x01\r" R "x\r"), C("return exactly", R "0123456789abcdefghijklmnopqrstuvwxyzAB\r" R "x\r"), C("eof wrapped", R "0123456789abcdefghijklmnopqrstuvwxyzABCDEFG\x01\x1c" R "x\r"), C("control wrapped", R "0123456789abcdefghijklmnopqrstuvwxyzA\x0c" "B\x01x\r"), C("esc key", R "a\x1b" "[33mb\r"),
};
/* ---- opening */
static void fields(void)
{
    struct Window *w = win; if (!w) { printf(" no window\n"); return; }
    printf(" %d,%d %dx%d min %d %d max %d %d flags %08lx idcmp %lx title '%s' screen %s\n", w->LeftEdge, w->TopEdge, w->Width, w->Height, w->MinWidth, w->MinHeight, w->MaxWidth, w->MaxHeight, (long)w->Flags, (long)w->IDCMPFlags, w->Title ? (char *)w->Title : "(none)", w->WScreen == scr ? "HAN" : "other");
    if (cu) printf(" unit max %d %d org %d %d cu %d %d raw %02x%02x%02x modes %02x%02x%02x\n", cu->cu_XMax, cu->cu_YMax, cu->cu_XROrigin, cu->cu_YROrigin, cu->cu_XCP, cu->cu_YCP, cu->cu_RawEvents[0], cu->cu_RawEvents[1], cu->cu_RawEvents[2], cu->cu_Modes[0], cu->cu_Modes[1], cu->cu_Modes[2]);
}
static int windows(void) { struct Window *w; int n = 0; Forbid(); for (w = scr->FirstWindow; w; w = w->NextWindow) n++; Permit(); return n; }
static void openone(const char *name)
{
    BPTR f; int n; ScreenToFront(scr); n = windows(); printf("== open %s\n", name); f = opened(name); if (!f) return; Delay(5); printf(" windows %d interactive %ld err %ld arg1 %s\n", windows() - n, (long)IsInteractive(f), (long)IoErr(), arg1 ? "set" : "0");
    window(); Delay(3); fields(); if (win && win->Flags & WFLG_HASZOOM) { struct Window *w = win; ZipWindow(w); Delay(8); printf(" zoomed %d,%d %dx%d", w->LeftEdge, w->TopEdge, w->Width, w->Height); ZipWindow(w); Delay(8); printf(" back %d,%d %dx%d\n", w->LeftEdge, w->TopEdge, w->Width, w->Height); } { char *p = "x\n"; LONG r = Write(f, p, 2); printf(" write %ld %ld\n", (long)r, (long)IoErr()); } Close(f); Delay(8); printf(" windows after %d\n", windows() - n); fflush(stdout);
}
static void opens(int from, int to)
{
    static const char *const n[] = { "CON:", "CON:20/20/330/90/title/SCREENHAN", "CON:20/20/330/90//SCREENHAN", "CON:20/20/330/90/a title with blanks/SCREEN HAN", "CON:20/20/330/90/t/CLOSE/SCREENHAN", "CON:20/20/330/90/t/NOCLOSE/SCREENHAN", "CON:20/20/330/90/t/close/screenHAN", "CON:20/20/330/90/t/SMART/SCREENHAN", "CON:20/20/330/90/t/SIMPLE/SCREENHAN", "CON:20/20/330/90/t/INACTIVE/SCREENHAN",
        "CON:20/20/330/90/t/BACKDROP/SCREENHAN", "CON:20/20/330/90/t/NOBORDER/SCREENHAN", "CON:20/20/330/90/t/NOSIZE/SCREENHAN", "CON:20/20/330/90/t/NODRAG/SCREENHAN", "CON:20/20/330/90/t/NODEPTH/SCREENHAN", "CON:20/20/330/90/t/NODRAG/NOSIZE/NODEPTH/SCREENHAN", "CON:20/20/330/90//NODRAG/NOSIZE/NODEPTH/NOBORDER/BACKDROP/SCREENHAN",
        "CON:20/20/330/90/t/AUTO/SCREENHAN", "CON:20/20/330/90/t/AUTO/CLOSE/SCREENHAN", "CON:20/20/330/90/t/ALT10/10/200/60/SCREENHAN", "CON:20/20/330/90/t/ALT 10/10/200/60/SCREENHAN", "CON:20/20/330/90/t/nonsense/SCREENHAN", "CON:20/20/330/90/t/SCREENnothere", "CON:20/20/330/90/t/SCREENhan", "CON:20/20/330/90/t/SCREEN*",
        "CON:20/20", "CON:20/20/330", "CON:20/20/330/90", "CON:20/20/330/90/", "CON:/20/330/90/t/SCREENHAN", "CON:////t/SCREENHAN", "CON://///SCREENHAN", "CON:20/20/9999/9999/t/SCREENHAN", "CON:900/900/200/100/t/SCREENHAN", "CON:600/180/200/100/t/SCREENHAN", "CON:20/20/30/10/t/SCREENHAN", "CON:20/20/5/5/t/SCREENHAN", "CON:20/20/0/0/t/SCREENHAN", "CON:0/0/-1/-1/t/SCREENHAN", "CON:-1/-1/200/100/t/SCREENHAN", "CON:-1/-1/-1/-1/t/SCREENHAN", "CON:-5/10/200/100/t/SCREENHAN",
        "CON:20x/20/330/90/t/SCREENHAN", "CON:abc", "CON:abc/20/330/90/t", "CON:t/20/20/330/90/SCREENHAN", "CON: 20/ 20/ 330/ 90/t/SCREENHAN", "CON:+20/+20/+330/+90/t/SCREENHAN", "CON:20/20/330/90/\"t/u\"/SCREENHAN", "CON:20/20/330/90/t/WINDOW0/SCREENHAN", "CON:20/20/330/90/t/WAIT/SCREENnothere", "CON:20/20/330/90/t/CLOSER/SCREENHAN", "CON:20/20/330/90/t/CLO/SCREENHAN", "CON:20/20/330/90/t/ CLOSE/SCREENHAN", "CON:20/20/330/90/t/CLOSE /SCREENHAN", "CON:20/20/330/90/t//CLOSE/SCREENHAN", "CON:20/20/330/90/t/CLOSE/NOCLOSE/SCREENHAN",
        "RAW:20/20/330/90/t/SCREENHAN", "RAW:20/20/330/90/t/CLOSE/SCREENHAN", "RAW:", "CONSOLE:", "*", "CON:20/20/330/90/0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789/SCREENHAN", "CON:20/20/330/90/t/BACKDROP/AUTO/SCREENHAN", "CON:20/20/330/90/t/AUTO/INACTIVE/SCREENHAN", "con:20/20/330/90/t/SCREENHAN", "CON:20/20/330/90/t/ALT10/10/SCREENHAN", "CON:20/20/330/90/t/ALT/SCREENHAN", "CON:20/20/99999/90/t/SCREENHAN", "CON:20/20/330/90/t/SCREENHAN/CLOSE", "CON:20/20/330/90/t/WINDOW/SCREENHAN",
        "CON:20/20/6/90/t/SCREENHAN", "CON:20/20/8/90/t/SCREENHAN", "CON:20/20/10/90/t/SCREENHAN", "CON:20/20/12/90/t/SCREENHAN", "CON:20/20/16/90/t/SCREENHAN", "CON:20/20/18/90/t/SCREENHAN", "CON:20/20/65566/90/t/SCREENHAN", "CON:20/20/330/90/t/ALT30/40/210/70/SCREENHAN", "CON:20/20/330/90/t/ALT30/40/-1/-1/SCREENHAN", "CON:20/20/330/90/t/ALT/40//70/SCREENHAN", "CON:20/20/330/90/t/ALT30/40/20/20/SCREENHAN", "CON:20/20/330/90/t/ALT30/40/20/20/SMART/SCREENHAN", "CON:20/20/330/90/t/AUTO/WAIT/SCREENHAN", "CON:20/20/330/90/t/INACTIVE/BACKDROP/SMART/SCREENHAN", "CON:20/20/330/90/t/NOBORDER/CLOSE/SCREENHAN", "CON:20/20/330/90/t/WINDOW0x/SCREENHAN", "CON:20/20/330/90/t/CLOSE/SCREEN", "CON:20/20/330/90/t/CLOSE/SCREENHAN ", "CON:20/20/40/90/t/SCREENHAN", "CON:20/20/60/60/t/NOSIZE/SCREENHAN", "CON:20/20/60/30/t/NOBORDER/SCREENHAN", "CON:-/-/300/80/t/SCREENHAN", "CON:20 /20/300/80/t/SCREENHAN", "CON:020/0x20/300/80/t/SCREENHAN", "CON:20/20/330/90/t/screen han", "CON:a", "CON:20", "CON:20/", "CON:/", "CON:20/20/330/90/t/", "CON:20/20/330/90/t /SCREENHAN" };
    int i; for (i = from; i < sizeof(n) / sizeof(n[0]) && i < to; i++) openone(n[i]);
}
static void given(void)
{
    char b[80]; struct Window *w; BPTR f; int k; for (k = 0; k < 4; k++) { w = OpenWindowTags(0, WA_CustomScreen, (ULONG)scr, WA_Left, 30, WA_Top, 30, WA_Width, 300, WA_Height, 80, WA_Title, (ULONG)"mine", WA_Activate, TRUE, k == 3 ? WA_SimpleRefresh : TAG_DONE, TRUE, TAG_DONE);
    sprintf(b, k == 0 || k == 3 ? "CON:20/20/330/90/t/WINDOW0x%lx" : k == 1 ? "CON:20/20/330/90/t/WINDOW 0x%lx" : "CON:////t/WINDOW%lx/CLOSE", (long)w); printf("== given window %d\n", k); fflush(stdout); Delay(10); f = opened(b); ActivateWindow(w); Delay(5); if (!f) { CloseWindow(w); continue; } window(); printf(" same window %d\n", win == w); if (win == w) { fields(); Write(f, "in my window", 12); picshow("written"); reading(600); step('a'); step('b'); step(13); answers(8); finish(f); printf(" windows %d\n", windows()); if (windows()) CloseWindow(w); } else { Close(f); Delay(5); CloseWindow(w); } }
}
/* ---- packets */
static void packets(void)
{
    static const WORD t[] = { ACTION_NIL, 1, 2, 4, 6, 7, 8, 9, 10, 15, 16, 17, 18, 19, 21, 22, 23, 24, 26, 27, 28, 29, 31, 32, 33, 34, 40, 41, 1008, 1020, 1021, 1022, 1023, 1024, 1026, 1027, 1028, 1030, 1031, 1033, 1034, 1035, 1036, 2000, 2001, 2002, 2003, 2004, 2005, 2006, 2008, 2009, 4097, 4098, 4200, 512, 513, 514, 996, 997, 1009 };
    int raw, i; for (raw = 0; raw < 2; raw++) {
        BPTR f; printf("== packets %s\n", raw ? "RAW" : "CON"); f = opened(raw ? RW "/SCREENHAN" : W "/SCREENHAN"); if (!f) continue; window();
        for (i = 0; i < sizeof(t) / sizeof(t[0]); i++) { static LONG buf[100]; LONG r; if ((t[i] >= 2000 && t[i] < 2008) || t[i] == 513) continue; r = ask(t[i], arg1, (LONG)buf, 0); printf(" %d: %ld %ld\n", t[i], (long)r, (long)IoErr()); fflush(stdout); }
        { LONG r = ask(ACTION_SCREEN_MODE, 5, 0, 0); printf(" mode 5: %ld %ld\n", (long)r, (long)IoErr()); r = ask(ACTION_SCREEN_MODE, 0, 0, 0); printf(" mode 0: %ld %ld\n", (long)r, (long)IoErr()); r = ask(ACTION_SCREEN_MODE, 1, 0, 0); printf(" mode 1: %ld %ld\n", (long)r, (long)IoErr()); ask(ACTION_SCREEN_MODE, raw, 0, 0); }
        { struct InfoData *id = AllocVec(sizeof(*id), MEMF_PUBLIC | MEMF_CLEAR); LONG r; memset(id, 0x55, sizeof(*id)); r = ask(ACTION_DISK_INFO, MKBADDR(id), 0, 0); printf(" disk info %ld %ld: %lx %lx %lx %lx %lx %lx type %lx node %d inuse %d\n", (long)r, (long)IoErr(), (long)id->id_NumSoftErrors, (long)id->id_UnitNumber, (long)id->id_DiskState, (long)id->id_NumBlocks, (long)id->id_NumBlocksUsed, (long)id->id_BytesPerBlock, (long)id->id_DiskType, id->id_VolumeNode != 0, id->id_InUse != 0); r = ask(513, 0, 0, 0); printf(" undisk info %ld %ld\n", (long)r, (long)IoErr()); FreeVec(id); }
        { LONG r = ask(ACTION_WRITE, arg1, (LONG)"abc", 0); printf(" write 0: %ld %ld\n", (long)r, (long)IoErr()); r = ask(ACTION_WRITE, arg1, (LONG)"abc", -1); printf(" write -1: %ld %ld\n", (long)r, (long)IoErr()); r = ask(ACTION_CHANGE_SIGNAL, arg1, 0, 0); printf(" signal 0: %ld %d\n", (long)r, IoErr() == (LONG)&((struct Process *)FindTask(0))->pr_MsgPort); r = ask(ACTION_CHANGE_SIGNAL, arg1, (LONG)rport, 0); printf(" signal other: %ld %d\n", (long)r, IoErr() == (LONG)&((struct Process *)FindTask(0))->pr_MsgPort); r = ask(ACTION_CHANGE_SIGNAL, arg1, (LONG)&((struct Process *)FindTask(0))->pr_MsgPort, 0); printf(" signal me: %ld %d\n", (long)r, IoErr() == (LONG)rport); }
        fflush(stdout); finish(f);
    }
    /* pushing lines: 2000 to 2005 */
    for (i = 2000; i < 2008; i++) for (raw = 0; raw < 3; raw++) {
        BPTR f; static char l[] = "pushed\n"; LONG r; printf("== packet %d %s\n", i, raw == 1 ? "with a line waiting" : raw == 2 ? "while reading" : ""); f = opened(W "/SCREENHAN"); if (!f) continue; window();
        if (raw == 1) { step('a'); step(13); step('b'); answers(8); } if (raw == 2) { reading(600); step('a'); step('b'); answers(8); }
        r = ask(i, arg1, (LONG)l, 7); printf(" answer %ld %ld\n", (long)r, (long)IoErr()); r = ask(i, arg1, (LONG)"two\nlines\n", 10); printf(" answer %ld %ld\n", (long)r, (long)IoErr()); r = ask(i, arg1, (LONG)"half", 4); printf(" answer %ld %ld\n", (long)r, (long)IoErr()); answers(6); reading(600); reading(600); reading(600); answers(6); picshow("after"); finish(f); fflush(stdout);
    }
    for (i = 0; i < 2; i++) { BPTR f; static char l[] = "echo hi\n"; printf("== pushed in raw mode %d\n", i); f = opened(RW "/SCREENHAN"); if (!f) continue; window(); printf(" %ld", (long)ask(i ? 2003 : 2002, arg1, (LONG)l, 8)); printf(" %ld\n", (long)IoErr()); reading(600); answers(6); reading(3); answers(6); finish(f); }
}
static void tasks(const char *t) { struct Node *n; int k = 0; struct List *l; int j; Forbid(); for (j = 0; j < 2; j++) { l = j ? &SysBase->TaskReady : &SysBase->TaskWait; for (n = l->lh_Head; n->ln_Succ; n = n->ln_Succ) if (n->ln_Name && (!strcmp(n->ln_Name, "CON") || !strcmp(n->ln_Name, "RAW"))) { k++; if (*t) { struct Process *p = (APTR)n; Permit(); printf(" process %s pri %d stack %ld type %d\n", n->ln_Name, n->ln_Pri, (long)((UBYTE *)p->pr_Task.tc_SPUpper - (UBYTE *)p->pr_Task.tc_SPLower), n->ln_Type); Forbid(); } } } Permit(); printf(" %d handlers\n", k); }
static void rest(void)
{
    BPTR f, g, h; struct Process *me = (struct Process *)FindTask(0); struct MsgPort *old; LONG m0, m1; int i;
    printf("== nodes\n"); { struct DosList *l = LockDosList(LDF_DEVICES | LDF_READ); while ((l = NextDosEntry(l, LDF_DEVICES))) { struct DeviceNode *d = (struct DeviceNode *)l; UBYTE *n = BADDR(d->dn_Name); if (!memcmp(n + 1, "CON", 3) || !memcmp(n + 1, "RAW", 3)) printf(" %.*s task %d stack %ld pri %ld startup %lx gv %lx handler %d\n", n[0], n + 1, d->dn_Task != 0, (long)d->dn_StackSize, (long)d->dn_Priority, (long)d->dn_Startup, (long)d->dn_GlobalVec, d->dn_Handler != 0); } UnLockDosList(LDF_DEVICES | LDF_READ); }
    printf("== the process\n"); tasks(""); f = opened(W "/SCREENHAN"); tasks("x"); printf("== star\n"); old = SetConsoleTask(han); window(); g = Open("*", MODE_NEWFILE); printf(" star %d same handler %d arg1 %d\n", g != 0, g ? ((struct FileHandle *)BADDR(g))->fh_Type == han : 0, g ? ((struct FileHandle *)BADDR(g))->fh_Arg1 == arg1 : 0);
    h = Open("CONSOLE:", MODE_NEWFILE); printf(" console %d same handler %d\n", h != 0, h ? ((struct FileHandle *)BADDR(h))->fh_Type == han : 0); if (h) { Write(h, "console\n", 8); Close(h); } h = Open("CONSOLE:20/20/100/50", MODE_NEWFILE); printf(" console name %d %d\n", h != 0, h ? ((struct FileHandle *)BADDR(h))->fh_Type == han : 0); if (h) Close(h);
    { char b[8] = "*x"; h = Open(b, MODE_OLDFILE); printf(" *x %d %ld\n", h != 0, (long)IoErr()); if (h) Close(h); } tasks(""); Close(f); if (g) { Write(g, "still here\n", 11); picshow("first closed"); Close(g); } SetConsoleTask(old); Delay(10); tasks(""); printf(" windows %d\n", windows());
    printf("== the last one closes\n"); f = opened(W "/SCREENHAN"); { BPTR lk = Lock("CON:", ACCESS_READ); printf(" lock CON: %d %ld\n", lk != 0, (long)IoErr()); if (lk) UnLock(lk); } printf(" device proc %d\n", 1); window(); reading(600); step('a'); answers(6); finish(f); tasks("");
    printf("== close gadget\n"); f = opened(W "/CLOSE/SCREENHAN"); window(); reading(600); step('a'); step(0xf4); answers(12); picshow("closed"); reading(600); answers(12); step(0xf4); answers(12); printf(" windows %d\n", windows()); finish(f);
    printf("== close gadget first\n"); f = opened(W "/CLOSE/SCREENHAN"); window(); step(0xf4); answers(12); reading(600); answers(12); reading(600); answers(12); finish(f);
    printf("== close gadget wait\n"); f = opened(W "/CLOSE/SCREENHAN"); window(); step(0xf7); step(0xf4); answers(12); step(0xfe); answers(5); reading(600); answers(12); finish(f);
    printf("== close gadget auto\n"); f = opened(W "/AUTO/CLOSE/SCREENHAN"); printf(" windows %d\n", windows()); Write(f, "one\n", 4); printf(" windows %d\n", windows()); event(IECLASS_CLOSEWINDOW, 0, 0, 0); Delay(10); printf(" windows %d\n", windows()); Write(f, "two\n", 4); printf(" windows %d\n", windows()); window(); picshow("again"); reading(600); answers(8); step(0xf4); answers(12); printf(" windows %d\n", windows()); reading(600); answers(8); printf(" windows %d\n", windows()); window(); step(0xf4); answers(12); finish(f);
    printf("== auto read\n"); f = opened(W "/AUTO/SCREENHAN"); step(0xfe); answers(5); printf(" windows %d\n", windows()); step(0xf6); answers(30); printf(" windows %d\n", windows()); ask(ACTION_SCREEN_MODE, 1, 0, 0); printf(" windows %d\n", windows()); ask(ACTION_SCREEN_MODE, 0, 0, 0); reading(600); answers(8); printf(" windows %d\n", windows()); window(); finish(f);
    printf("== wait\n"); f = opened(W "/WAIT/SCREENHAN"); window(); Write(f, "stay", 4); Close(f); Delay(20); printf(" windows %d\n", windows()); if (windows()) { event(IECLASS_CLOSEWINDOW, 0, 0, 0); Delay(20); printf(" after the gadget %d\n", windows()); type(28); Delay(20); printf(" after ctrl-\\ %d\n", windows()); }
    printf("== wait close\n"); f = opened(W "/WAIT/CLOSE/SCREENHAN"); window(); Write(f, "stay", 4); Close(f); Delay(20); printf(" windows %d\n", windows()); if (windows()) { event(IECLASS_CLOSEWINDOW, 0, 0, 0); Delay(20); printf(" after the gadget %d\n", windows()); type(28); Delay(20); printf(" after ctrl-\\ %d\n", windows()); }
    printf("== wait text\n"); f = opened(W "/WAIT/SCREENHAN"); window(); Close(f); Delay(20); printf(" windows %d\n", windows()); if (windows()) { type('a'); type(13); Delay(20); printf(" after a line %d\n", windows()); type(28); Delay(20); printf(" after ctrl-\\ %d\n", windows()); }
    printf("== title change\n"); f = opened(W "/SCREENHAN"); window(); Write(f, "\x9b" "33mcolour", 10); picshow("written"); reading(600); step('a'); step('\t'); step('b'); answers(6); picshow("typed"); finish(f);
    printf("== close gadget raw\n"); f = opened(W "/CLOSE/SCREENHAN"); window(); ask(ACTION_SCREEN_MODE, -1, 0, 0); step(0xf4); reading(600); answers(12); step(0xf4); answers(12); step('a'); reading(600); answers(6); printf(" raw %02x%02x%02x\n", cu->cu_RawEvents[0], cu->cu_RawEvents[1], cu->cu_RawEvents[2]); finish(f); printf("== close gadget RAW:\n"); f = opened(RW "/CLOSE/SCREENHAN"); window(); reading(600); step(0xf4); answers(12); Write(f, "\x9b" "11{", 4); step(0xf4); answers(12); finish(f);
    printf("== own raw events\n"); f = opened(W "/SCREENHAN"); window(); Write(f, "\x9b" "12{", 4); reading(600); step('a'); SizeWindow(win, -10, 0); Delay(5); step('b'); step(13); answers(10); picshow("after"); finish(f); printf("== asked in cooked mode\n"); f = opened(W "/SCREENHAN"); window(); Write(f, "abc\x9b" "6n", 6); Write(f, "\x9b" "0 q", 4); reading(600); answers(6); step('x'); step(13); answers(6); picshow("after"); finish(f);
    printf("== below\n"); f = opened(W "/SCREENHAN"); window(); Write(f, "\x9b" "3;1Hbelow\x9b" "2;1Hright side\x9b" "2;1H", 28); reading(600); for (i = 0; i < 3; i++) step('a' + i); answers(3); picshow("over"); step(8); step(0xe3); step('x'); step(0x18); answers(3); picshow("after"); step(13); answers(3); finish(f);
    printf("== coloured\n"); f = opened(W "/SCREENHAN"); window(); Write(f, "\x9b" "33;42mp", 9); reading(600); step('a'); step(12); step('b'); step(8); step(0xe3); step('x'); answers(3); picshow("after"); step(13); answers(3); Write(f, "more", 4); picshow("more"); finish(f);
    printf("== disk info and auto\n"); f = opened(W "/AUTO/CLOSE/SCREENHAN"); window(); printf(" windows %d\n", windows()); event(IECLASS_CLOSEWINDOW, 0, 0, 0); Delay(10); printf(" after the gadget %d\n", windows()); printf(" undisk %ld\n", (long)ask(513, 0, 0, 0)); event(IECLASS_CLOSEWINDOW, 0, 0, 0); Delay(10); printf(" after the gadget %d\n", windows()); finish(f); printf(" windows %d\n", windows());
    printf("== two opens\n"); f = opened(W "/SCREENHAN"); { struct MsgPort *a; BPTR g2; old = SetConsoleTask(han); a = han; g2 = Open("*", MODE_OLDFILE); Close(f); Delay(5); printf(" windows %d\n", windows()); han = a; window(); reading(600); step('q'); step(13); answers(5); SetConsoleTask(old); finish(g2); } printf(" windows %d\n", windows());
    printf("== marking\n"); for (i = 0; i < 2; i++) { f = opened(i ? W "/SMART/SCREENHAN" : W "/SCREENHAN"); window(); Write(f, "some text here", 14); Delay(3); { struct InputEvent e; struct IEPointerPixel px; int k; for (k = 0; k < 4; k++) { memset(&e, 0, sizeof(e)); px.iepp_Screen = scr; px.iepp_Position.X = win->LeftEdge + cu->cu_XROrigin + (k < 2 ? 2 : 7) * 8 + 3; px.iepp_Position.Y = win->TopEdge + cu->cu_YROrigin + 4; e.ie_Class = IECLASS_NEWPOINTERPOS; e.ie_SubClass = IESUBCLASS_PIXEL; e.ie_Code = IECODE_NOBUTTON; e.ie_Qualifier = k > 1 ? IEQUALIFIER_LEFTBUTTON : 0; e.ie_EventAddress = &px; in->io_Command = IND_WRITEEVENT; in->io_Data = &e; in->io_Length = sizeof(e); DoIO((APTR)in); Delay(2); if (k == 1) event(IECLASS_RAWMOUSE, IECODE_LBUTTON, IEQUALIFIER_LEFTBUTTON | IEQUALIFIER_RELATIVEMOUSE, 0); } event(IECLASS_RAWMOUSE, IECODE_LBUTTON | 0x80, IEQUALIFIER_RELATIVEMOUSE, 0); Delay(3); } picshow(i ? "smart" : "simple"); finish(f); }
    fflush(stdout); printf("== paste\n"); f = opened(W "/SCREENHAN"); window(); { struct IOStdReq *io = AllocMem(sizeof(*io), MEMF_PUBLIC | MEMF_CLEAR); register APTR a6 __asm("a6"); register const char *a0 __asm("a0"); struct InfoData *id = AllocVec(sizeof(*id), MEMF_PUBLIC | MEMF_CLEAR); ask(ACTION_DISK_INFO, MKBADDR(id), 0, 0); a6 = ((struct IOStdReq *)id->id_InUse)->io_Device; a0 = "from the\nclipboard"; __asm volatile("jsr a6@(-60:W)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory"); FreeVec(id); FreeMem(io, sizeof(*io)); }
    reading(600); step('a'); step('b'); step(0xe3); step(0xf5); answers(25); picshow("pasted"); step(13); answers(8); reading(600); answers(8); finish(f); printf("== paste raw\n"); f = opened(RW "/SCREENHAN"); window(); reading(600); step(0xf5); answers(20); finish(f);
    printf("== long line\n"); f = opened(W "/SCREENHAN"); window(); reading(600); for (i = 0; i < 300; i++) step('a' + i % 26); answers(10); picshow("300"); step(13); answers(10); finish(f);
    printf("== typed ahead\n"); f = opened(W "/SCREENHAN"); window(); for (i = 0; i < 60; i++) { step('a' + i % 26); step('b'); step(13); } answers(10); for (i = 0; i < 60; i++) { reading(600); answers(1); } picshow("read"); finish(f);
    printf("== history bytes\n"); f = opened(W "/SCREENHAN"); window(); for (i = 0; i < 26; i++) { int j; reading(600); for (j = 0; j < 100; j++) step(j ? 'x' : '0' + i % 10); step(13); while (waiting("read")) { struct Message *m; WaitPort(rport); m = GetMsg(rport); ((struct Pk *)m)->busy = 0; } } { int k = 0; for (i = 0; i < 30; i++) { step(0xe0); answers(2); if (cu->cu_XCP) k++; else break; } printf(" kept %d\n", k); } reading(600); step(13); answers(6); finish(f);
    printf("== line length\n"); f = opened(W "/SCREENHAN"); window(); { struct Pk *p = post("read", ACTION_READ, arg1, 0, 0); static char big[3000]; answers(3); (void)p; for (i = 0; i < 700; i++) step('a' + i % 26); step(13); answers(4); i = ask(ACTION_READ, arg1, (LONG)big, 3000); printf(" %d of 701, last %02x %02x\n", i, big[i - 2], big[i - 1]); } finish(f);
    printf("== history length\n"); f = opened(W "/SCREENHAN"); window(); for (i = 0; i < 120; i++) { char b[24]; int j; reading(600); sprintf(b, "line number %d\r", i); for (j = 0; b[j]; j++) step(b[j]); answers(1); } { int k = 0; for (i = 0; i < 125; i++) { step(0xe0); answers(2); if (cu->cu_XCP) k++; else break; } printf(" kept %d\n", k); step(0xe1); } answers(6); picshow("oldest"); reading(600); step(13); answers(6); finish(f);
    printf("== long writes\n"); f = opened(W "/SCREENHAN"); window(); { static char b[600]; for (i = 0; i < 600; i++) b[i] = i % 40 == 39 ? '\n' : 'a' + i % 26; printf(" %ld\n", (long)Write(f, b, 600)); step(0xf0); step(0xf0); step(0xf0); answers(5); picshow("written"); } finish(f);
    printf("== memory\n"); f = Open(W "/SCREENHAN", MODE_OLDFILE); Close(f); Delay(10); m0 = AvailMem(MEMF_ANY); for (i = 0; i < 5; i++) { f = opened(W "/SCREENHAN"); window(); reading(600); step('a'); step(13); answers(5); reading(600); step(0xe0); step(13); answers(5); finish(f); Delay(5); } m1 = AvailMem(MEMF_ANY); printf(" five windows: %ld bytes less\n", (long)(m0 - m1));
    f = opened(W "/SCREENHAN"); { struct Window *w; window(); w = win; for (i = 0; i < 0; i++) ; m0 = AvailMem(MEMF_ANY); (void)w; } finish(f); (void)me;
}
/* what the handler says to ConClip: a port with its name of our own, and then the same to the real one */
static void hex(const char *t, APTR p, int n) { UBYTE *b = p; int i; printf(" %s:", t); for (i = 0; i < n; i++) printf(i % 4 ? "%02x" : " %02x", b[i]); printf("\n"); }
static struct MsgPort *volatile lport; static volatile int ldone, lcount; static struct { int len, type; char who[30]; int same, extra; UBYTE body[100], more[2][64]; ULONG at[2]; } heard[8];
static void listener(void)
{
    struct MsgPort *p = CreateMsgPort(); struct Message *m; p->mp_Node.ln_Name = "ConClip.rendezvous"; p->mp_Node.ln_Pri = 10; AddPort(p); lport = p;
    while (!ldone) { Wait(1L << p->mp_SigBit | SIGBREAKF_CTRL_C); while ((m = GetMsg(p))) { if (lcount < 8) { struct Task *t = m->mn_ReplyPort ? m->mn_ReplyPort->mp_SigTask : 0; int k, n = 0, i = lcount; heard[i].len = m->mn_Length; heard[i].type = m->mn_Node.ln_Type; memcpy(heard[i].body, m + 1, 60); strncpy(heard[i].who, t && t->tc_Node.ln_Name ? t->tc_Node.ln_Name : "?", 29);
            for (k = 0; k < 10 && n < 2; k++) { ULONG a = ((ULONG *)(m + 1))[k]; if (a > 0x1000 && !(a & 1) && TypeOfMem((APTR)a)) { heard[i].at[n] = k; memcpy(heard[i].more[n++], (APTR)a, 64); } } heard[i].extra = n; lcount++; } ReplyMsg(m); } }
    RemPort(p); DeleteMsgPort(p); Forbid(); lport = 0;
}
static void told(void)
{
    int i, n; for (i = 0; i < lcount; i++) { printf(" message of %d, type %d, from '%s'\n", heard[i].len, heard[i].type, heard[i].who); hex("rest", heard[i].body, 60); for (n = 0; n < heard[i].extra; n++) { printf("  long %ld points to", (long)heard[i].at[n]); hex("", heard[i].more[n], 64); } } if (!lcount) printf(" no message\n"); lcount = 0; fflush(stdout);
}
/* marks from column a of row 0 to column b of row r with the mouse */
static void mark(int a, int b, int r)
{
    struct InputEvent e; struct IEPointerPixel px; int k; for (k = 0; k < 4; k++) { memset(&e, 0, sizeof(e)); px.iepp_Screen = scr; px.iepp_Position.X = win->LeftEdge + cu->cu_XROrigin + (k < 2 ? a : b) * 8 + 3; px.iepp_Position.Y = win->TopEdge + cu->cu_YROrigin + 4 + (k < 2 ? 0 : r * 8); e.ie_Class = IECLASS_NEWPOINTERPOS; e.ie_SubClass = IESUBCLASS_PIXEL; e.ie_Code = IECODE_NOBUTTON; e.ie_Qualifier = k > 1 ? IEQUALIFIER_LEFTBUTTON : 0; e.ie_EventAddress = &px;
        in->io_Command = IND_WRITEEVENT; in->io_Data = &e; in->io_Length = sizeof(e); DoIO((APTR)in); Delay(2); if (k == 1) event(IECLASS_RAWMOUSE, IECODE_LBUTTON, IEQUALIFIER_LEFTBUTTON | IEQUALIFIER_RELATIVEMOUSE, 0); if (k > 1) { memset(&e, 0, sizeof(e)); e.ie_Class = IECLASS_RAWMOUSE; e.ie_Code = IECODE_NOBUTTON; e.ie_Qualifier = IEQUALIFIER_LEFTBUTTON | IEQUALIFIER_RELATIVEMOUSE; e.ie_X = 1; in->io_Data = &e; DoIO((APTR)in); Delay(4); } }
    event(IECLASS_RAWMOUSE, IECODE_LBUTTON | 0x80, IEQUALIFIER_RELATIVEMOUSE, 0); Delay(3);
}
/* the handler's question asked by us: what does ConClip answer? */
static void question(void)
{
    static ULONG body[40]; struct { struct Message m; ULONG b[30]; } *q = AllocMem(sizeof(*q), MEMF_PUBLIC | MEMF_CLEAR); int c, i; BPTR f = opened(W "/SCREENHAN"); window(); Write(f, "one\nsecond line\nthird", 21); mark(0, 4, 1); key(0x33, IEQUALIFIER_RCOMMAND); Delay(60);
    for (c = 0x18; c < 0x1c; c++) {
        struct MsgPort *p; for (i = 0; i < 30; i++) q->b[i] = 0; q->b[0] = c; q->m.mn_Length = 40; q->m.mn_ReplyPort = port; q->m.mn_Node.ln_Type = NT_MESSAGE; Forbid(); if ((p = FindPort("ConClip.rendezvous"))) PutMsg(p, &q->m); Permit(); if (!p) { printf(" no port\n"); break; }
        for (i = 0; i < 100 && !GetMsg(port); i++) Delay(1); printf(" code %x: %s, length %d\n", c, i < 100 ? "answered" : "no answer", q->m.mn_Length); hex("body", q->b, 32); if (i == 100) break;
        for (i = 0; i < 8; i++) { ULONG a = q->b[i]; if (a > 0x1000 && !(a & 1) && TypeOfMem((APTR)a)) { int k; memcpy(body, (APTR)a, 64); printf("  long %d points to", i); hex("", body, 64); for (k = 0; k < 16; k++) { ULONG z = body[k]; if (z > 0x1000 && TypeOfMem((APTR)z) && !(z & 1)) { static UBYTE in2[48]; memcpy(in2, (APTR)z, 48); printf("    its long %d points to", k); hex("", in2, 48); } } } }
        fflush(stdout);
    }
    for (c = 0; c < 2; c++) {        /* given back or not: what happens to the memory? */
        LONG before = AvailMem(MEMF_ANY); for (i = 0; i < 20; i++) { struct MsgPort *p; int k; for (k = 0; k < 30; k++) q->b[k] = 0; q->b[0] = 0x19; for (k = 0; k < 1 + c; k++) { Forbid(); if ((p = FindPort("ConClip.rendezvous"))) PutMsg(p, &q->m); Permit(); if (p) { WaitPort(port); GetMsg(port); } } }
        printf(" 20 questions, %s: %ld bytes less, last code %lx, list %s\n", c ? "given back" : "kept", before - (LONG)AvailMem(MEMF_ANY), (long)q->b[0], ((struct MinList *)&q->b[2])->mlh_Head->mln_Succ ? "full" : "empty"); fflush(stdout);
    }
    finish(f); FreeMem(q, sizeof(*q));
}
static void clip(void)
{
    static const char *const names[] = { "ConClip on", "with a listener", "without ConClip" }; BPTR f; int i, k;
    for (k = 0; k < 3; k++) {
        printf("== %s\n", names[k]); if (k == 1) { CreateNewProcTags(NP_Entry, (ULONG)listener, NP_Name, (ULONG)"listener", NP_StackSize, 8000, NP_Priority, 6, TAG_END); while (!lport) Delay(1); } if (k == 2) { Execute("ConClip >NIL: OFF", 0, Output()); Delay(50); }
        for (i = 0; i < 3; i++) {
            f = opened(i ? i == 1 ? W "/SCREENHAN" : RW "/SCREENHAN" : W "/SCREENHAN"); window(); Write(f, i ? "copy this\nand" : "one\nsecond\n", i ? 13 : 11); if (k == 1) { printf(" opened\n"); told(); }
            if (i == 0) mark(0, 2, 1); else mark(0, 8, 0);
            key(0x33, IEQUALIFIER_RCOMMAND); Delay(60); if (k == 1) { printf(" copied\n"); told(); } reading(600); if (i < 2) { step('a'); step('b'); step(0xe3); } step(0xf5); answers(60); if (k == 1) { printf(" pasted\n"); told(); } picshow("pasted"); reading(600); if (i < 2) step(13); answers(20); picshow("then"); finish(f); if (k == 1) told();
        }
        if (k == 1) { ldone = 1; Signal(lport->mp_SigTask, SIGBREAKF_CTRL_C); while (lport) Delay(1); }
    }
}/* ---- who gets Ctrl-C, and AUTO without the info packet (that one keeps the window open) */
static BPTR kfile; static volatile int kdo, kup; static volatile ULONG kgot; static char kbuf[80];
static void kid(void) { kup = 1; while (kdo >= 0) { if (kdo == 1) { kdo = 0; Write(kfile, "kid\n", 4); } if (kdo == 2) { kdo = 0; Read(kfile, kbuf, 80); } if (kdo == 3) { BPTR g; kdo = 0; SetConsoleTask(han); g = Open("*", MODE_OLDFILE); while (!kdo) Delay(1); Close(g); kdo = 0; } kgot |= SetSignal(0, 0xf000) & 0xf000; Delay(1); } kgot |= SetSignal(0, 0xf000) & 0xf000; Forbid(); kup = 0; }
static void whom(const char *t) { Delay(5); kgot = 0; SetSignal(0, 0xf000); step(3); Delay(8); printf(" %s: me %d, the other %d\n", t, (SetSignal(0, 0xf000) & 0xf000) != 0, kgot != 0); fflush(stdout); }
static void who(void)
{
    BPTR f, g; struct FileHandle *h; printf("== ctrl-c\n"); f = kfile = Open(W "/SCREENHAN", MODE_OLDFILE); h = BADDR(f); han = h->fh_Type; arg1 = h->fh_Arg1; window(); CreateNewProcTags(NP_Entry, (ULONG)kid, NP_Name, (ULONG)"kid", NP_StackSize, 8000, TAG_END); while (!kup) Delay(1);
    whom("opened"); Write(f, "me\n", 3); whom("I wrote"); kdo = 1; whom("other wrote"); Write(f, "me\n", 3); whom("I wrote again"); kdo = 2; whom("other reads"); step(13); whom("other has read"); reading(80); whom("I read"); step(13); answers(5); whom("I have read"); kdo = 3; whom("other opened *"); kdo = 9; whom("other closed *"); ask(ACTION_CHANGE_SIGNAL, arg1, (LONG)&((struct Process *)FindTask(0))->pr_MsgPort, 0); whom("changed to me"); kdo = 2; whom("other reads"); step(13); whom("and has read"); kdo = -1; while (kup) Delay(1); whom("other is gone"); Close(f);
    printf("== auto alone\n"); f = opened(W "/AUTO/SCREENHAN"); printf(" windows %d", windows()); ask(ACTION_SCREEN_MODE, 0, 0, 0); printf(" mode %d", windows()); ask(ACTION_IS_FILESYSTEM, 0, 0, 0); ask(2002, arg1, (LONG)"x\n", 2); printf(" pushed %d", windows()); reading(80); answers(5); printf(" read pushed %d", windows()); reading(80); answers(5); printf(" read %d", windows()); step('a'); step(0xf4); answers(8); printf(" gadget %d", windows()); reading(80); answers(8); printf(" read %d\n", windows()); step(0xf4); answers(8); printf(" gadget %d", windows()); step(0xf4); answers(8); printf(" gadget %d", windows()); Write(f, "x\n", 2); printf(" write %d", windows()); step('a'); Delay(3); step(0xf4); answers(8); printf(" gadget with text %d", windows()); reading(80); answers(8); step('b'); step(13); answers(8); printf(" line %d\n", windows()); finish(f); printf(" windows %d\n", windows());
    printf("== auto close\n"); f = opened(W "/AUTO/SCREENHAN"); post("wait", ACTION_WAIT_CHAR, 2000000, 0, 0); answers(5); printf(" wait %d", windows()); step(0xf4); answers(8); printf(" gadget %d\n", windows()); finish(f);
    printf("== auto wait\n"); f = opened(W "/AUTO/WAIT/SCREENHAN"); Close(f); Delay(10); printf(" never used %d\n", windows()); f = opened(W "/AUTO/WAIT/SCREENHAN"); Write(f, "x\n", 2); Close(f); Delay(10); printf(" used %d", windows()); event(IECLASS_CLOSEWINDOW, 0, 0, 0); Delay(15); printf(" gadget %d\n", windows());
    printf("== front screen\n"); ScreenToFront(scr); Delay(5); f = opened("CON:20/20/330/90/t/SCREEN*"); printf(" *: %d\n", windows()); if (f) Close(f); Delay(5); f = opened("CON:20/20/330/90/t/SCREEN"); printf(" nothing: %d\n", windows()); if (f) Close(f); Delay(5);
    { struct Screen *s2 = OpenScreenTags(0, SA_Width, 640, SA_Height, 200, SA_Depth, 1, SA_DisplayID, 0x8000, SA_Title, (ULONG)"private", TAG_DONE); f = opened("CON:20/20/330/90/t/SCREEN*"); printf(" * with a private one in front: han %d private %d\n", windows(), s2->FirstWindow != 0); if (f) Close(f); Delay(5); CloseScreen(s2); }
    printf("== port without open\n"); { struct MsgPort *p = DeviceProc("CON:20/20/330/90/t/SCREENHAN"); LONG r; printf(" port %d", p != 0); if (p) { r = DoPkt(p, ACTION_IS_FILESYSTEM, 0, 0, 0, 0, 0); printf(" answer %ld %ld windows %d\n", (long)r, (long)IoErr(), windows()); } Delay(10); tasks(""); } (void)g;
}
/* ---- random */
static ULONG seed; static int rnd(int n) { seed = seed * 1103515245 + 12345; return (seed >> 16 & 0x7fff) % n; }
static void randoms(int s, int count)
{
    static const UBYTE sp[] = { 8, 8, 8, 8, 0xe0, 0xe0, 0xe0, 0xe1, 0xe2, 0xe2, 0xe3, 0xe3, 0xe3, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe8, 1, 26, 24, 21, 11, 11, 23, 23, 9, 3, 28, 0xec, 0xef, 0xf0, 25, 0xee, 0xed, 0xe4, 0xfe, 18 }; int i, n, k; static char b[500];
    for (i = 0; i < count; i++) {
        char name[60], con[60]; seed = s * 7919 + i; rnd(9); n = 0; k = 6 + rnd(30); sprintf(con, "CON:20/20/%d/%d/t", 120 + rnd(250), 50 + rnd(70));
        b[n++] = 0xed; while (k-- && n < 450) switch (rnd(7)) {
        case 0: { int l = 1 + rnd(30); while (l--) b[n++] = 'a' + rnd(26); break; } case 1: { int l = 1 + rnd(6); while (l--) b[n++] = "abcxyz"[rnd(6)]; b[n++] = ' '; break; }
        case 2: b[n++] = 13; if (rnd(5)) b[n++] = 0xed; break; default: b[n++] = sp[rnd(sizeof(sp))]; if (!rnd(4)) { UBYTE c = b[n - 1]; int l = rnd(4); if (c != 0xed && c != 0xee && c != 0xef) while (l--) b[n++] = c; } }
        sprintf(name, "rand %d.%d %s", s, i, con); script(name, con, b, n, 1); printf(" text "); quote(b, n); printf("\n");
    }
}
int main(int argc, char **argv)
{
    int i, a = argc > 2 ? atoi(argv[2]) : 0, z = argc > 3 ? atoi(argv[3]) : 9999; const char *what = argc > 1 ? argv[1] : "edit"; struct TextAttr ta = { "topaz.font", 8, 0, FPF_ROMFONT };
    IntuitionBase = (APTR)OpenLibrary("intuition.library", 37); GfxBase = (APTR)OpenLibrary("graphics.library", 37); KeymapBase = OpenLibrary("keymap.library", 37); font = OpenFont(&ta);
    scr = OpenScreenTags(0, SA_Width, 640, SA_Height, 200, SA_Depth, 2, SA_DisplayID, 0x8000, SA_Font, (ULONG)&ta, SA_Title, (ULONG)"hancmp", SA_PubName, (ULONG)"HAN", TAG_DONE);
    if (!scr || !font) { printf("no screen\n"); return 20; } PubScreenStatus(scr, 0); glyphs(); port = CreateMsgPort(); rport = CreateMsgPort(); InitRastPort(&tmp); tmp.BitMap = AllocBitMap(704, 1, 2, BMF_CLEAR, 0);
    in = CreateIORequest(port, sizeof(*in)); OpenDevice("input.device", 0, (APTR)in, 0); (void)brk;
    if (!strcmp(what, "edit")) for (i = a; i < sizeof(edits) / sizeof(edits[0]) && i < z; i++) script(edits[i].name, W, edits[i].s, edits[i].n, 1);
    else if (!strcmp(what, "raw")) for (i = a; i < sizeof(edits) / sizeof(edits[0]) && i < z; i++) script(edits[i].name, RW, edits[i].s, edits[i].n, 1);
    else if (!strcmp(what, "open")) { opens(a, z); if (z > 100) given(); } else if (!strcmp(what, "packets")) packets(); else if (!strcmp(what, "rest")) rest(); else if (!strcmp(what, "clip")) clip(); else if (!strcmp(what, "who")) who(); else if (!strcmp(what, "question")) { printf("== question\n"); question(); } else if (!strcmp(what, "rand")) randoms(a ? a : 1, z);
    else if (!strcmp(what, "look")) { static char b[600]; char *q = argv[2]; int n = 0; while (*q) { if (*q == '\\') { char h[3]; h[0] = q[1]; h[1] = q[2]; h[2] = 0; b[n++] = strtol(h, 0, 16); q += 3; } else b[n++] = *q++; } script("look", W, b, n, 1); }
    CloseDevice((APTR)in); for (i = 0; i < 50 && !CloseScreen(scr); i++) Delay(10); if (i == 50) printf("the screen stays\n"); printf("ended\n"); fflush(stdout); return 0;
}
