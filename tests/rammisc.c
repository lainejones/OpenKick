/* SPDX-License-Identifier: MPL-2.0 */
/* rammisc MODULE NAME [full] - starts a RAM: handler from its file as NAME: and tries what ramcmp cannot compare:
 * notify messages, record locks that wait, deleting while listing, ExAll patterns, big files; then speed. full = memory runs out, too */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/dosasl.h>
#include <dos/exall.h>
#include <dos/notify.h>
#include <dos/record.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Device *TimerBase;
static char dev[32], path[200];
static struct timerequest *tr;
static ULONG ms(void) { struct EClockVal v; ULONG f = ReadEClock(&v); return (ULONG)(((unsigned long long)v.ev_hi << 32 | v.ev_lo) * 1000 / f); }
static char *P(const char *s) { static char t[4][200]; static int i; i = (i + 1) & 3; sprintf(t[i], "%s:%s", dev, s); return t[i]; }
static int make(const char *n, LONG size)
{
    BPTR f = Open(P(n), MODE_NEWFILE); static UBYTE b[4096]; LONG ok = 1;
    if (!f) return 0;
    while (size > 0 && ok) { LONG k = size > 4096 ? 4096 : size; ok = Write(f, b, k) == k; size -= k; }
    Close(f); return ok;
}
static int msgs(struct MsgPort *mp, int reply)
{
    int n = 0; struct Message *m; Delay(5);
    while ((m = GetMsg(mp))) { struct NotifyMessage *x = (void *)m; n++; if (x->nm_Class != NOTIFY_CLASS || x->nm_Code != NOTIFY_CODE) printf("  wrong class/code\n"); if (reply) ReplyMsg(m); }
    return n;
}
int main(int argc, char **argv)
{
    BPTR seg, l, f, g; struct DeviceNode *d; int i, k; struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, 0); ULONG t, fr; static UBYTE big[65536];
    if (argc < 3) return 10;
    strcpy(dev, argv[2]);
    tr = (void *)CreateIORequest(CreateMsgPort(), sizeof(*tr)); OpenDevice("timer.device", UNIT_ECLOCK, (void *)tr, 0); TimerBase = tr->tr_node.io_Device;
    if (!(seg = LoadSeg(argv[1]))) return 20;
    d = (void *)MakeDosEntry(dev, DLT_DEVICE); d->dn_StackSize = 1200; d->dn_Priority = 10; d->dn_SegList = seg; d->dn_GlobalVec = -1; AddDosEntry((void *)d);
    if (!(l = Lock(P(""), SHARED_LOCK))) { printf("does not start\n"); return 20; } UnLock(l);

    {   struct NotifyRequest *nr = AllocVec(sizeof(*nr), MEMF_CLEAR | MEMF_PUBLIC); struct MsgPort *mp = CreateMsgPort();
        for (k = 0; k < 4; k++) {
            if (k == 3) make("note", 5);
            nr->nr_Name = P("note"); nr->nr_Flags = NRF_SEND_MESSAGE | (k ? NRF_WAIT_REPLY : 0) | (k >= 2 ? NRF_NOTIFY_INITIAL : 0); nr->nr_stuff.nr_Msg.nr_Port = mp;
            printf("notify message, mode %d: start %d", k, (int)StartNotify(nr)); printf(" initial %d", msgs(mp, 1));
            make("note", 1); make("note", 2); make("note", 3); Delay(5); { struct NotifyMessage *x = (void *)mp->mp_MsgList.lh_Head; printf(" three writes %d", 0 * (int)x); }
            {   struct Message *m; int n = 0; while ((m = GetMsg(mp))) { n++; ReplyMsg(m); if (n == 1 && k) break; } printf(" got %d", n); }
            printf(" after reply %d", msgs(mp, 1)); make("note", 4); Delay(5); EndNotify(nr); printf(" pending after EndNotify %d count %ld\n", msgs(mp, 1), nr->nr_MsgCount);
            Delay(5); DeleteFile(P("note"));
        }
    }
    make("rec", 100); f = Open(P("rec"), MODE_READWRITE); g = Open(P("rec"), MODE_READWRITE);
    printf("lock %ld", LockRecord(f, 0, 10, REC_EXCLUSIVE, 0)); t = ms(); k = LockRecord(g, 5, 10, REC_EXCLUSIVE, 25); i = k ? 0 : IoErr(); t = ms() - t; printf(" second %d err %d after %s ms\n", k, i, t > 400 && t < 700 ? "about 500" : "WRONG"); if (t <= 400 || t >= 700) printf("   %lu\n", t);
    UnLockRecord(f, 0, 10); printf("free: %ld\n", LockRecord(g, 5, 10, REC_EXCLUSIVE, 25)); Close(f); Close(g); DeleteFile(P("rec"));

    l = CreateDir(P("many")); UnLock(l); for (i = 0; i < 100; i++) { sprintf(path, "many/file%d", i); make(path, i); }
    l = Lock(P("many"), SHARED_LOCK); k = 0; Examine(l, fib); while (ExNext(l, fib)) { sprintf(path, "many/%s", fib->fib_FileName); if (DeleteFile(P(path))) k++; } printf("deleting while listing: %d of 100, end %ld\n", k, IoErr()); UnLock(l);
    for (i = 0; i < 60; i++) { sprintf(path, "many/file%d", i); make(path, i); }
    {   struct ExAllControl *c = AllocDosObject(DOS_EXALLCONTROL, 0); static UBYTE b[600]; char pat[40]; LONG more; int calls = 0; k = 0;
        ParsePatternNoCase("#?5", pat, 40); c->eac_MatchString = pat; l = Lock(P("many"), SHARED_LOCK);
        do { struct ExAllData *e = (void *)b; more = ExAll(l, e, 100, ED_SIZE, c); calls++; if (c->eac_Entries) for (; e; e = e->ed_Next) { k++; if (e->ed_Name[strlen(e->ed_Name) - 1] != '5') printf("  wrong %s\n", e->ed_Name); } } while (more && calls < 99);
        printf("ExAll #?5: %d of 6, in several calls %d, end %ld\n", k, calls > 1, IoErr()); UnLock(l); FreeDosObject(DOS_EXALLCONTROL, c); }
    {   struct AnchorPath *a = AllocVec(sizeof(*a) + 200, MEMF_CLEAR); a->ap_Strlen = 200; k = 0; for (i = MatchFirst(P("many/#?"), a); !i; i = MatchNext(a)) k++; MatchEnd(a); printf("MatchFirst/Next: %d of 60\n", k); }
    f = Open(P("big"), MODE_NEWFILE); for (i = 0; i < 300; i++) { int j, n = 1 + (i * 37) % 9000; for (j = 0; j < n; j++) big[j] = i + j; Write(f, big, n); } Close(f);
    f = Open(P("big"), MODE_OLDFILE); k = 0; for (i = 0; i < 300; i++) { int j, n = 1 + (i * 37) % 9000; if (Read(f, big, n) != n) k++; for (j = 0; j < n; j++) if (big[j] != (UBYTE)(i + j)) { k++; break; } } Close(f); DeleteFile(P("big")); printf("written and read again: %d of 300 wrong\n", k);
    fr = AvailMem(MEMF_ANY);
    if (argc > 3) { LONG n = 0; f = Open(P("full"), MODE_NEWFILE); while (Write(f, big, 65536) == 65536) n++; printf("full: err %ld, %ld KB written, size %ld KB, free now %lu\n", IoErr(), n * 64, Seek(f, 0, OFFSET_BEGINNING) >> 10, AvailMem(MEMF_ANY)); Close(f); DeleteFile(P("full")); printf("given back: %s\n", (LONG)(fr - AvailMem(MEMF_ANY)) < 20000 ? "yes" : "NO"); }

    for (k = 512; k <= 65536; k <<= 7 - (k > 512) * 7 + (k > 512) * 1) { if (k > 65536) break;
        t = ms(); f = Open(P("sp"), MODE_NEWFILE); for (i = 0; i < 4 * 1048576 / k; i++) Write(f, big, k); Close(f); t = ms() - t; printf("speed %5d: write %6lu KB/s", k, 4096UL * 1000 / (t ? t : 1));
        t = ms(); f = Open(P("sp"), MODE_OLDFILE); while (Read(f, big, k) > 0) ; Close(f); t = ms() - t; printf(" read %6lu KB/s\n", 4096UL * 1000 / (t ? t : 1)); if (k == 65536) break; }
    f = Open(P("sp"), MODE_OLDFILE); t = ms(); for (i = 0; i < 2000; i++) { Seek(f, (i * 7919UL * 13) & 0x3fffff, OFFSET_BEGINNING); Read(f, big, 16); } printf("2000 seeks: %lu ms\n", ms() - t); Close(f); DeleteFile(P("sp"));
    t = ms(); for (i = 0; i < 1000; i++) { sprintf(path, "many/n%d", i); make(path, 10); } printf("1000 files: make %lu ms", ms() - t);
    t = ms(); for (i = 0; i < 1000; i++) { sprintf(path, "many/n%d", i); UnLock(Lock(P(path), SHARED_LOCK)); } printf(" find %lu ms", ms() - t);
    t = ms(); l = Lock(P("many"), SHARED_LOCK); Examine(l, fib); while (ExNext(l, fib)) ; UnLock(l); printf(" list %lu ms", ms() - t);
    t = ms(); for (i = 0; i < 1000; i++) { sprintf(path, "many/n%d", i); DeleteFile(P(path)); } printf(" delete %lu ms\nfinished\n", ms() - t);
    CloseDevice((void *)tr);
    return 0;
}
