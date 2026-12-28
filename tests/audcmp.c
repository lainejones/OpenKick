/* SPDX-License-Identifier: MPL-2.0 */
/* audcmp MODULE|orig FROM TO [live|evil] - random work with audio.device: two owners with keys of their own, every command. All that can be seen is written down in
   memory and printed at the end of each case; tests/audtest.py compares two runs. MODULE takes the place of the ROM's device, which must not be open.
   A cycle lasts 100 ms or 200, a wait 35, 135 or 235, so that nothing happens at the same moment as something else. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <exec/errors.h>
#include <devices/audio.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <hardware/custom.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NR 12
extern volatile struct Custom custom;
static struct R { struct IOAudio io; UBYTE over[60]; /* 3.1's writes past the end of a request now and then */ int busy, nr, owner; } *req[NR];
static struct IOAudio *opener[2]; static int isopen[2]; static WORD key[2];
static struct MsgPort *port, *wport, *tport; static struct timerequest *tr;
static BYTE *wave; static UBYTE maps[8][16]; static int nmaps[8];
static char log_[60000]; static int ll;
static ULONG seed; static int live, evil, shown;
static ULONG R(ULONG n) { seed = seed * 1103515245UL + 12345; return (seed >> 12) % n; }
static void say(const char *f, ...) { va_list v; if (ll > 58000) return; va_start(v, f); ll += vsprintf(log_ + ll, f, v); va_end(v); if (live) { Write(Output(), log_ + shown, ll - shown); shown = ll; } }
static void beginio(APTR io)
{
    register struct IOAudio *a1 __asm("a1") = io; register struct Device *a6 __asm("a6") = ((struct IOAudio *)io)->ioa_Request.io_Device;
    __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory");
}
static LONG abortio(APTR io)
{
    register struct IOAudio *a1 __asm("a1") = io; register struct Device *a6 __asm("a6") = ((struct IOAudio *)io)->ioa_Request.io_Device; register LONG d0 __asm("d0");
    __asm volatile("jsr a6@(-36:W)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory");
    return d0;
}
static void wait(ULONG ms) { tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = ms / 1000; tr->tr_time.tv_micro = ms % 1000 * 1000; DoIO((APTR)tr); }

static void keyname(WORD k) { if (!k) say("0"); else if (k == key[0]) say("K0"); else if (k == key[1]) say("K1"); else say("new"); }
static void collect(void);
static void collect(void)
{
    struct Message *m;
    while ((m = GetMsg(wport))) say(" <started %s>", m->mn_Node.ln_Name);
    while ((m = GetMsg(port))) {
        struct R *r = (struct R *)m; int i;
        for (i = 0; i < NR && req[i] != r; i++) ;
        if (i == NR) { say(" <somebody>"); continue; }
        say(" <r%d err %d unit %lx fl %x type %d>", i, r->io.ioa_Request.io_Error, (ULONG)r->io.ioa_Request.io_Unit, r->io.ioa_Request.io_Flags, m->mn_Node.ln_Type); r->busy = 0;
    }
}
static ULONG stopped;                   /* channels that CMD_STOP was sent to */
/* CMD_WRITEs under way on channel u */
static int writes(ULONG u) { int i, n = 0; for (i = 0; i < NR; i++) if (req[i]->busy && req[i]->io.ioa_Request.io_Command == CMD_WRITE && (ULONG)req[i]->io.ioa_Request.io_Unit == u) n++; return n; }
static WORD newkeys[NR * 2]; static int nnew;
static void state(void) { int i; wait(1); say(" | dma %x", custom.dmaconr & 15); collect(); say("\n");
    /* channels under a key of their own have to go back at the end, too */
    for (i = 0; i < NR; i++) { WORD k = req[i]->io.ioa_AllocKey; if (!req[i]->busy && req[i]->io.ioa_Request.io_Command == ADCMD_ALLOCATE && k && k != key[0] && k != key[1]) { int j; for (j = 0; j < nnew && newkeys[j] != k; j++) ; if (j == nnew && nnew < NR * 2) newkeys[nnew++] = k; } } }
static struct R *fresh(int owner)
{
    int i; for (i = 0; i < NR && req[i]->busy; i++) ;
    if (i == NR) return NULL;
    { struct R *r = req[i]; memset(&r->io, 0, sizeof(r->io)); r->io.ioa_Request.io_Message.mn_ReplyPort = port; r->io.ioa_Request.io_Message.mn_Length = sizeof(r->io); r->owner = owner;
      r->io.ioa_Request.io_Message.mn_Node.ln_Type = NT_MESSAGE; r->io.ioa_WriteMsg.mn_ReplyPort = wport; r->io.ioa_WriteMsg.mn_Node.ln_Name = (char *)&r->nr; r->io.ioa_Request.io_Device = opener[owner]->ioa_Request.io_Device; r->io.ioa_AllocKey = key[owner]; r->io.ioa_Request.io_Error = 77; return r; }
}
static const char *cmdname(UWORD c)
{
    static const char *n[] = { "invalid", "reset", "read", "write", "update", "clear", "stop", "start", "flush", "free", "setprec", "finish", "pervol", "lock", "waitcycle" };
    return c == ADCMD_ALLOCATE ? "allocate" : c < 15 ? n[c] : "unknown";
}
static void go(struct R *r, UWORD cmd, ULONG unit, UBYTE flags)
{
    struct IOAudio *io = &r->io; int i; for (i = 0; req[i] != r; i++) ;
    io->ioa_Request.io_Command = cmd; io->ioa_Request.io_Unit = (APTR)unit; io->ioa_Request.io_Flags = flags;
    say("  %s r%d o%d unit %lx fl %x key ", cmdname(cmd), i, r->owner, unit, flags); keyname(io->ioa_AllocKey);
    if (cmd == CMD_WRITE) say(" cyc %d per %d vol %d", io->ioa_Cycles, io->ioa_Period, io->ioa_Volume);
    r->busy = 1; beginio(io);
    /* a request with IOF_QUICK still set is ours again */
    say(" -> fl %x", io->ioa_Request.io_Flags);
    if (io->ioa_Request.io_Flags & IOF_QUICK) { r->busy = 0; say(" err %d unit %lx", io->ioa_Request.io_Error, (ULONG)io->ioa_Request.io_Unit); }
    if (cmd == CMD_READ && !r->io.ioa_Request.io_Error) { int j; for (j = 0; j < NR && (APTR)&req[j]->io != (APTR)io->ioa_Data; j++) ; say(" data %s%d", io->ioa_Data ? j < NR ? "r" : "?" : "none", io->ioa_Data ? j : 0); }
    state();
}
/* n % 3: 0 everything, 1 mostly playing, 2 mostly owning. Left out, as 3.1's loses requests or hangs then: CMD_START where nothing was stopped, ADCMD_FINISH
   where nothing plays, CMD_FLUSH and CMD_RESET with more than one CMD_WRITE waiting; CMD_WRITE without ADIOF_PERVOL, which plays with a junk period; CMD_RESET with a wrong key (never replied without
   IOF_QUICK, hangs with several channels), AbortIO of a waiting ADCMD_ALLOCATE. */
static const UBYTE kinds[2][26] = { { 4, 5, 5, 6, 6, 7, 7, 7, 8, 9, 10, 10, 11, 12, 14, 16, 16, 16, 16, 16, 16, 22, 22, 22, 22, 22 }, { 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 14, 16, 16, 13, 12, 22, 22, 22, 22 } };
static void one(int n)
{
    int i, ops, o, mode = n % 3; struct R *r; struct Device *dev = NULL; nnew = 0; seed = n * 7919UL + 1; for (i = 0; i < 5; i++) R(2);
    say("--- case %d\n", n); stopped = 0; for (i = 0; i < NR; i++) if (!req[i]->busy) req[i]->io.ioa_Request.io_Command = 0;
    for (o = 0; o < 2; o++) {
        struct IOAudio *io = opener[o]; memset(io, 0, sizeof(*io)); io->ioa_Request.io_Message.mn_ReplyPort = port; io->ioa_Request.io_Message.mn_Node.ln_Pri = (mode == 1 ? 0 : o * 10) + (int)R(3) * 10;
        i = R(8); if (mode == 1) i = o ? 2 : 1; if (mode == 1 && o) i = 7; io->ioa_Data = maps[i]; io->ioa_Length = mode == 1 || R(4) ? nmaps[i] : 0; key[o] = 0;
        i = OpenDevice("audio.device", R(8) ? 0 : 5, (APTR)io, R(8) ? 0 : 3); isopen[o] = !i; key[o] = i ? 0 : io->ioa_AllocKey;
        say("  open o%d pri %d %s%x -> %d err %d unit %lx key %s dev %s", o, io->ioa_Request.io_Message.mn_Node.ln_Pri, io->ioa_Length ? "maps " : "no maps ", io->ioa_Data[0], i, io->ioa_Request.io_Error, (ULONG)io->ioa_Request.io_Unit, io->ioa_AllocKey ? "given" : "0", io->ioa_Request.io_Device == (APTR)-1 ? "-1" : io->ioa_Request.io_Device ? "ok" : "0");
        if (o && isopen[0] && isopen[1] && key[0] == key[1]) say(" SAME KEY"); state();
    }
    if (!isopen[0] || !isopen[1]) goto end;
    dev = opener[0]->ioa_Request.io_Device;
    for (ops = 0; ops < 14; ops++) {
        UBYTE fl = R(3) ? IOF_QUICK : 0; ULONG u = R(3) ? 1 << R(4) : R(16), mine; int k = R(26); if (mode) k = kinds[mode - 1][k];
        if (k > 21) { ULONG ms = 35 + 100 * R(3); wait(ms); say("  %ld ms", ms); state(); continue; }
        o = mode == 1 ? !R(10) : R(2); mine = (ULONG)opener[o]->ioa_Request.io_Unit; if (R(3) && mine) { u = mine; if (R(2)) while (u & (u - 1)) u &= u - 1; }
        if (!(r = fresh(o))) continue;
        if (!R(12)) r->io.ioa_AllocKey = R(2) ? key[!o] : 0;
        switch (k) {
        case 0: case 1: i = R(8); r->io.ioa_Data = maps[i]; r->io.ioa_Length = R(12) ? nmaps[i] : 0; r->io.ioa_Request.io_Message.mn_Node.ln_Pri = (int)R(6) * 10; say("  [maps %d: %x %x pri %d]", nmaps[i], maps[i][0], maps[i][1], r->io.ioa_Request.io_Message.mn_Node.ln_Pri);
            go(r, ADCMD_ALLOCATE, u, fl | (R(3) ? ADIOF_NOWAIT : 0)); if (!r->busy && !r->io.ioa_Request.io_Error) opener[o]->ioa_Request.io_Unit = (APTR)((ULONG)opener[o]->ioa_Request.io_Unit | (ULONG)r->io.ioa_Request.io_Unit); break;
        case 2: go(r, ADCMD_FREE, u, fl); break;
        case 3: r->io.ioa_Request.io_Message.mn_Node.ln_Pri = (int)R(6) * 10; say("  [pri %d]", r->io.ioa_Request.io_Message.mn_Node.ln_Pri); go(r, ADCMD_SETPREC, u, fl); break;
        case 4: if (!u && !evil) continue; go(r, ADCMD_LOCK, u, fl & (R(3) ? 0 : 1)); break;
        case 5: go(r, ADCMD_WAITCYCLE, u, fl); break;
        case 6: go(r, CMD_STOP, u, fl); stopped |= u; break;
        case 7: if (!evil && !(u &= stopped)) continue; stopped &= ~u; go(r, CMD_START, u, fl); break;
        case 8: while (!evil && (u & (u - 1))) u &= u - 1; if (!evil && writes(u) > 1) continue; go(r, CMD_FLUSH, u, fl); break;
        case 9: while (!evil && (u & (u - 1))) u &= u - 1; if (!evil && writes(u) > 1) continue; stopped &= ~u; go(r, CMD_RESET, u, evil ? fl : 1); break;
        case 10: while (!evil && (u & (u - 1))) u &= u - 1; if (!evil && !writes(u)) continue; go(r, ADCMD_FINISH, u, fl | (R(2) ? ADIOF_SYNCCYCLE : 0)); break;
        case 11: r->io.ioa_Period = 177 << R(2); r->io.ioa_Volume = R(3); say("  [per %d]", r->io.ioa_Period); go(r, ADCMD_PERVOL, u, fl | (R(2) ? ADIOF_SYNCCYCLE : 0)); break;
        case 12: go(r, CMD_READ, u, fl); break;
        case 13: { /* 3.1's crashes with numbers it does not know: those only with "evil" */ static const UWORD x[] = { CMD_CLEAR, CMD_UPDATE, CMD_INVALID, 15, 31, 33, 100, 0xFFFF, 1000 }; go(r, x[R(evil ? 9 : 2)], u, fl); break; }
        case 14: case 15: { int j = R(NR); if (!req[j]->busy) for (j = 0; j < NR && !req[j]->busy; j++) ; if (j < NR && (evil || req[j]->io.ioa_Request.io_Command != ADCMD_ALLOCATE)) { i = abortio((APTR)&req[j]->io); say("  abort r%d %s", j, cmdname(req[j]->io.ioa_Request.io_Command)); say(" = %d", i); state(); } break; }
        default: r->io.ioa_Data = (UBYTE *)wave; r->io.ioa_Length = 2000; r->io.ioa_Period = 177; r->io.ioa_Volume = 1; r->io.ioa_Cycles = R(6) ? 1 + R(3) : 0;
            go(r, CMD_WRITE, u, fl | (R(5) || !evil ? ADIOF_PERVOL : 0) | (R(3) ? 0 : ADIOF_WRITEMESSAGE)); break;
        }
    }
end:
    wait(35); say("  end"); state();
    for (o = 0; o < 2; o++) if (isopen[o]) {
        struct IOAudio *io = opener[o]; for (i = 0; i < NR; i++) if (req[i]->busy && req[i]->owner == o && (evil || req[i]->io.ioa_Request.io_Command != ADCMD_ALLOCATE)) { int e = abortio((APTR)&req[i]->io); say("  last abort r%d %s = %d", i, cmdname(req[i]->io.ioa_Request.io_Command), e); state(); }
        for (i = 0; i < NR; i++) if (req[i]->busy && req[i]->io.ioa_Request.io_Command != ADCMD_ALLOCATE) say("  still busy r%d owner %d cmd %d\n", i, req[i]->owner, req[i]->io.ioa_Request.io_Command);
        io->ioa_AllocKey = key[o]; io->ioa_Request.io_Unit = (APTR)15; CloseDevice((APTR)io); say("  close o%d unit %lx dev %s", o, (ULONG)io->ioa_Request.io_Unit, io->ioa_Request.io_Device == (APTR)-1 ? "-1" : "other"); state();
    }
    /* what waited for channels has got them now, one after the other: give them back */
    if (dev) for (o = 0; o < NR; o++) for (i = 0; i < NR; i++) {
        struct IOAudio *io = &req[i]->io;
        if (!req[i]->busy && io->ioa_Request.io_Command == ADCMD_ALLOCATE && !io->ioa_Request.io_Error && io->ioa_Request.io_Unit) {
            io->ioa_Request.io_Command = ADCMD_FREE; io->ioa_Request.io_Flags = IOF_QUICK; beginio(io); say("  last free r%d err %d", i, io->ioa_Request.io_Error); state(); }
    }
    if (dev) for (i = 0; i < nnew; i++) { struct R *q = fresh(0); if (!q) break; q->io.ioa_Request.io_Device = dev; q->io.ioa_AllocKey = newkeys[i]; q->io.ioa_Request.io_Unit = (APTR)15; q->io.ioa_Request.io_Command = ADCMD_FREE; q->io.ioa_Request.io_Flags = IOF_QUICK; beginio(&q->io); say("  last free, own key"); state(); }
    nnew = 0;
    wait(35); say("  over"); state();
    for (i = 0; i < NR; i++) if (req[i]->busy) { say("  r%d NEVER CAME BACK\n", i); req[i] = AllocMem(sizeof(struct R), MEMF_PUBLIC | MEMF_CLEAR); req[i]->nr = 0x72000000 + ((i / 10 + '0') << 16) + ((i % 10 + '0') << 8); }
}

int main(int argc, char **argv)
{
    int i, n, from = argc > 2 ? atoi(argv[2]) : 0, to = argc > 3 ? atoi(argv[3]) : 10; struct Device *old, *d; ULONG mem; live = argc > 4; evil = live && !strcmp(argv[4], "evil");
    setvbuf(stdout, NULL, _IOFBF, 8192);
    port = CreateMsgPort(); wport = CreateMsgPort(); tport = CreateMsgPort(); tr = (APTR)CreateIORequest(tport, sizeof(*tr)); if (OpenDevice("timer.device", UNIT_MICROHZ, (APTR)tr, 0)) return 20;
    wave = AllocMem(2000, MEMF_CHIP | MEMF_CLEAR); for (i = 0; i < 2000; i++) wave[i] = i & 16 ? 20 : -20;
    for (i = 0; i < NR; i++) { req[i] = AllocMem(sizeof(struct R), MEMF_PUBLIC | MEMF_CLEAR); req[i]->nr = 0x72000000 + ((i / 10 + '0') << 16) + ((i % 10 + '0') << 8); }
    for (i = 0; i < 2; i++) opener[i] = AllocMem(sizeof(struct IOAudio), MEMF_PUBLIC | MEMF_CLEAR);
    { static const UBYTE m[8][5] = { { 4, 1, 2, 4, 8 }, { 4, 3, 5, 10, 12 }, { 1, 15 }, { 2, 1, 8 }, { 1, 3 }, { 1, 2 }, { 3, 12, 3, 7 }, { 2, 0, 5 } }; for (i = 0; i < 8; i++) { nmaps[i] = m[i][0]; memcpy(maps[i], m[i] + 1, 4); } }
    if (argc > 1 && strcmp(argv[1], "orig")) {
        BPTR seg = LoadSeg(argv[1]); UWORD *p; ULONG k;
        if (!seg) { printf("cannot load %s\nended\n", argv[1]); return 20; }
        p = (UWORD *)((ULONG *)BADDR(seg) + 1); for (k = 0; k < 4000 && !(p[0] == 0x4AFC && *(APTR *)(p + 1) == p); k++) p++;
        Forbid(); old = (APTR)FindName(&SysBase->DeviceList, "audio.device"); if (old && old->dd_Library.lib_OpenCnt) { Permit(); printf("audio.device is in use\nended\n"); return 20; } if (old) Remove((APTR)old); Permit();
        InitResident((struct Resident *)p, 0);
    }
    /* the ROM's is started by the first OpenDevice only */
    memset(opener[0], 0, sizeof(struct IOAudio)); opener[0]->ioa_Request.io_Message.mn_ReplyPort = port; if (!OpenDevice("audio.device", 0, (APTR)opener[0], 0)) CloseDevice((APTR)opener[0]);
    Forbid(); d = (APTR)FindName(&SysBase->DeviceList, "audio.device"); Permit();
    if (!d) { printf("no audio.device\nended\n"); return 20; }
    printf("%s", (char *)d->dd_Library.lib_IdString); printf("neg %d pos %d flags %x rev %d.%d\n", d->dd_Library.lib_NegSize, d->dd_Library.lib_PosSize, d->dd_Library.lib_Flags, d->dd_Library.lib_Version, d->dd_Library.lib_Revision); fflush(stdout);
    for (n = from; n < to; n++) {
        ll = shown = 0; log_[0] = 0; Forbid(); mem = AvailMem(MEMF_ANY); Permit();
        one(n); if (!live) fwrite(log_, 1, ll, stdout);
        Forbid(); mem -= AvailMem(MEMF_ANY); Permit(); if (mem) printf("memory %ld\n", mem); fflush(stdout);
    }
    printf("open count %d\nended\n", d->dd_Library.lib_OpenCnt);
    fflush(stdout); wait(500);
    return 0;
}
