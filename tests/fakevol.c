/* SPDX-License-Identifier: MPL-2.0 */
/* fakevol - devices FV0: to FVn: that answer ACTION_DISK_INFO with disks of all sizes and states, to see what Info makes of them (tests/ctest.py).
 * Started with Run; Ctrl-C takes them away. */
#include <exec/exec.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>
#include <stdio.h>
static const struct { LONG err, state, blocks, used, size, type; char *vol; } D[] = {
    { 0, ID_VALIDATED, 1758, 2, 512, ID_DOS_DISK, "Empty" }, { 3, ID_VALIDATED, 1758, 1756, 512, ID_DOS_DISK, "Full" }, { 0, ID_WRITE_PROTECTED, 1758, 879, 512, ID_FFS_DISK, "Half" },
    { 0, ID_VALIDATING, 3516, 100, 512, ID_FFS_DISK, "HD" }, { 0, ID_VALIDATED, 1999, 1000, 512, ID_FFS_DISK, "K999" }, { 0, ID_VALIDATED, 2000, 1000, 512, ID_FFS_DISK, "K1000" },
    { 0, ID_VALIDATED, 2047, 1, 512, ID_FFS_DISK, "K1023" }, { 0, ID_VALIDATED, 2048, 1, 512, ID_FFS_DISK, "K1024" }, { 0, ID_VALIDATED, 20480, 10240, 512, ID_FFS_DISK, "M10" },
    { 0, ID_VALIDATED, 204800, 1, 512, ID_FFS_DISK, "M100" }, { 0, ID_VALIDATED, 2095104, 1000000, 512, ID_FFS_DISK, "M1023" }, { 0, ID_VALIDATED, 2097152, 1, 512, ID_FFS_DISK, "G1" },
    { 0, ID_VALIDATED, 8388607, 8000000, 512, ID_FFS_DISK, "G4" }, { 0, ID_VALIDATED, 50000000, 25000000, 512, ID_FFS_DISK, "G24" }, { 0, ID_VALIDATED, 1000, 999, 1024, ID_FFS_DISK, "Kblocks" },
    { 0, ID_VALIDATED, 1000000, 5, 4096, ID_FFS_DISK, "Bigblocks" }, { 0, 0, 0, 0, 512, ID_NO_DISK_PRESENT, 0 }, { 0, 0, 0, 0, 512, ID_UNREADABLE_DISK, 0 }, { 0, 0, 0, 0, 512, ID_NOT_REALLY_DOS, 0 },
    { 0, 0, 0, 0, 512, ID_KICKSTART_DISK, 0 }, { 0, ID_VALIDATED, 1758, 5, 512, 0x50465301, "Pfs" }, { 0, 0, 0, 0, 512, 0x42555359, 0 }, { 12345, ID_VALIDATED, 100, 33, 512, ID_DOS_DISK, "Errors" },
    { 0, ID_VALIDATED, 1739461754, 1491266854, 65536, ID_FFS_DISK, "T103" }, { 0, ID_VALIDATED, 1073741824, 5, 4096, ID_FFS_DISK, "T4" }, { 0, ID_VALIDATED, 1073741823, 5, 2048, ID_FFS_DISK, "T2" } };
#define N (sizeof D / sizeof *D)
static struct DosList *dev[N], *vol[N]; static struct MsgPort *port[N];
int main(void)
{
    char n[8]; int i; ULONG mask = SIGBREAKF_CTRL_C, got;
    for (i = 0; i < N; i++) {
        port[i] = CreateMsgPort(); mask |= 1L << port[0]->mp_SigBit;
        if (i) { FreeSignal(port[i]->mp_SigBit); port[i]->mp_SigBit = port[0]->mp_SigBit; }
        sprintf(n, "FV%d", i); dev[i] = MakeDosEntry(n, DLT_DEVICE); dev[i]->dol_Task = port[i]; AddDosEntry(dev[i]);
        if (D[i].vol) { vol[i] = MakeDosEntry(D[i].vol, DLT_VOLUME); vol[i]->dol_Task = i == 5 ? 0 : port[i]; vol[i]->dol_misc.dol_volume.dol_DiskType = D[i].type; AddDosEntry(vol[i]); }
    }
    do {
        got = Wait(mask);
        for (i = 0; i < N; i++) {
            struct Message *m;
            while ((m = GetMsg(port[i]))) {
                struct DosPacket *p = (struct DosPacket *)m->mn_Node.ln_Name; LONG r = DOSFALSE, e = ERROR_ACTION_NOT_KNOWN;
                if (p->dp_Type == ACTION_DISK_INFO || p->dp_Type == ACTION_INFO) {
                    struct InfoData *d = BADDR(p->dp_Type == ACTION_INFO ? p->dp_Arg2 : p->dp_Arg1); memset(d, 0, sizeof *d);
                    d->id_NumSoftErrors = D[i].err; d->id_DiskState = D[i].state; d->id_NumBlocks = D[i].blocks; d->id_NumBlocksUsed = D[i].used; d->id_BytesPerBlock = D[i].size; d->id_DiskType = D[i].type; d->id_VolumeNode = vol[i] ? MKBADDR(vol[i]) : 0; r = DOSTRUE; e = 0;
                } else if (p->dp_Type == ACTION_IS_FILESYSTEM) { r = DOSTRUE; e = 0; }
                ReplyPkt(p, r, e);
            }
        }
    } while (!(got & SIGBREAKF_CTRL_C));
    LockDosList(LDF_ALL | LDF_WRITE); for (i = 0; i < N; i++) { RemDosEntry(dev[i]); if (vol[i]) RemDosEntry(vol[i]); } UnLockDosList(LDF_ALL | LDF_WRITE);
    return 0;
}
