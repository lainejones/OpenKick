/* SPDX-License-Identifier: MPL-2.0 */
/* notereal DRAWER - StartNotify() and LockRecord() on a real disk, as programs use them. Writes only the drawer DRAWER/nr, which it deletes again. */
#include <exec/memory.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/notify.h>
#include <dos/record.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>

static char dir[200], file[220], late[220], sub[220]; static int wrong; static struct MsgPort *mp; static struct NotifyRequest n[4]; static int heard[4];
static void is(const char *s, BOOL ok) { printf("%s %s\n", ok ? "right" : "WRONG", s); if (!ok) wrong++; fflush(stdout); }
static void look(void) { struct NotifyMessage *m; int i; for (i = 0; i < 4; i++) heard[i] = 0; Delay(3); while ((m = (struct NotifyMessage *)GetMsg(mp))) { heard[m->nm_NReq - n]++; ReplyMsg(&m->nm_ExecMessage); } }
static void put(const char *f, const char *t) { BPTR h = Open(f, MODE_NEWFILE); if (h) { Write(h, t, strlen(t)); Close(h); } }
static ULONG now(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static BPTR a, b; static volatile LONG childdone;
static void child(void) { Delay(50); UnLockRecord(a, 0, 100); childdone = 1; }
int main(int c, char **v)
{
    int i; ULONG t; LONG r, e; const char *w[4]; BPTR l;
    if (c < 2) return 20;
    strcpy(dir, v[1]); AddPart(dir, "nr", 200); if ((l = CreateDir(dir))) UnLock(l); strcpy(file, dir); AddPart(file, "file", 220); strcpy(sub, dir); AddPart(sub, "sub", 220); strcpy(late, sub); AddPart(late, "late", 220);
    put(file, "one"); mp = CreateMsgPort(); w[0] = file; w[1] = dir; w[2] = late; w[3] = sub;
    for (i = 0; i < 4; i++) { n[i].nr_Name = (STRPTR)w[i]; n[i].nr_Flags = NRF_SEND_MESSAGE; n[i].nr_stuff.nr_Msg.nr_Port = mp; if (!StartNotify(&n[i])) { printf("WRONG StartNotify %s: %ld\n", w[i], IoErr()); return 20; } }
    look(); is("nothing at the start", !heard[0] && !heard[1]);
    put(file, "two"); look(); is("a file is written: the file and its drawer", heard[0] == 1 && heard[1] == 1 && !heard[2]);
    if ((l = Open(file, MODE_OLDFILE))) Close(l); look(); is("only opened: nobody", !heard[0] && !heard[1]);
    SetComment(file, "x"); look(); is("a comment", heard[0] == 1 && heard[1] == 1);
    if ((l = CreateDir(sub))) UnLock(l); look(); is("a new drawer", heard[1] >= 1 && heard[3] >= 1);
    put(late, "x"); look(); is("a file in the drawer that came later", heard[2] == 1 && heard[3] == 1);
    DeleteFile(late); look(); is("deleted", heard[2] == 1 && heard[3] == 1);
    DeleteFile(sub); look(); is("the drawer deleted", heard[1] == 1 && heard[3] == 1);
    for (i = 0; i < 4; i++) EndNotify(&n[i]);
    put(file, "three"); look(); is("after EndNotify: nobody", !heard[0] && !heard[1]);
    a = Open(file, MODE_OLDFILE); b = Open(file, MODE_OLDFILE);
    is("lock", LockRecord(a, 0, 100, REC_EXCLUSIVE_IMMED, 0)); is("the other one cannot", !LockRecord(b, 50, 10, REC_SHARED_IMMED, 0) && IoErr() == ERROR_LOCK_COLLISION); is("beside it it can", LockRecord(b, 100, 10, REC_EXCLUSIVE_IMMED, 0) && UnLockRecord(b, 100, 10));
    t = now(); r = LockRecord(b, 0, 10, REC_EXCLUSIVE, 100); e = IoErr(); t = now() - t; printf("      waited %ld ticks of 100\n", t); is("waits, and gives up", !r && e == ERROR_LOCK_TIMEOUT && t >= 98 && t < 115);
    CreateNewProcTags(NP_Entry, (ULONG)child, NP_Name, (ULONG)"notereal child", TAG_END); t = now(); r = LockRecord(b, 0, 10, REC_EXCLUSIVE, 300); t = now() - t; printf("      waited %ld ticks, freed after 50\n", t); is("waits, and gets it", r && t >= 48 && t < 70); while (!childdone) Delay(2);
    Close(b); b = Open(file, MODE_OLDFILE); is("closed with a lock: it is free", LockRecord(a, 0, 10, REC_EXCLUSIVE_IMMED, 0)); UnLockRecord(a, 0, 10);
    is("all of it, length ~0", LockRecord(a, 0, ~0, REC_EXCLUSIVE_IMMED, 0) && !LockRecord(b, 100, 1, REC_EXCLUSIVE_IMMED, 0)); UnLockRecord(a, 0, ~0);
    Close(a); Close(b); Delay(5); DeleteFile(file); is("cleaned up", DeleteFile(dir)); printf("%d wrong\n", wrong); return wrong ? 5 : 0;
}
