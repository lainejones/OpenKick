/* SPDX-License-Identifier: MPL-2.0 */
/* hurt DRIVE: KEEP   - for a TEST partition with files of hdfill, also beyond 4 GB (NSD): damages the headers of five files and of a drawer on the disk (wrong checksums) and keeps the blocks as they were in the file KEEP
 * hurt DRIVE: KEEP LOOK - reads the same blocks again: as they were, damaged, or something else. For DiskRepair on a real disk */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <exec/io.h>
#include <stdio.h>
#include <string.h>
#define N 6
static struct { ULONG key, data[128]; } it[N]; static int n; static struct IOStdReq *io; static ULONG first, buf[128];
static BOOL block(BOOL write, ULONG key) { ULONG at = first + key; io->io_Command = write ? 0xC001 : 0xC000; io->io_Data = buf; io->io_Length = 512; io->io_Offset = at << 9; io->io_Actual = at >> 23; return !DoIO((struct IORequest *)io); }
static void keys(char *name, int most, BOOL drawers)
{
    BPTR l = Lock(name, ACCESS_READ); struct FileInfoBlock *f = AllocDosObject(DOS_FIB, 0); if (!l) { printf("no %s\n", name); return; }
    if (Examine(l, f)) while (n < most && ExNext(l, f)) if ((f->fib_DirEntryType > 0) == drawers) { it[n++].key = f->fib_DiskKey; printf("%s %ld\n", f->fib_FileName, f->fib_DiskKey); }
    FreeDosObject(DOS_FIB, f); UnLock(l);
}
int main(int c, char **v)
{
    char name[80]; struct DosList *d; struct FileSysStartupMsg *m; struct DosEnvec *e; struct MsgPort *p; BPTR h; int i, k, rc = 20; UBYTE *s; char dev[64]; BOOL look = c > 3;
    if (c < 3 || strncmp(v[1], "BF", 2)) { printf("hurt BFn: KEEP [LOOK]\n"); return 20; }
    if (look) { if (!(h = Open(v[2], MODE_OLDFILE))) return 20; n = Read(h, it, sizeof(it)) / sizeof(it[0]); Close(h); }
    else { struct FileInfoBlock *f; sprintf(name, "%shdfill", v[1]); keys(name, 1, TRUE); if (!n) return 20; { BPTR l; char sub[120]; f = AllocDosObject(DOS_FIB, 0); l = Lock(name, ACCESS_READ); Examine(l, f); while (ExNext(l, f)) if (f->fib_DirEntryType > 0 && f->fib_DiskKey != (LONG)it[0].key) { sprintf(sub, "%s/%s", name, f->fib_FileName); keys(sub, N, FALSE); if (n == N) break; } UnLock(l); } }
    strcpy(name, v[1]); name[strlen(name) - 1] = 0; d = LockDosList(LDF_DEVICES | LDF_READ); d = FindDosEntry(d, name, LDF_DEVICES); UnLockDosList(LDF_DEVICES | LDF_READ); if (!d) return 20;
    m = BADDR(((struct DeviceNode *)d)->dn_Startup); e = BADDR(m->fssm_Environ); s = BADDR(m->fssm_Device); memcpy(dev, s + 1, *s); dev[*s] = 0; first = e->de_LowCyl * e->de_Surfaces * e->de_BlocksPerTrack;
    p = CreateMsgPort(); io = (APTR)CreateIORequest(p, sizeof(struct IOStdReq) + 8); if (OpenDevice(dev, m->fssm_Unit, (struct IORequest *)io, m->fssm_Flags)) return 20;
    printf("%s unit %ld, partition from block %lu%s\n", dev, m->fssm_Unit, first, first >> 23 ? " (beyond 4 GB)" : ""); for (i = 0; !Inhibit(v[1], DOSTRUE); i++) { if (i > 40) { printf("cannot be held\n"); goto out; } Delay(25); }
    for (i = 0; i < n; i++) {
        if (!block(FALSE, it[i].key)) { printf("read error %d\n", io->io_Error); goto end; }
        if (look) { ULONG x = buf[5]; BOOL same = !memcmp(buf, it[i].data, 512); buf[5]--; printf("block %lu%s: %s\n", first + it[i].key, first + it[i].key >> 23 ? " (beyond 4 GB)" : "", same ? "as it was" : !memcmp(buf, it[i].data, 512) ? "damaged" : "something else"); (void)x; continue; }
        memcpy(it[i].data, buf, 512); { ULONG sum = 0; for (k = 0; k < 128; k++) sum += buf[k]; if (sum || buf[0] != 2) { printf("%lu is no header\n", it[i].key); n = i; break; } }
    }
    if (!look) { if (!(h = Open(v[2], MODE_NEWFILE)) || Write(h, it, n * sizeof(it[0])) != n * (LONG)sizeof(it[0])) { printf("KEEP not written, nothing damaged\n"); goto end; } Close(h);
        for (i = 0; i < n; i++) { memcpy(buf, it[i].data, 512); buf[5]++; if (!block(TRUE, it[i].key)) printf("write error %d\n", io->io_Error); } io->io_Command = CMD_UPDATE; DoIO((struct IORequest *)io); printf("%d headers damaged\n", n); }
    rc = 0;
end: Inhibit(v[1], DOSFALSE);
out: CloseDevice((struct IORequest *)io); DeleteIORequest((struct IORequest *)io); DeleteMsgPort(p); printf("ended\n"); return rc;
}
