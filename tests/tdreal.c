/* SPDX-License-Identifier: MPL-2.0 */
/* tdreal [UNIT] [FIRST LAST] [WRITE] - a real floppy drive: what kind of disk it sees, then tracks read with times and errors and a look at the raw data.
 * SCAN reads whole tracks, one line for each that is slow or bad. WRITESCAN writes a pattern to them first. WRITE overwrites those tracks with a pattern first (TD_FORMAT) and compares. Reads only without it */
#include <exec/exec.h>
#include <devices/trackdisk.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <resources/disk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Device *TimerBase; static ULONG fr;
static ULONG now(void) { struct EClockVal v; fr = ReadEClock(&v); return v.ev_lo; }
static ULONG ms(ULONG t) { return (now() - t) / (fr / 1000); }
static struct IOExtTD *io;
static int run(UWORD c, APTR d, ULONG len, ULONG off) { io->iotd_Req.io_Command = c; io->iotd_Req.io_Data = d; io->iotd_Req.io_Length = len; io->iotd_Req.io_Offset = off; io->iotd_Req.io_Flags = 0; return DoIO((APTR)io); }
static void begin(struct IOExtTD *i) { register APTR a1 __asm("a1") = i; register APTR a6 __asm("a6") = i->iotd_Req.io_Device; __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory"); }
/* SPY: every request the device gets while the reads go on, and from whom */
static struct { ULONG t; UWORD cmd; UBYTE fl, unit; ULONG off, len, buf; struct Task *who; } lg[3000]; static volatile int nlg; APTR oldbegin;
void spied(void) __asm("_spied");
__asm("_spied: movem.l d0-d1/a0-a1/a6,-(sp)\n move.l a1,-(sp)\n jsr _note\n addq.l #4,sp\n movem.l (sp)+,d0-d1/a0-a1/a6\n move.l _oldbegin,-(sp)\n rts\n");
void note(struct IOExtTD *i) { int k; Disable(); k = nlg; if (k < 3000) nlg = k + 1; Enable(); if (k < 3000) { lg[k].t = now(); lg[k].cmd = i->iotd_Req.io_Command; lg[k].fl = i->iotd_Req.io_Flags; lg[k].off = i->iotd_Req.io_Offset; lg[k].len = i->iotd_Req.io_Length; lg[k].buf = (ULONG)i->iotd_Req.io_Data; lg[k].who = FindTask(0); } }
int main(int c, char **v)
{
    struct MsgPort *p = CreateMsgPort(); static struct timerequest tr; static struct DriveGeometry g; int unit = c > 1 ? atoi(v[1]) : 0, a = c > 2 ? atoi(v[2]) : 0, z = c > 3 ? atoi(v[3]) : 3, wr = c > 4 && !strcmp(v[4], "WRITE"), t, i, e; ULONG n;
    UBYTE *chip = AllocMem(65536, MEMF_CHIP), *want = AllocMem(12288, MEMF_ANY);
    setvbuf(stdout, 0, _IONBF, 0);
    OpenDevice("timer.device", UNIT_ECLOCK, (APTR)&tr, 0); TimerBase = tr.tr_node.io_Device; io = (APTR)CreateIORequest(p, sizeof(*io));
    if ((e = OpenDevice("trackdisk.device", unit, (APTR)io, 1))) { printf("open: error %d\n", e); return 20; }
    printf("%s\n", (char *)io->iotd_Req.io_Device->dd_Library.lib_IdString);
    e = run(TD_GETDRIVETYPE, 0, 0, 0); printf("drive type %ld (1 = 3.5 DD, 2 = 5.25, 3 = HD)\n", io->iotd_Req.io_Actual);
    e = run(TD_CHANGESTATE, 0, 0, 0); printf("disk %s, ", io->iotd_Req.io_Actual ? "none" : "in"); run(TD_CHANGENUM, 0, 0, 0); printf("count %ld, ", io->iotd_Req.io_Actual);
    e = run(TD_PROTSTATUS, 0, 0, 0); printf("protected: error %d answer %ld\n", e, io->iotd_Req.io_Actual);
    e = run(TD_GETGEOMETRY, &g, sizeof(g), 0); printf("geometry: error %d, %ld sectors, %ld cylinders, %ld heads, %ld a track\n", e, g.dg_TotalSectors, g.dg_Cylinders, g.dg_Heads, g.dg_TrackSectors);
    n = g.dg_TrackSectors * 512;
    if (c > 5 && (!strcmp(v[4], "IMAGE") || !strcmp(v[4], "COMPARE"))) {
        ULONG len = (z - a + 1) * n, s; UBYTE *f = AllocMem(len, MEMF_ANY), *b = AllocMem(12288, MEMF_ANY); BPTR h = Open(v[5], MODE_OLDFILE); LONG got = h && f ? Read(h, f, len) : -1; int bad = 0; char d[8];
        if (h) Close(h);
        sprintf(d, "DF%d:", unit);
        if (got != len) printf("the image has %ld bytes, %ld wanted\n", got, len);
        else {
            Inhibit(d, DOSTRUE); s = now();
            if (*v[4] == 'I') { for (t = a; t <= z; t++) if ((e = run(TD_FORMAT, f + (t - a) * n, n, t * n))) { printf("track %d: write error %d\n", t, e); bad++; } if ((e = run(CMD_UPDATE, 0, 0, 0))) { printf("update: error %d\n", e); bad++; } printf("written: %d errors, %ld ms\n", bad, ms(s)); }
            run(CMD_CLEAR, 0, 0, 0); s = now(); bad = 0;
            for (t = a; t <= z; t++) { ULONG r = now(); e = run(CMD_READ, b, n, t * n); r = ms(r); i = !e && memcmp(b, f + (t - a) * n, n); if (e || i) bad++; if (e || i || r > 1200) printf("track %d: read %d (%ld ms)%s\n", t, e, r, i ? " DIFFERENT" : ""); }
            printf("compared: %d of %d tracks wrong, %ld ms\n", bad, z - a + 1, ms(s)); run(TD_MOTOR, 0, 0, 0); Inhibit(d, DOSFALSE);
        }
        a = 1; z = 0;
    }
    if (c > 4 && !strcmp(v[4], "LISTEN")) {                     /* what everybody asks for in LAST seconds */
        ULONG s = now(); int k; Forbid(); oldbegin = (APTR)SetFunction((struct Library *)io->iotd_Req.io_Device, -30, (APTR)spied); CacheClearU(); Permit();
        Delay(50 * z); Forbid(); SetFunction((struct Library *)io->iotd_Req.io_Device, -30, oldbegin); CacheClearU(); Permit(); Delay(20);
        for (k = 0; k < nlg; k++) printf("%ld %d %02x %ld %ld %lx %s\n", (lg[k].t - s) / (fr / 1000), lg[k].cmd, lg[k].fl, lg[k].off / 512, lg[k].len, lg[k].buf, lg[k].who->tc_Node.ln_Name);
        a = 1; z = 0;
    }
    if (c > 4 && !strcmp(v[4], "MOTOR")) {                      /* how long until the drive says it is ready, and until sectors come? */
        int k; volatile UBYTE *pra = (UBYTE *)0xbfe001; UBYTE *b = AllocMem(12288, MEMF_ANY);
        struct IOExtTD more[4]; int j;
        for (k = 0; k < 6; k++) {                               /* the ready line only shows while the drive is selected: five reads in a row */
            ULONG s, r = 0, f = 0; run(TD_MOTOR, 0, 0, 0); run(CMD_CLEAR, 0, 0, 0); Delay(100); s = now();
            io->iotd_Req.io_Command = CMD_READ; io->iotd_Req.io_Data = b; io->iotd_Req.io_Length = n; io->iotd_Req.io_Offset = a * n; io->iotd_Req.io_Flags = 0; for (j = 0; j < 4; j++) { more[j] = *io; more[j].iotd_Req.io_Offset += (j + 1) * n; }
            begin(io); for (j = 0; j < 4; j++) begin(more + j);
            while (!CheckIO((APTR)(more + 3))) { if (!f && CheckIO((APTR)io)) f = ms(s); if (!r && !(*pra & 0x20)) r = ms(s); }
            e = WaitIO((APTR)io); for (j = 0; j < 4; j++) e |= WaitIO((APTR)(more + j));
            printf("motor off for 2 s, five tracks: ready after %ld ms, first track after %ld ms, all after %ld, errors %d\n", r, f, ms(s), e);
        }
        a = 1; z = 0;
    }
    if (c > 4 && !strcmp(v[4], "SPY")) {
        ULONG s = now(); int k; UBYTE *b = AllocMem(12288, MEMF_ANY); Forbid(); oldbegin = (APTR)SetFunction((struct Library *)io->iotd_Req.io_Device, -30, (APTR)spied); CacheClearU(); Permit();
        for (t = a; t <= z; t++) { ULONG r = now(); e = run(CMD_READ, b, n, t * n); r = ms(r); k = nlg; if (k < 3000) { lg[k].t = now(); lg[k].cmd = 999; lg[k].off = r; lg[k].len = e; nlg = k + 1; } }
        Delay(200); Forbid(); SetFunction((struct Library *)io->iotd_Req.io_Device, -30, oldbegin); CacheClearU(); Permit(); Delay(20);
        for (k = 0; k < nlg; k++) if (lg[k].cmd == 999) printf("      read done, %ld ms, error %ld\n", lg[k].off, lg[k].len); else printf("%6ld cmd %d flags %02x offset %ld length %ld  %s\n", (lg[k].t - s) / (fr / 1000), lg[k].cmd, lg[k].fl, lg[k].off, lg[k].len, lg[k].who->tc_Node.ln_Name);
        a = 1; z = 0;
    }
    if (c > 4 && !strcmp(v[4], "WHEN")) {                       /* when does the data of a raw read come, with and without word sync? */
        int k; volatile UWORD *w = (UWORD *)chip; volatile UBYTE *pra = (UBYTE *)0xbfe001; volatile UWORD *byt = (UWORD *)0xdff01a;
        for (k = 0; k < 12; k++) {
            ULONG s, d = 0, f = 0, q = 0, l = 0, m = 0, u = 0; UWORD b; for (i = 0; i < 15000; i++) w[i] = 0x1234;
            io->iotd_Req.io_Command = TD_RAWREAD; io->iotd_Req.io_Data = chip; io->iotd_Req.io_Length = 30000; io->iotd_Req.io_Offset = a; io->iotd_Req.io_Flags = k & 1 ? IOTDF_WORDSYNC : 0; s = now(); begin(io);
            while (!CheckIO((APTR)io)) { b = *byt; if (!d && b & 0x4000) d = ms(s) + 1; if (!u && !(*pra & 0x20)) u = ms(s) + 1; if (!m && b & 0x1000) m = ms(s) + 1; if (!f && (w[2] != 0x1234 || w[3] != 0x1234)) f = ms(s) + 1; if (!q && w[7000] != 0x1234) q = ms(s) + 1; if (!l && w[14998] != 0x1234) l = ms(s) + 1; }
            e = WaitIO((APTR)io); printf("track %d, %s sync: ready %ld, DMA on %ld, sync seen %ld, data starts %ld, middle %ld, end %ld, answer %ld ms, error %d\n", a, k & 1 ? "with" : "no", u, d, m, f, q, l, ms(s), e);
        }
        a = 1; z = 0;
    }
    if (c > 4 && !strcmp(v[4], "LOOK")) {                       /* what is on these tracks? The first bytes of three sectors */
        static const int at[] = { 0, 1, 11 }; int k;
        for (t = a; t <= z; t++) for (i = 0; i < 3; i++) { e = run(CMD_READ, chip, 512, t * n + at[i] * 512); printf("%d/%d error %d:", t, at[i], e); if (!e) for (k = 0; k < 24; k++) printf(k & 3 ? "%02x" : " %02x", chip[k]); printf("  "); if (!e) for (k = 0; k < 24; k++) putchar(chip[k] > 31 && chip[k] < 127 ? chip[k] : '.'); printf("\n"); }
        a = 1; z = 0;
    }
    if (c > 4 && !strcmp(v[4], "TRIES")) {                      /* how many turns does a read need, and what is in one? */
        struct TDU_PublicUnit *u = (APTR)io->iotd_Req.io_Unit; UBYTE keep = u->tdu_RetryCnt; UBYTE *b = AllocMem(12288, MEMF_ANY); int r, k;
        for (t = a; t <= z; t++) {
            for (r = 0; r < 3; r++) for (k = 0; k < 2; k++) { ULONG s; u->tdu_RetryCnt = r; run(CMD_CLEAR, 0, 0, 0); s = now(); e = run(CMD_READ, b, n, t * n); printf("track %d, %d retries: error %d, %ld of %ld bytes, %ld ms\n", t, r, e, io->iotd_Req.io_Actual, n, ms(s)); }
            u->tdu_RetryCnt = keep;
            for (k = 0; k < 3; k++) {
                ULONG s = now(); UWORD *w = (UWORD *)chip, *q; memset(chip, 0, 32000); io->iotd_Req.io_Command = TD_RAWREAD; io->iotd_Req.io_Data = chip; io->iotd_Req.io_Length = 30000; io->iotd_Req.io_Offset = t; io->iotd_Req.io_Flags = IOTDF_WORDSYNC; begin(io); e = WaitIO((APTR)io);   /* DoIO would lose the flag */
                printf(" raw, word sync: error %d, %ld ms, first words %04x %04x %04x;", e, ms(s), w[0], w[1], w[2]);
                for (q = w; q < w + 14400; q++) if (*q == 0x4489 && q[1] != 0x4489) { ULONG *l = (ULONG *)(q + 1), h = (l[0] & 0x55555555) << 1 | (l[1] & 0x55555555), x = 0, y = 0; for (i = 0; i < 10; i++) x ^= l[i]; for (i = 0; i < 256; i++) y ^= l[14 + i];
                    printf(" %ld@%ld%s%s", h >> 8 & 255, (LONG)(q - w) * 2, (x & 0x55555555) == ((l[10] & 0x55555555) << 1 | (l[11] & 0x55555555)) ? "" : "h", (y & 0x55555555) == ((l[12] & 0x55555555) << 1 | (l[13] & 0x55555555)) ? "" : "d"); }
                printf("\n");
            }
        }
        a = 1; z = 0;
    }
    if (c > 4 && strstr(v[4], "SCAN")) {
        int bad = 0; ULONG all = now(), most = 0, s, w; UBYTE *b = AllocMem(12288, MEMF_ANY); wr = *v[4] == 'W';
        for (t = a; t <= z && !(SetSignal(0, 0) & SIGBREAKF_CTRL_C); t++) {
            int e1 = 0; w = 0; if (wr) { s = now(); for (i = 0; i < n / 4; i++) ((ULONG *)want)[i] = (i + t * 7) * 0x10204081; e1 = run(TD_FORMAT, want, n, t * n); if (!e1) e1 = run(CMD_UPDATE, 0, 0, 0); run(CMD_CLEAR, 0, 0, 0); w = ms(s); }
            s = now(); e = run(CMD_READ, b, n, t * n); s = ms(s); if (s > most) most = s;
            i = wr && !e && memcmp(b, want, n); if (e || e1 || i) bad++;
            if (e || e1 || i || s > 1200) printf("track %d: write %d (%ld ms) read %d (%ld ms)%s\n", t, e1, w, e, s, i ? " DIFFERENT" : "");
        }
        printf("tracks %d to %d: %d bad, %ld ms, slowest read %ld ms\n", a, t - 1, bad, ms(all), most); a = 1; z = 0;
    }
    for (t = a; t <= z; t++) {
        ULONG s = now(); if (wr) { for (i = 0; i < n / 4; i++) ((ULONG *)want)[i] = (i + t * 7) * 0x10204081; CopyMem(want, chip, n); e = run(TD_FORMAT, chip, n, t * n); printf("track %d: written, error %d, %ld ms\n", t, e, ms(s)); run(CMD_UPDATE, 0, 0, 0); run(CMD_CLEAR, 0, 0, 0); }
        printf("track %d:", t);
        for (i = 0; i < g.dg_TrackSectors; i++) { s = now(); memset(chip, 0, 512); e = run(CMD_READ, chip, 512, t * n + i * 512); if (e) printf(" %d(%ld ms)", e, ms(s)); else printf(wr && memcmp(chip, want + i * 512, 512) ? " DIFF" : i ? " ok" : " ok(%ld ms)", ms(s)); if (e == 29) break; if (e && i > 2) { printf(" ..."); break; } }
        printf("\n");
        {   ULONG len = 30000, k, sync = 0, last = 0, hist[8]; UWORD *w = (UWORD *)chip; memset(chip, 0, len); memset(hist, 0, sizeof(hist)); s = now(); e = run(TD_RAWREAD, chip, len, t);
            printf(" raw: error %d, %ld ms;", e, ms(s)); { ULONG run0 = 0; for (k = 0; k < len * 8; k++) { if (chip[k >> 3] & 0x80 >> (k & 7)) { hist[run0 > 7 ? 7 : run0]++; run0 = 0; } else run0++; } }
            printf(" zeros between ones:"); for (i = 0; i < 8; i++) printf(" %ld", hist[i]);
            { ULONG sh = 0; for (k = 0; k < len * 8; k++) { sh = sh << 1 | (chip[k >> 3] >> (7 - (k & 7)) & 1); if (sh == 0x44894489) { if (sync < 26) printf("%s%ld", sync ? " " : "; syncs at ", k / 8 - last); last = k / 8; sync++; } } }
            printf("; %ld syncs, starts %04x %04x\n", sync, w[0], w[1]);
        }
        if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) break;
    }
    run(TD_MOTOR, 0, 0, 0); CloseDevice((APTR)io); return 0;
}
