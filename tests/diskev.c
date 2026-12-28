/* SPDX-License-Identifier: MPL-2.0
 * diskev SECONDS [MOUNT]: the events IECLASS_DISKINSERTED and IECLASS_DISKREMOVED: seen above and below intuition in input.device's list of handlers, and as messages of two windows
 * (one that wants both, one that wants insertions only, which is not the active one). After that what Inhibit(), Relabel() and Format() cause. tests/diskev.py runs it. */
#include <exec/memory.h>
#include <exec/interrupts.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct seen { char who; struct InputEvent e; };
static struct seen log_[64];
static volatile int put;
static int got;
static struct Task *me;

static struct InputEvent *look(struct InputEvent *l, char who)
{
    struct InputEvent *e;
    for (e = l; e; e = e->ie_NextEvent) if (e->ie_Class == IECLASS_DISKREMOVED || e->ie_Class == IECLASS_DISKINSERTED) { log_[put & 63].who = who; log_[put & 63].e = *e; put++; Signal(me, SIGBREAKF_CTRL_F); }
    return l;
}
static struct InputEvent *above(register struct InputEvent *l __asm("a0"), register APTR d __asm("a1")) { return look(l, 'A'); }
static struct InputEvent *below(register struct InputEvent *l __asm("a0"), register APTR d __asm("a1")) { return look(l, 'B'); }

static void volumes(void)
{
    struct DosList *l = LockDosList(LDF_VOLUMES | LDF_READ);
    while ((l = NextDosEntry(l, LDF_VOLUMES))) { UBYTE *n = BADDR(l->dol_Name); if (strncmp((char *)n + 1, "Ram", 3) && strncmp((char *)n + 1, "Test", *n > 4 ? 5 : 4) && strncmp((char *)n + 1, "Open", 4)) printf(" [%.*s task %d]", n[0], n + 1, l->dol_Task != 0); else if (*n > 4 && !strncmp((char *)n + 1, "TestD", 5)) printf(" [%.*s task %d]", n[0], n + 1, l->dol_Task != 0); }
    UnLockDosList(LDF_VOLUMES | LDF_READ);
}
static struct Window *w[2];
static void drain(int ticks)
{
    struct IntuiMessage *m; int i, k;
    for (k = 0; k < ticks; k += 5) {
        for (; got < put; got++) { struct InputEvent *e = &log_[got & 63].e; printf("  %c class %02x sub %x code %x qual %x addr %lx", log_[got & 63].who, e->ie_Class, e->ie_SubClass, e->ie_Code, e->ie_Qualifier, (ULONG)e->ie_EventAddress); volumes(); printf("\n"); }
        for (i = 0; i < 2; i++) while ((m = (APTR)GetMsg(w[i]->UserPort))) { printf("  window %d class %lx code %x qual %x iaddr %s time %s", i, m->Class, m->Code, m->Qualifier, !m->IAddress ? "0" : m->IAddress == (APTR)w[i] ? "window" : "other", m->Seconds ? "set" : "0"); volumes(); printf("\n"); ReplyMsg((APTR)m); }
        fflush(stdout); Delay(5);
    }
}
static void spoil(void)         /* the boot blocks and the root of the disk */
{
    struct MsgPort *p = CreateMsgPort(); struct IOStdReq *io = (APTR)CreateIORequest(p, sizeof(*io)); UBYTE *m = AllocVec(1024, MEMF_CHIP | MEMF_CLEAR);
    if (!OpenDevice("trackdisk.device", 0, (APTR)io, 0)) { io->io_Command = CMD_WRITE; io->io_Data = m; io->io_Length = 1024; io->io_Offset = 0; DoIO((APTR)io); io->io_Offset = 880 * 512; DoIO((APTR)io); io->io_Command = CMD_UPDATE; DoIO((APTR)io); io->io_Command = 9; io->io_Length = 0; DoIO((APTR)io); CloseDevice((APTR)io); }
    FreeVec(m); DeleteIORequest((APTR)io); DeleteMsgPort(p);
}
static void mount(void)         /* DF0:'s drive once more, as XY: */
{
    struct DosList *l = LockDosList(LDF_DEVICES | LDF_READ), *o = FindDosEntry(l, "DF0", LDF_DEVICES); struct DeviceNode *d; struct FileSysStartupMsg *f; ULONG e[24], *env; int i; UBYTE *n;
    UnLockDosList(LDF_DEVICES | LDF_READ); f = BADDR(((struct DeviceNode *)o)->dn_Startup); env = BADDR(f->fssm_Environ); for (i = 0; i < 20; i++) e[i] = i <= env[0] ? env[i] : 0;
    d = (struct DeviceNode *)MakeDosEntry("XY", DLT_DEVICE); n = AllocVec(sizeof(*f) + sizeof(e) + 40, MEMF_PUBLIC | MEMF_CLEAR); memcpy(n + sizeof(*f), e, sizeof(e)); strcpy((char *)n + sizeof(*f) + sizeof(e) + 1, "trackdisk.device"); n[sizeof(*f) + sizeof(e)] = 16;
    ((struct FileSysStartupMsg *)n)->fssm_Environ = MKBADDR(n + sizeof(*f)); ((struct FileSysStartupMsg *)n)->fssm_Device = MKBADDR(n + sizeof(*f) + sizeof(e)); d->dn_Startup = MKBADDR(n); d->dn_StackSize = 4096; d->dn_Priority = 10; d->dn_GlobalVec = ((struct DeviceNode *)o)->dn_GlobalVec; d->dn_SegList = ((struct DeviceNode *)o)->dn_SegList;
    printf("  added %d\n", AddDosEntry((struct DosList *)d) != 0); { BPTR k = Lock("XY:", SHARED_LOCK); printf("  lock %d\n", k != 0); if (k) UnLock(k); }
}
int main(int argc, char **argv)
{
    struct MsgPort *p = CreateMsgPort(); struct IOStdReq *io = (APTR)CreateIORequest(p, sizeof(*io)); struct Interrupt a, b; int n = argc > 1 ? atoi(argv[1]) : 40; BPTR l;
    me = FindTask(0);
    if (OpenDevice("input.device", 0, (APTR)io, 0)) return 20;
    memset(&a, 0, sizeof(a)); b = a; a.is_Code = (APTR)above; a.is_Node.ln_Pri = 60; a.is_Node.ln_Name = "above"; b.is_Code = (APTR)below; b.is_Node.ln_Pri = 10; b.is_Node.ln_Name = "below";
    io->io_Command = IND_ADDHANDLER; io->io_Data = &a; DoIO((APTR)io); io->io_Data = &b; DoIO((APTR)io);
    w[1] = OpenWindowTags(NULL, WA_Top, 100, WA_Width, 200, WA_Height, 40, WA_IDCMP, IDCMP_DISKINSERTED, TAG_END);
    w[0] = OpenWindowTags(NULL, WA_Top, 50, WA_Width, 200, WA_Height, 40, WA_Activate, TRUE, WA_IDCMP, IDCMP_DISKINSERTED | IDCMP_DISKREMOVED, TAG_END);
    printf("== inhibit\n"); fflush(stdout); printf("  %ld\n", Inhibit("DF0:", TRUE)); drain(100); printf("== and back\n"); printf("  %ld\n", Inhibit("DF0:", FALSE)); drain(200);
    printf("== lock\n"); if ((l = Lock("DF0:", SHARED_LOCK))) UnLock(l); drain(100);
    printf("== relabel\n"); printf("  %ld\n", Relabel("DF0:", "TestNew")); drain(200);
    printf("== format\n"); Inhibit("DF0:", TRUE); printf("  %ld\n", Format("DF0:", "TestFmt", ID_FFS_DISK)); Inhibit("DF0:", FALSE); drain(250);
    printf("== a disk without a file system\n"); Inhibit("DF0:", TRUE); spoil(); Inhibit("DF0:", FALSE); drain(250); printf("== formatted again\n"); Inhibit("DF0:", TRUE); Format("DF0:", "TestTwo", ID_FFS_DISK); Inhibit("DF0:", FALSE); drain(250);
    if (argc > 2) { printf("== mounted\n"); mount(); drain(200); } printf("== out and in\n"); drain(n * 50); printf("ended\n");
    io->io_Command = IND_REMHANDLER; io->io_Data = &a; DoIO((APTR)io); io->io_Data = &b; DoIO((APTR)io); CloseDevice((APTR)io); CloseWindow(w[0]); CloseWindow(w[1]); return 0;
}
