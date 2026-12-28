/* SPDX-License-Identifier: MPL-2.0 */
/* gpcmp mouse|stick [ours] - what does gameport.device answer? On unit 1; the emulator moves the controller in port 2 on a schedule (gptest.py), a click in port 1
 * marks where a part begins and ends, so two ROMs see the same moves in the same picture. ours: also what 3.1's does not survive */
#include <exec/types.h>
#include <exec/io.h>
#include <exec/errors.h>
#include <devices/gameport.h>
#include <devices/inputevent.h>
#include <hardware/custom.h>
#include <hardware/cia.h>
#include <graphics/gfxbase.h>
#include <exec/execbase.h>
#include <hardware/intbits.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define hw ((volatile struct Custom *)0xdff000)
#define cia ((volatile struct CIA *)0xbfe001)
struct GfxBase *GfxBase;
static struct MsgPort *port; static struct IOStdReq *a, *b;
static struct InputEvent ev[200]; static struct GamePortTrigger tg;
static struct Library *pot;
static void beginio(struct IOStdReq *io) { register APTR a1 __asm("a1") = io; register APTR a6 __asm("a6") = io->io_Device; __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory"); }
static LONG abortio(struct IOStdReq *io) { register APTR a1 __asm("a1") = io; register APTR a6 __asm("a6") = io->io_Device; register LONG d0 __asm("d0"); __asm volatile("jsr a6@(-36:W)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory"); return d0; }
static void go(struct IOStdReq *io, UWORD cmd, APTR data, ULONG len, UBYTE fl)
{ io->io_Command = cmd; io->io_Data = data; io->io_Length = len; io->io_Actual = 0x55; io->io_Offset = 0x66; io->io_Error = 0x77; io->io_Flags = fl; io->io_Message.mn_Node.ln_Type = NT_MESSAGE; beginio(io); }
static int got(struct IOStdReq *io, int n) { struct Message *m; do { if ((m = GetMsg(port))) return m == (APTR)io ? 1 : 2; if (n) WaitTOF(); } while (n-- > 0); return 0; }
static void res(const char *s, struct IOStdReq *io, int m) { printf("%s: msg %d err %d act %ld fl %x type %d\n", s, m, io->io_Error, io->io_Actual, io->io_Flags & 0x7f, io->io_Message.mn_Node.ln_Type); }
static void events(int n);
/* which bits of potgo.resource are free */
static UWORD potfree(void) { register ULONG d0 __asm("d0") = 0xffff; register APTR a6 __asm("a6") = pot; UWORD f; __asm volatile("jsr a6@(-6:W)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); f = d0;
    d0 = f; __asm volatile("jsr a6@(-12:W)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return f; }
/* what the hardware shows in each picture, looked at right before and right after the device: gptest.py works out from it what has to be reported */
static volatile ULONG seen[400], before[400]; static volatile int sn; static int atype, atrig, aclear;
static ULONG state(void) { return (ULONG)hw->joy1dat << 16 | (hw->potinp & 0x5000) | (cia->ciapra & 0x80); }
void look(void) { if (sn < 400) seen[sn] = state(); sn++; }
void look0(void) { if (sn < 400) before[sn] = state(); }
extern void server(void), server0(void); __asm("_server0: jsr _look0\n moveq #0,d0\n rts\n"); __asm("_server: jsr _look\n moveq #0,d0\n rts\n");
static struct Interrupt vb, vb0;
static int button(void) { return !(cia->ciapra & 0x40); }
static int trig(int keys, int time, int dx, int dy) { int r; atrig = sn; tg.gpt_Keys = keys; tg.gpt_Timeout = time; tg.gpt_XDelta = dx; tg.gpt_YDelta = dy; go(b, GPD_SETTRIGGER, &tg, sizeof(tg), IOF_QUICK); r = got(b, 0); printf("trigger %d %d %d %d: msg %d err %d fl %x\n", keys, time, dx, dy, r, b->io_Error, b->io_Flags); return r; }
static void type(int t) { UBYTE c = t; int r; atype = sn; go(b, GPD_SETCTYPE, &c, 1, IOF_QUICK); r = got(b, 0); printf("type %d: msg %d err %d fl %x", t, r, b->io_Error, b->io_Flags); c = 99; go(b, GPD_ASKCTYPE, &c, 1, IOF_QUICK); got(b, 0); printf(" is %d act %ld pot free %04x\n", (BYTE)c, b->io_Actual, potfree()); }
static void clear(void) { aclear = sn; go(b, CMD_CLEAR, 0, 0, IOF_QUICK); got(b, 0); }
static void events(int n)
{ struct InputEvent *e; for (e = ev; n > 0; n--, e++) printf("  c%d.%d %02x q%04x x%d y%d t%ld.%ld n%d\n", e->ie_Class, e->ie_SubClass, e->ie_Code, e->ie_Qualifier, e->ie_X, e->ie_Y, e->ie_TimeStamp.tv_secs, e->ie_TimeStamp.tv_micro, e->ie_NextEvent == e + 1 ? 1 : e->ie_NextEvent ? 2 : 0); }
/* everything that is there now */
static void drain(int room)
{ int r, n = 0; for (;;) { memset(ev, 0xEE, sizeof(ev)); go(b, GPD_READEVENT, ev, room, IOF_QUICK); r = got(b, 0); if (!r && !(b->io_Flags & 1)) { abortio(b); got(b, 3); printf(" (%d reads)\n", n); return; } n++; res("read", b, r); if (b->io_Error) return; events(b->io_Actual / 22); if (n > 40) return; } }
/* one part: waits for the mark, shows every event until the next one. late: reads only at the end */
static void part(const char *name, int k, int ctype, int keys, int time, int dx, int dy, int late)
{
    int out = 0, n = 0, r;
    while (button()) WaitTOF(); while (!button()) WaitTOF();
    printf("-- %s %d\n", name, k); WaitTOF(); sn = 0; type(ctype); trig(keys, time, dx, dy); while (button()) WaitTOF(); clear();
    while (!button()) {
        if (!late && !out) { memset(ev, 0xEE, 44); go(b, GPD_READEVENT, ev, 22, 0); out = 1; }
        if (out && got(b, 0)) { out = 0; if (b->io_Error) { res("read", b, 1); break; } events(b->io_Actual / 22); if (++n > 150) break; continue; }
        WaitTOF();
    }
    if (out) { abortio(b); got(b, 3); }
    r = sn; if (late) drain(late);
    printf("~ seen %d %d %d %d %d %d %d %d:", ctype, keys, time, dx, dy, atype, atrig, aclear); for (n = 0; n < r && n < 400; n++) { printf(" %lx", seen[n]); if (before[n] != seen[n]) printf("/%lx", before[n]); } printf("\n");
}

int main(int argc, char **argv)
{
    int i, k, r;
    int stick = argc > 1 && argv[1][0] == 's', ours = argc > 2;
    vb.is_Node.ln_Type = NT_INTERRUPT; vb.is_Node.ln_Pri = -1; vb.is_Node.ln_Name = "gpcmp"; vb.is_Code = server; AddIntServer(INTB_VERTB, &vb); vb0 = vb; vb0.is_Node.ln_Pri = 5; vb0.is_Code = server0; AddIntServer(INTB_VERTB, &vb0);
    pot = OpenResource("potgo.resource");
    setvbuf(stdout, NULL, _IOLBF, 1024);
    GfxBase = (APTR)OpenLibrary("graphics.library", 0);
    port = CreateMsgPort(); a = (APTR)CreateIORequest(port, sizeof(*a)); b = (APTR)CreateIORequest(port, sizeof(*b));
    for (i = -1; i < 4; i++) { r = OpenDevice("gameport.device", i, (APTR)a, 0); printf("open %d: %d err %d unit %d\n", i, r, a->io_Error, a->io_Unit != 0); if (!r) { UBYTE t = 99; struct GamePortTrigger g; memset(&g, 0xEE, 8); go(a, GPD_ASKCTYPE, &t, 1, 1); got(a, 0); printf(" type %d", (BYTE)t); go(a, GPD_ASKTRIGGER, &g, 8, 1); got(a, 0); printf(" trigger %x %d %d %d act %ld\n", g.gpt_Keys, g.gpt_Timeout, g.gpt_XDelta, g.gpt_YDelta, a->io_Actual); CloseDevice((APTR)a); printf(" closed: unit %d dev %d\n", a->io_Unit != 0, (LONG)a->io_Device); } }
    OpenDevice("gameport.device", 1, (APTR)a, 0); OpenDevice("gameport.device", 1, (APTR)b, 0);
    { struct Library *l = (APTR)a->io_Device; printf("lib type %d pri %d flags %x neg %d open %d units %d\n~ version %d.%d pos %d %s", l->lib_Node.ln_Type, l->lib_Node.ln_Pri, l->lib_Flags, l->lib_NegSize, l->lib_OpenCnt, a->io_Unit != b->io_Unit, l->lib_Version, l->lib_Revision, l->lib_PosSize, (char *)l->lib_IdString); }
    for (i = 0; i < 18; i++) if (i != CMD_READ && (ours || (i != CMD_RESET && i != CMD_FLUSH)) && i != GPD_READEVENT && i != GPD_SETCTYPE && i != GPD_SETTRIGGER) for (k = 0; k < 2; k++) { char s[30]; UBYTE buf[40]; memset(buf, 0, 40); go(a, i, buf, 8, k); r = got(a, 0); sprintf(s, "command %d quick %d", i, k); res(s, a, r); }
    { struct Node *n; for (n = ((struct List *)SysBase->IntVects[INTB_VERTB].iv_Data)->lh_Head; n->ln_Succ; n = n->ln_Succ) printf("~ vertb pri %d %s\n", n->ln_Pri, n->ln_Name ? n->ln_Name : "-"); }
    printf("pot free %04x\n", potfree());
    for (i = 0; i < 12; i++) { struct GamePortTrigger g[2]; memset(g, 0xEE, 16); go(a, GPD_ASKTRIGGER, g, i, 1); r = got(a, 0); printf("ask %d: msg %d err %d act %ld:", i, r, a->io_Error, a->io_Actual); for (k = 0; k < 12; k++) printf(" %02x", ((UBYTE *)g)[k]); printf("\n"); }
    for (i = -3; i < 7; i++) type(i);
    for (i = 0; i < 2; i++) { UBYTE c = 1; go(b, GPD_SETCTYPE, &c, i * 2, 1); r = got(b, 0); printf("set type length %d: msg %d err %d act %ld\n", i * 2, r, b->io_Error, b->io_Actual); }
    type(0); trig(3, 0, 1, 1); go(b, GPD_READEVENT, ev, 22, 1); r = got(b, 0); res("read, no controller", b, r); r = abortio(b); k = got(b, 2); printf("abort %d ", r); res("", b, k);
    go(b, GPD_READEVENT, ev, 22, 0); r = got(b, 0); res("waiting", b, r); if (!r) { abortio(b); got(b, 2); }
    printf("lengths\n"); type(1); trig(3, 2, 1, 1); clear();
    for (i = 0; i < 70; i += 11) { memset(ev, 0xEE, 88); go(b, GPD_READEVENT, ev, i, 0); r = got(b, 10); res("read", b, r); if (r) { events(b->io_Error ? 0 : b->io_Actual / 22); printf("  after: %02x\n", ((UBYTE *)ev)[b->io_Actual]); } else { abortio(b); got(b, 2); } }
    /* from where are the pictures counted? */
#define W(n) for (i = 0; i < n; i++) WaitTOF()
    for (k = 0; k < 6; k++) {
        WaitTOF(); type(1); trig(0, 0, 0, 0); W(20);
        if (k == 1 || k == 5) trig(0, 0, 0, 0); if (k == 2) clear(); if (k == 3) type(1); if (k == 4) { UBYTE t = 0; go(b, GPD_SETCTYPE, &t, 1, 1); got(b, 0); W(3); t = 1; go(b, GPD_SETCTYPE, &t, 1, 1); got(b, 0); } if (k == 5) type(2);
        W(7); trig(0, 1, 0, 0); go(b, GPD_READEVENT, ev, 22, 0); got(b, 5); printf("count %d: ", k); events(1); clear();
    }
    fflush(stdout); setvbuf(stdout, NULL, _IOFBF, 60000);       /* writing takes a 68000 longer than there is between two parts */
    if (!stick) for (k = 0; k < 14; k++) {
        static const UBYTE t[14][5] = { { 3, 0, 1, 1 }, { 3, 0, 8, 8 }, { 3, 0, 9, 5 }, { 1, 0, 0, 0 }, { 2, 0, 200, 200 }, { 0, 0, 4, 20 }, { 3, 3, 0, 0 }, { 3, 5, 12, 12 }, { 0, 1, 0, 0 }, { 0, 0, 0, 0 }, { 3, 20, 100, 1 }, { 3, 0, 1, 1, 1 }, { 3, 0, 127, 127 }, { 3, 2, 16, 255 } };
        part("mouse", k, 1, t[k][0], t[k][1], t[k][2], t[k][3], t[k][4] ? 1100 : 0);
    }
    else for (k = 0; k < 10; k++) {
        static const UBYTE t[10][6] = { { 3, 3, 0, 1, 1 }, { 3, 1, 0, 1, 1 }, { 3, 3, 9, 1, 1 }, { 3, 0, 0, 1, 1 }, { 3, 3, 0, 0, 1 }, { 3, 3, 0, 2, 2 }, { 2, 3, 0, 1, 1 }, { 2, 3, 12, 0, 0 }, { 2, 0, 0, 5, 5 }, { 3, 3, 0, 1, 1, 1 } };
        part("stick", k, t[k][0], t[k][1], t[k][2], t[k][3], t[k][4], t[k][5] ? 66 : 0);
    }
    type(0); CloseDevice((APTR)a); CloseDevice((APTR)b);
    printf("ended\n"); RemIntServer(INTB_VERTB, &vb); RemIntServer(INTB_VERTB, &vb0); return 0;
}
