/* SPDX-License-Identifier: MPL-2.0 */
/* rdcmp SCENE: ramdrive.device: what every command answers, what stays after a reset, for tests/rdtest.py. RAD: (unit 0, 10 cylinders) and RAE: (unit 1) are mounted by the script */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <devices/trackdisk.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <libraries/expansionbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/expansion.h>
#include <stdio.h>
#include <string.h>
#define EB (*(struct ExecBase **)4)
#define RAMDRIVE "ramdrive.device"
static struct MsgPort *port; static struct IOExtTD *io; static UBYTE *b1, *b2;
static void line(void) { fflush(stdout); }
static int run(UWORD c, APTR d, ULONG len, ULONG off, UBYTE fl)
{
    int i; register APTR a1 __asm("a1") = io; register APTR a6 __asm("a6") = io->iotd_Req.io_Device; io->iotd_Req.io_Command = c; io->iotd_Req.io_Data = d; io->iotd_Req.io_Length = len; io->iotd_Req.io_Offset = off; io->iotd_Req.io_Actual = 12345; io->iotd_Req.io_Error = 77; io->iotd_Req.io_Flags = fl; io->iotd_Count = 0; io->iotd_SecLabel = 0;
    __asm volatile("jsr -30(a6)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory");
    if (!(fl & IOF_QUICK) || !(io->iotd_Req.io_Flags & IOF_QUICK)) { for (i = 0; i < 100 && !CheckIO((APTR)io); i++) Delay(1); if (i == 100) { printf(" NO ANSWER"); return 0; } WaitIO((APTR)io); }
    printf(" error %d actual %ld flags %x", io->iotd_Req.io_Error, io->iotd_Req.io_Actual, io->iotd_Req.io_Flags); return 1;
}
static int open(ULONG u, ULONG fl) { BYTE r = OpenDevice(RAMDRIVE, u, (APTR)io, fl); printf("open %ld: %d io_Error %d device %d unit %d", u, r, io->iotd_Req.io_Error, io->iotd_Req.io_Device != 0 && io->iotd_Req.io_Device != (APTR)-1, io->iotd_Req.io_Unit != 0); if (!r) printf(" count %d", io->iotd_Req.io_Device->dd_Library.lib_OpenCnt); printf("\n"); line(); return !r; }
static ULONG vec(LONG off) { register ULONG r __asm("d0") = 0; register APTR a6 __asm("a6") = io->iotd_Req.io_Device; if (off == -42) __asm volatile("jsr -42(a6)" : "+r"(r) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); else __asm volatile("jsr -48(a6)" : "+r"(r) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return r; }
static LONG stopio(void) { register LONG r __asm("d0"); register APTR a1 __asm("a1") = io; register APTR a6 __asm("a6") = io->iotd_Req.io_Device; __asm volatile("jsr -36(a6)" : "=r"(r), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory"); return r; }
static void kick(void)
{
    ULONG *t = EB->KickTagPtr, *m = (ULONG *)&EB->KickMemPtr; struct MemList *l; int i; printf("KickTag:"); for (i = 0; t && *t && i < 20; i++) { if (*t & 0x80000000) { t = (ULONG *)(*t & 0x7fffffff); continue; } { struct Resident *r = (struct Resident *)*t++; printf(" [%s pri %d flags %x type %d v%d]", r->rt_Name ? r->rt_Name : "-", r->rt_Pri, r->rt_Flags, r->rt_Type, r->rt_Version); } } printf("\nKickMem:");
    for (l = (struct MemList *)*m; l; l = (struct MemList *)l->ml_Node.ln_Succ) { printf(" [%d", l->ml_NumEntries); for (i = 0; i < l->ml_NumEntries; i++) printf(" %ld", l->ml_ME[i].me_Length); printf("]"); } printf("\nchecksum %d\n", EB->KickCheckSum == (APTR)SumKickData()); line();
}
static void boot(void) { struct ExpansionBase *ExpansionBase = (struct ExpansionBase *)OpenLibrary("expansion.library", 0); struct DosList *d; struct BootNode *n; for (n = (struct BootNode *)ExpansionBase->MountList.lh_Head; n->bn_Node.ln_Succ; n = (struct BootNode *)n->bn_Node.ln_Succ) { UBYTE *s = BADDR(((struct DeviceNode *)n->bn_DeviceNode)->dn_Name); printf("boot node pri %d type %d flags %x name %.*s\n", n->bn_Node.ln_Pri, n->bn_Node.ln_Type, n->bn_Flags, s[0], s + 1); }
    d = LockDosList(LDF_DEVICES | LDF_READ); while ((d = NextDosEntry(d, LDF_DEVICES))) { UBYTE *s = BADDR(d->dol_Name); if (s[1] == 'R' && s[2] == 'A' && s[0] == 3) { struct FileSysStartupMsg *f = BADDR(((struct DeviceNode *)d)->dn_Startup); printf("device %.*s task %d", s[0], s + 1, d->dol_Task != 0); if (f > (struct FileSysStartupMsg *)64) { ULONG *e = BADDR(f->fssm_Environ); int i; UBYTE *v = BADDR(f->fssm_Device); printf(" %.*s unit %ld flags %lx env", v[0], v + 1, f->fssm_Unit, f->fssm_Flags); for (i = 0; i <= e[0]; i++) printf(" %lx", e[i]); } printf(" pri %ld stack %ld seg %d global %ld\n", ((struct DeviceNode *)d)->dn_Priority, ((struct DeviceNode *)d)->dn_StackSize, ((struct DeviceNode *)d)->dn_SegList != 0, ((struct DeviceNode *)d)->dn_GlobalVec); } } UnLockDosList(LDF_DEVICES | LDF_READ); line(); }
static ULONG seen[40][5]; static int nseen; static APTR old42, old48;
static void __attribute__((used)) note(ULONG v, ULONG d0, ULONG d1, ULONG a0, ULONG a1) { if (nseen < 40) { ULONG *p = seen[nseen++]; p[0] = v; p[1] = d0; p[2] = d1; p[3] = a0; p[4] = a1; } }
extern void spy42(void), spy48(void);
__asm(".text\n_spy42: movem.l d0-d1/a0-a1,-(sp)\npea 42\nbsr _note\naddq.l #4,sp\nmovem.l (sp)+,d0-d1/a0-a1\nmove.l _old42,-(sp)\nrts\n_spy48: movem.l d0-d1/a0-a1,-(sp)\npea 48\nbsr _note\naddq.l #4,sp\nmovem.l (sp)+,d0-d1/a0-a1\nmove.l _old48,-(sp)\nrts");
static void spy(void) { struct Library *l = (struct Library *)FindName(&EB->DeviceList, RAMDRIVE); BPTR f; int i; char b[8]; old42 = SetFunction(l, -42, (APTR)spy42); old48 = SetFunction(l, -48, (APTR)spy48); CacheClearU(); Execute("RemRAD >Test:x.txt RAE: FORCE", 0, 0); note(0, 0, 0, 0, 0); Execute("RemRAD >>Test:x.txt FORCE", 0, 0); SetFunction(l, -42, old42); SetFunction(l, -48, old48); (void)f; (void)b; for (i = 0; i < nseen; i++) printf("-%ld: d0 %lx d1 %lx a0 %lx a1 %lx\n", seen[i][0], seen[i][1], seen[i][2], seen[i][3], seen[i][4]); }
static void fill(int k) { int i; for (i = 0; i < 8192; i++) b1[i] = i * 7 + (i >> 8) + k; }
static void cmds(void)
{
    static const struct { ULONG l, o; } t[] = { { 512, 0 }, { 1024, 512 }, { 0, 0 }, { 512, 256 }, { 100, 0 }, { 512, 112128 }, { 1024, 112128 }, { 512, 112640 }, { 512, 0xfffffe00 }, { 0, 112640 }, { 8192, 5632 }, { 700, 512 }, { 1, 0 } }; int i, c; struct Device *d = io->iotd_Req.io_Device;
    printf("device v%d.%d flags %x neg %d pos %d id %s", d->dd_Library.lib_Version, d->dd_Library.lib_Revision, d->dd_Library.lib_Flags, d->dd_Library.lib_NegSize, d->dd_Library.lib_PosSize, (char *)d->dd_Library.lib_IdString);
    for (c = 0; c < 32; c++) if (c != 2 && c != 3 && c != 11) { printf("cmd %d:", c); if (c == TD_ADDCHANGEINT || c == TD_REMCHANGEINT || c == TD_GETGEOMETRY) { memset(b2, 0x55, 64); if (!run(c, b2, c == TD_GETGEOMETRY ? sizeof(struct DriveGeometry) : sizeof(struct Interrupt), 0, 0)) { AbortIO((APTR)io); if (CheckIO((APTR)io)) WaitIO((APTR)io); else { Forbid(); Remove((APTR)io); Permit(); } } if (c == TD_GETGEOMETRY) { printf(" geometry"); for (i = 0; i < 32; i += 4) printf(" %lx", *(ULONG *)(b2 + i)); } } else run(c, b2, 0, 0, 0); printf("\n"); line(); }
    for (c = 0; c < 3; c++) for (i = 0; i < 13; i++) { static const UWORD w[] = { CMD_WRITE, CMD_READ, TD_FORMAT }; fill(c * 3 + i); memset(b2, 0xee, 8192); printf("cmd %d length %ld offset %ld:", w[c], t[i].l, t[i].o); run(w[c], c == 1 ? b2 : b1, t[i].l, t[i].o, 0); if (c == 1) { int k; for (k = 8192; k && b2[k - 1] == 0xee; k--) ; printf(" changed up to %d", k); } printf("\n"); line(); }
    fill(9); printf("odd address:"); run(CMD_WRITE, b1 + 1, 512, 1024, 0); run(CMD_READ, b2 + 3, 512, 1024, 0); printf(" %s\n", memcmp(b1 + 1, b2 + 3, 512) ? "wrong" : "right"); printf("quick:"); run(CMD_READ, b2, 512, 1024, IOF_QUICK); run(CMD_CLEAR, 0, 0, 0, IOF_QUICK); run(TD_MOTOR, 0, 1, 0, IOF_QUICK); run(99, 0, 0, 0, IOF_QUICK); printf("\n");
    for (c = 2; c < 16; c++) if (c != 9 && c != 10) { printf("ETD %d:", c); run(c | TDF_EXTCOM, b2, c < 4 || c == 11 ? 512 : 0, 1024, 0); printf("\n"); line(); } printf("abort %ld\n", stopio()); line();
}
int main(int c, char **v)
{
    char *s = v[1]; int i; port = CreateMsgPort(); io = (struct IOExtTD *)CreateIORequest(port, sizeof(*io)); b1 = AllocMem(16384, MEMF_PUBLIC | MEMF_CLEAR); b2 = b1 + 8200; b1 = AllocMem(16384, MEMF_PUBLIC); b2 = AllocMem(16384, MEMF_PUBLIC);
    printf("== %s\n", s); line();
    if (!strcmp(s, "cmds")) { kick(); open(7, 0); if (open(0, 0)) { cmds(); CloseDevice((APTR)io); } kick(); open(0, 5); CloseDevice((APTR)io); boot(); }
    if (!strcmp(s, "reset")) { for (i = 0; i < 2; i++) if (open(i, 0)) { int k; for (k = 0; k < 220; k++) { fill(k + i * 50); io->iotd_Req.io_Command = CMD_WRITE; io->iotd_Req.io_Data = b1; io->iotd_Req.io_Length = 512; io->iotd_Req.io_Offset = k * 512; DoIO((APTR)io); } CloseDevice((APTR)io); } kick(); boot(); }
    if (!strcmp(s, "after")) { kick(); boot(); for (i = 0; i < 2; i++) if (open(i, 0)) { int k, bad = 0, e = 0; for (k = 0; k < 220; k++) { fill(k + i * 50); io->iotd_Req.io_Command = CMD_READ; io->iotd_Req.io_Data = b2; io->iotd_Req.io_Length = 512; io->iotd_Req.io_Offset = k * 512; if (DoIO((APTR)io)) e++; if (memcmp(b1, b2, 512)) bad++; } printf("unit %d: %d errors, %d blocks wrong\n", i, e, bad); CloseDevice((APTR)io); } }
    if (!strcmp(s, "kill0")) if (open(0, 0)) { { ULONG r = vec(-48); printf("-48: %s\n", r ? "text" : "0"); if (r > 0x1000) printf("'%s'\n", (char *)r); } line(); kick(); run(CMD_READ, b2, 512, 0, 0); printf("\n"); CloseDevice((APTR)io); open(0, 0); }
    if (!strcmp(s, "kill")) if (open(0, 0)) { { ULONG r = vec(-42); printf("-42: %s\n", r ? "text" : "0"); if (r > 0x1000) printf("'%s'\n", (char *)r); } line(); kick(); open(1, 0); }
    if (!strcmp(s, "more")) {
        struct MemList *l; ULONG f; int k; for (i = 2; i < 7; i++) { f = AvailMem(0); if (open(i, 0)) { io->iotd_Req.io_Command = CMD_READ; io->iotd_Req.io_Data = b2; io->iotd_Req.io_Length = 8192; io->iotd_Req.io_Offset = 0; DoIO((APTR)io); for (k = 0; k < 8192 && !b2[k]; k++) ; printf("read error %d, empty up to %d, memory %ld\n", io->iotd_Req.io_Error, k, f - AvailMem(0)); CloseDevice((APTR)io); } } kick();
        for (l = (struct MemList *)EB->KickMemPtr; l; l = (struct MemList *)l->ml_Node.ln_Succ) printf("type %lx %lx\n", TypeOfMem(l->ml_ME[0].me_Addr), TypeOfMem(l->ml_ME[1].me_Addr));
        if (open(2, 0)) { f = AvailMem(0); printf("before the kill\n"); vec(-42); printf("-42 with units 2 to 6 only: "); kick(); { register ULONG r __asm("d0") = 2; register APTR a6 __asm("a6") = io->iotd_Req.io_Device; __asm volatile("jsr -48(a6)" : "+r"(r) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); printf("KillRAD 2: '%s'\n", r > 0x1000 ? (char *)r : "0"); } printf("memory back %ld\n", AvailMem(0) - f); kick(); for (k = 2; k < 16; k++) if (k < 6 || k == 9 || k > 10) { printf("cmd %d:", k); run(k, b2, 512, 0, 0); printf("\n"); } CloseDevice((APTR)io); if (open(2, 0)) { printf("again:"); run(CMD_READ, b2, 512, 0, 0); run(TD_CHANGENUM, 0, 0, 0, 0); run(TD_CHANGESTATE, 0, 0, 0, 0); printf(" memory %ld\n", f - AvailMem(0)); CloseDevice((APTR)io); } kick(); }
        { register ULONG r __asm("d0") = 9; register APTR a6 __asm("a6") = io->iotd_Req.io_Device = (APTR)FindName(&EB->DeviceList, RAMDRIVE); __asm volatile("jsr -48(a6)" : "+r"(r) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); printf("KillRAD 9: %s\n", r ? "text" : "0"); } line();
    }
    if (!strcmp(s, "sums")) for (i = 0; i < 2; i++) if (open(i, 0)) { int k, j; ULONG x = 0; struct MemList *l; for (k = 0; k < 220; k++) { ULONG t = 0; io->iotd_Req.io_Command = CMD_READ; io->iotd_Req.io_Data = b2; io->iotd_Req.io_Length = 512; io->iotd_Req.io_Offset = k * 512; DoIO((APTR)io); for (j = 0; j < 128; j++) t = t * 3 + ((ULONG *)b2)[j]; if (t) printf("%d:%lx ", k, t); x += t; } printf("sum %lx\n", x); for (l = (struct MemList *)EB->KickMemPtr; l; l = (struct MemList *)l->ml_Node.ln_Succ) printf("at %p %p\n", l->ml_ME[0].me_Addr, l->ml_ME[1].me_Addr); line(); CloseDevice((APTR)io); }
    if (!strcmp(s, "spy")) { spy(); kick(); }
    if (!strcmp(s, "foreign")) {			/* what a driver of another ROM leaves behind: a module whose code is not there any more */
		struct { struct MemList ml; struct Resident r; ULONG tags[2]; char name[20]; } *m = AllocMem(100, MEMF_PUBLIC | MEMF_CLEAR | MEMF_KICK);
		m->ml.ml_NumEntries = 1; m->ml.ml_ME[0].me_Addr = m; m->ml.ml_ME[0].me_Length = 100; m->r.rt_MatchWord = RTC_MATCHWORD; m->r.rt_MatchTag = &m->r; m->r.rt_EndSkip = m + 1; m->r.rt_Flags = RTF_COLDSTART; m->r.rt_Pri = 20; m->r.rt_Name = m->r.rt_IdString = m->name; strcpy(m->name, "ramdrive.unit 03\r\n"); m->r.rt_Init = (APTR)0xf80004;
		m->tags[0] = (ULONG)&m->r; m->tags[1] = EB->KickTagPtr ? (ULONG)EB->KickTagPtr | 0x80000000 : 0; Forbid(); m->ml.ml_Node.ln_Succ = EB->KickMemPtr; EB->KickMemPtr = m; EB->KickTagPtr = m->tags; EB->KickCheckSum = (APTR)SumKickData(); Permit(); kick();
	}
    if (!strcmp(s, "reboot")) { printf("ended\n"); line(); Delay(50); ColdReboot(); }
    printf("ended\n"); line(); return 0;
}
