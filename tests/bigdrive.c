/* SPDX-License-Identifier: MPL-2.0 */
/* bigdrive.device - for tests/bigtest.py: hands everything on to scsi.device unit 0, but knows only those commands for more than 4 GB that the unit number allows: 0 none (as 3.1's scsi.device),
   1 NSD, 2 TD64, 3 both. Below it scsi.device must have NSD (ours, or 3.2.3's). Command $7001 gives the counters: struct Count. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <exec/errors.h>
#include <exec/resident.h>
#include <exec/devices.h>
#include <devices/trackdisk.h>
#include <proto/exec.h>

asm(".text\n\tmoveq #-1,d0\n\trts\n");
struct ExecBase *SysBase;
struct Count { ULONG query, probe, nsd, td64, past, writes, low, high; };      /* asked for the list; TD64 with length 0; commands used; 32 bit commands that would go past 4 GB; writes and from which to which block */
struct Dev { struct Device d; struct IOExtTD base; BPTR seg; struct Count n[4]; };
#define A(r, x) x asm(r)

static ULONG null(void) { return 0; }
static struct Device *init(A("d0", struct Dev *dev), A("a0", BPTR seg), A("a6", struct ExecBase *sys))
{
    int i; SysBase = sys; dev->seg = seg; dev->d.dd_Library.lib_Version = 1;
    dev->base.iotd_Req.io_Message.mn_Length = sizeof(struct IOExtTD);
    if (OpenDevice("scsi.device", 0, (struct IORequest *)&dev->base, 0)) return 0;
    for (i = 0; i < 4; i++) dev->n[i].low = ~0;
    return &dev->d;
}
static void open(A("d0", ULONG unit), A("a1", struct IOStdReq *io), A("a6", struct Dev *dev))
{
    if (unit > 3) { io->io_Error = IOERR_OPENFAIL; return; }
    dev->d.dd_Library.lib_OpenCnt++; io->io_Device = &dev->d; io->io_Unit = (struct Unit *)&dev->n[unit]; io->io_Error = 0;
}
static ULONG close(A("a1", struct IOStdReq *io), A("a6", struct Dev *dev)) { io->io_Device = (APTR)-1; dev->d.dd_Library.lib_OpenCnt--; return 0; }
static void begin(A("a1", struct IOStdReq *io), A("a6", struct Dev *dev))
{
    struct Count *n = (struct Count *)io->io_Unit; ULONG mode = n - dev->n, at, len = io->io_Length >> 9; UWORD c = io->io_Command; BOOL wr = FALSE; struct MsgPort p; struct IOExtTD r;
    static const UWORD list[] = { 2, 3, 4, 5, 9, 13, 14, 15, 18, 0x4000, 0xC000, 0xC001, 0 };
    io->io_Error = 0; io->io_Message.mn_Node.ln_Type = NT_MESSAGE;
    if (c == 0x7001) { CopyMem(n, io->io_Data, sizeof(*n)); goto done; }
    if (c == 0x4000) {
        n->query++; if (!(mode & 1)) goto no;
        { ULONG *q = io->io_Data; q[0] = 0; q[1] = 16; ((UWORD *)q)[4] = 5; ((UWORD *)q)[5] = 0; q[3] = (ULONG)list; io->io_Actual = 16; goto done; }        /* NSDEVTYPE_TRACKDISK */
    }
    if (c == TD_ADDCHANGEINT) { io->io_Flags &= ~IOF_QUICK; return; }           /* a hard disk never changes; the request stays here */
    if (c == TD_REMCHANGEINT) goto done;
    if (c >= 0xC000 && c <= 0xC003 && !(mode & 1) || c >= 24 && c <= 27 && !(mode & 2)) goto no;
    if (c == 24 && !io->io_Length) { n->probe++; io->io_Actual = 0; goto done; }
    CopyMem(&dev->base, &r, sizeof(r));
    p.mp_Node.ln_Type = NT_MSGPORT; p.mp_Flags = PA_SIGNAL; p.mp_SigBit = SIGB_SINGLE; p.mp_SigTask = FindTask(0);
    p.mp_MsgList.lh_Head = (struct Node *)&p.mp_MsgList.lh_Tail; p.mp_MsgList.lh_Tail = 0; p.mp_MsgList.lh_TailPred = (struct Node *)&p.mp_MsgList.lh_Head;
    r.iotd_Req.io_Message.mn_ReplyPort = &p; r.iotd_Req.io_Command = c; r.iotd_Req.io_Flags = 0; r.iotd_Req.io_Data = io->io_Data; r.iotd_Req.io_Length = io->io_Length; r.iotd_Req.io_Offset = io->io_Offset; r.iotd_Req.io_Actual = io->io_Actual;
    if (c >= 0xC000 && c <= 0xC003) n->nsd++;
    if (c >= 24 && c <= 27) { n->td64++; r.iotd_Req.io_Command = 0xC000 + c - 24; }
    if (c == CMD_READ || c == CMD_WRITE) { at = io->io_Offset >> 9; if (at + len > 1UL << 23) n->past++; } else at = io->io_Actual << 23 | io->io_Offset >> 9;
    wr = c == CMD_WRITE || c == TD_FORMAT || c == 25 || c == 0xC001;
    if (wr) { n->writes++; if (at < n->low) n->low = at; if (at + len > n->high) n->high = at + len; }
    SetSignal(0, SIGF_SINGLE); DoIO((struct IORequest *)&r);
    io->io_Error = r.iotd_Req.io_Error; io->io_Actual = r.iotd_Req.io_Actual;
done:
    if (!(io->io_Flags & IOF_QUICK)) ReplyMsg((struct Message *)io);
    return;
no: io->io_Error = IOERR_NOCMD; goto done;
}
static LONG stop(A("a1", struct IOStdReq *io), A("a6", struct Dev *dev)) { return -1; }

static const APTR table[] = { open, close, null, null, begin, stop, (APTR)-1 };
static const ULONG autoinit[] = { sizeof(struct Dev), (ULONG)table, 0, (ULONG)init };
extern const struct Resident tag;
const struct Resident tag = { RTC_MATCHWORD, (struct Resident *)&tag, (APTR)(&tag + 1), RTF_AUTOINIT, 1, NT_DEVICE, 0, "bigdrive.device", "bigdrive.device 1.0 (26.12.2026)\r\n", (APTR)autoinit };
