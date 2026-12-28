/* SPDX-License-Identifier: MPL-2.0 */
/* audreal MODULE|orig [VOLUME] - audio.device against the clock, about 5 seconds: writes that follow each other without a gap, and a new write at once after an
   abort (Paula has to come to rest in between, or she goes on with the old wave). For real machines too: MODULE takes the place of a device nobody has open. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <devices/audio.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <graphics/gfxbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Device *TimerBase;
static struct IOAudio *o, *io[2]; static struct MsgPort *port; static struct timerequest *tr;
static void beginio(struct IOAudio *i)
{
    register struct IOAudio *a1 __asm("a1") = i; register struct Device *a6 __asm("a6") = i->ioa_Request.io_Device;
    __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory");
}
static ULONG now(void) { struct EClockVal e; static ULONG f; f = ReadEClock(&e); return (ULONG)((((unsigned long long)e.ev_hi << 32 | e.ev_lo) * 1000000ULL) / f); }
static void wr(struct IOAudio *i, UBYTE *w, ULONG len, UWORD per, UWORD vol, UWORD cyc, int ch)
{
    *i = *o; i->ioa_Request.io_Command = CMD_WRITE; i->ioa_Request.io_Flags = ADIOF_PERVOL; i->ioa_Request.io_Unit = (APTR)(1 << ch); i->ioa_Request.io_Message.mn_ReplyPort = port;
    i->ioa_Data = w; i->ioa_Length = len; i->ioa_Period = per; i->ioa_Volume = vol; i->ioa_Cycles = cyc; beginio(i);
}
/* waits for one reply, at most 2 seconds */
static struct IOAudio *reply(void)
{
    struct IOAudio *m; int n;
    for (n = 0; !(m = (APTR)GetMsg(port)) && n < 2000; n++) { tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 0; tr->tr_time.tv_micro = 1000; DoIO((APTR)tr); }
    if (!m) printf("  no reply!\n");
    return m;
}
int main(int argc, char **argv)
{
    static UBYTE all[] = { 15 }; UBYTE *w; ULONG t, want, clk; int i, k, ch, bad = 0, vol = argc > 2 ? atoi(argv[2]) : 2; struct Device *old; struct GfxBase *g;
    setvbuf(stdout, NULL, _IOLBF, 1024);
    port = CreateMsgPort(); tr = (APTR)CreateIORequest(CreateMsgPort(), sizeof(*tr)); if (OpenDevice("timer.device", UNIT_MICROHZ, (APTR)tr, 0)) return 20; TimerBase = tr->tr_node.io_Device;
    g = (APTR)OpenLibrary("graphics.library", 0); clk = g->DisplayFlags & PAL ? 3546895 : 3579545;
    for (i = 0; i < 2; i++) io[i] = (APTR)CreateIORequest(port, sizeof(struct IOAudio)); o = (APTR)CreateIORequest(port, sizeof(struct IOAudio));
    w = AllocMem(20000, MEMF_CHIP); for (i = 0; i < 20000; i++) w[i] = i & 32 ? 40 : -40;
    if (argc > 1 && strcmp(argv[1], "orig")) {
        BPTR seg = LoadSeg(argv[1]); UWORD *p; ULONG n;
        if (!seg) { printf("cannot load %s\nended\n", argv[1]); return 20; }
        p = (UWORD *)((ULONG *)BADDR(seg) + 1); for (n = 0; n < 4000 && !(p[0] == 0x4AFC && *(APTR *)(p + 1) == p); n++) p++;
        Forbid(); old = (APTR)FindName(&SysBase->DeviceList, "audio.device"); if (old && old->dd_Library.lib_OpenCnt) { Permit(); printf("audio.device is in use\nended\n"); return 20; } if (old) Remove((APTR)old); Permit();
        CacheClearU(); InitResident((struct Resident *)p, 0);
    }
    o->ioa_Request.io_Message.mn_Node.ln_Pri = 100; o->ioa_Data = all; o->ioa_Length = 1;
    if (OpenDevice("audio.device", 0, (APTR)o, 0)) { printf("does not open: %d\nended\n", o->ioa_Request.io_Error); return 20; }
    printf("%s", (char *)o->ioa_Request.io_Device->dd_Library.lib_IdString); printf("clock %ld\n", clk);
    /* 1: two requests in turn, like every player with two buffers */
    for (ch = 0; ch < 4; ch += 3) for (k = 0; k < 3; k++) {
        static const ULONG lens[] = { 1000, 400, 4000 }; ULONG len = lens[k]; UWORD per = k == 2 ? 124 : 300; int n = k == 2 ? 6 : 12;
        want = (ULONG)((unsigned long long)n * len * per * 1000000 / clk);
        t = now(); wr(io[0], w, len, per, vol, 1, ch); wr(io[1], w + 1000, len, per, vol, 1, ch);
        for (i = 2; i < n + 2; i++) { struct IOAudio *m = reply(); if (!m) break; if (i < n) wr(m, w + (i & 7) * 500, len, per, vol, 1, ch); }
        t = now() - t; i = (LONG)(t - want); printf("chain ch %d len %ld per %d: %ld us, should be %ld (%+d)%s\n", ch, len, per, t, want, i, i < -300 || i > 3000 ? "  WRONG" : ""); if (i < -300 || i > 3000) bad++;
    }
    /* 2: abort an endless one and play a short one at once; it has to last as long as it should */
    for (k = 0; k < 6; k++) {
        static const UWORD pers[] = { 124, 300, 1000, 3000, 400, 8000 }; ULONG len = 2000; UWORD per = 200;
        wr(io[0], w, 20000, pers[k], vol, 0, 1);
        tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 0; tr->tr_time.tv_micro = 30000 + k * 777; DoIO((APTR)tr);
        AbortIO((APTR)io[0]); if (k != 4 && !reply()) { bad++; break; }
        t = now(); wr(io[1], w, len, per, vol, 1, 1); if (!reply()) { bad++; break; } if (k == 4 && !reply()) { bad++; break; }
        t = now() - t; want = (ULONG)((unsigned long long)len * per * 1000000 / clk); i = (LONG)(t - want);
        printf("after an abort at per %d: %ld us, should be %ld (%+d)%s\n", pers[k], t, want, i, i < -300 || i > 5000 ? "  WRONG" : ""); if (i < -300 || i > 5000) bad++;
    }
    CloseDevice((APTR)o);
    printf("%d wrong\nended\n", bad);
    return 0;
}
