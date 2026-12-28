/* SPDX-License-Identifier: MPL-2.0 */
/* ramcmp ORIGINAL OURS [ROUNDS [SEED [SUFFIX]]] - two RAM: handlers (module files) side by side as OLDR: and NEWR:, the same packets to both.
 * First a list of fixed cases (printed for the original, with "ours:" where it differs), then ROUNDS random ones. Blocks
 * and dates are compared as far as they can be the same. ORIGINAL may be given twice: checks the test itself. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/dostags.h>
#include <dos/exall.h>
#include <dos/notify.h>
#include <dos/record.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NL 10
#define NF 8
#define BUFS 6000
static struct MsgPort *port[2];
static const char *who[2] = { "orig", "ours" };
static BPTR lk[2][NL];
static struct FileHandle *fh[2][NF];
static UBYTE *buf[2], *src;
static struct FileInfoBlock *fib[2];
static LONG r1[2], r2[2];
static ULONG fails, tests, shown, seed = 1;
static int quiet;
static char bn[8][260] __attribute__((aligned(4)));
static int bni;

static ULONG rnd(ULONG n) { seed = seed * 1103515245UL + 12345; return (seed >> 12) % n; }
static BPTR bstr(const char *s)
{
    char *b = bn[bni++ & 7]; int l = strlen(s);
    if (l > 255) l = 255;
    b[0] = l; memcpy(b + 1, s, l); b[l + 1] = 0;
    return MKBADDR(b);
}
/* is exec's list of free memory still in order? A handler that writes to memory it gave back breaks it */
static int memok(void)
{
    struct MemHeader *h; struct MemChunk *c; int ok = 1;
    Forbid();
    for (h = (void *)((struct List *)((UBYTE *)SysBase + 322))->lh_Head; h->mh_Node.ln_Succ && ok; h = (void *)h->mh_Node.ln_Succ) {
        ULONG sum = 0, last = 0;
        for (c = h->mh_First; c; c = c->mc_Next) {
            if (((ULONG)c & 7) || (APTR)c < h->mh_Lower || (APTR)c >= h->mh_Upper || (ULONG)c < last || c->mc_Bytes > h->mh_Free) { ok = 0; break; }
            sum += c->mc_Bytes; last = (ULONG)c + c->mc_Bytes;
        }
        if (sum != h->mh_Free) ok = 0;
    }
    Permit();
    return ok;
}
static char step[300];
static int nostop, grown;
static jmp_buf out;
static void P(int s, LONG t, LONG a, LONG b, LONG c, LONG d, LONG e)
{
    if (nostop == 2) { printf("  [%s %ld]\n", who[s], t); fflush(stdout); }
    SetIoErr(-77);
    r1[s] = DoPkt(port[s], t, a, b, c, d, e);
    r2[s] = IoErr();
    if (!memok()) { printf("=== MEMORY DAMAGED by %s: packet %ld args %lx %lx %lx %lx, res %ld/%ld, in %s\n", who[s], t, a, b, c, d, r1[s], r2[s], step); fflush(stdout); if (!nostop) longjmp(out, 1); }
}
static void bad(const char *what, const char *arg)
{
    fails++;
    if (shown++ < 60) printf("DIFFERS %s \"%s\": orig %ld/%ld ours %ld/%ld\n", what, arg, r1[0], r2[0], r1[1], r2[1]);
}
/* kind: L a pointer, only zero or not; N the number; B zero or not. The second result counts after a success, too */
static int same(char kind)
{
    if (kind == 'N') { if (r1[0] != r1[1]) return 0; return r2[0] == r2[1]; }
    if (!r1[0] != !r1[1]) return 0;
    if (kind == 'B' && r1[0] && r1[0] != r1[1]) return 0;
    return r2[0] == r2[1];
}
static void chk(char kind, const char *what, const char *arg)
{
    tests++;
    if (!quiet) printf("%-14s \"%s\" %s/%ld", what, arg, kind == 'L' ? (r1[0] ? "ok" : "0") : "", r2[0]);
    if (!quiet && kind != 'L') printf(" res %ld", r1[0]);
    if (!same(kind)) { if (!quiet) printf("   <--"); if (!quiet) printf("\n"); bad(what, arg); }
    else if (!quiet) printf("%s\n", r1[0] && r2[0] != r2[1] ? "   (res2 differs)" : "");
}
static LONG L(int s, int i) { return i < 0 ? 0 : lk[s][i]; }

static void unlock(int i);
static void locate(int i, int d, const char *n, LONG mode)
{
    if (i != d) unlock(i);
    int s; for (s = 0; s < 2; s++) { P(s, ACTION_LOCATE_OBJECT, L(s, d), bstr(n), mode, 0, 0); lk[s][i] = r1[s]; }
    if (r1[0] && r1[1]) {
        struct FileLock *a = BADDR(r1[0]), *b = BADDR(r1[1]);
        if (a->fl_Access != b->fl_Access || (a->fl_Task == port[0]) != (b->fl_Task == port[1]) || !a->fl_Volume != !b->fl_Volume)
            { fails++; printf("lock fields differ: access %ld %ld\n", a->fl_Access, b->fl_Access); }
    }
    chk('L', mode == EXCLUSIVE_LOCK ? "locate-excl" : "locate", n);
}
static void unlock(int i)
{
    int s; if (!lk[0][i] && !lk[1][i]) return;
    for (s = 0; s < 2; s++) { r1[s] = -1; r2[s] = 0; if (lk[s][i]) P(s, ACTION_FREE_LOCK, lk[s][i], 0, 0, 0, 0); lk[s][i] = 0; }
    if (r1[0] != r1[1]) bad("unlock", "");
}
/* both sides must stay in step */
static void sync_lock(int i) { if (!lk[0][i] != !lk[1][i]) unlock(i); }
static void closef(int i);
static void openf(int i, LONG mode, int d, const char *n)
{
    int s;
    closef(i);
    for (s = 0; s < 2; s++) {
        fh[s][i] = AllocDosObject(DOS_FILEHANDLE, NULL);
        fh[s][i]->fh_Type = port[s];
        P(s, mode, MKBADDR(fh[s][i]), L(s, d), bstr(n), 0, 0);
        if (!r1[s]) { FreeDosObject(DOS_FILEHANDLE, fh[s][i]); fh[s][i] = NULL; }
    }
    chk('B', mode == 1004 ? "open-update" : mode == 1005 ? "open-old" : "open-new", n);
}
static void closef(int i)
{
    int s;
    for (s = 0; s < 2; s++) if (fh[s][i]) { P(s, ACTION_END, fh[s][i]->fh_Arg1, 0, 0, 0, 0); FreeDosObject(DOS_FILEHANDLE, fh[s][i]); }
    if (fh[0][i] && fh[1][i]) chk('B', "close", "");
    fh[0][i] = fh[1][i] = NULL;
}
static void sync_file(int i) { if (!fh[0][i] != !fh[1][i]) closef(i); }
static void on2(char kind, LONG t, int d, const char *n, LONG x, const char *what)     /* lock, name packets */
{
    int s; for (s = 0; s < 2; s++) {
        switch (t) {
        case ACTION_SET_PROTECT: case ACTION_SET_OWNER: P(s, t, 0, L(s, d), bstr(n), x, 0); break;
        case ACTION_SET_COMMENT: P(s, t, 0, L(s, d), bstr(n), bstr((const char *)x), 0); break;
        case ACTION_SET_DATE: P(s, t, 0, L(s, d), bstr(n), x, 0); break;
        default: P(s, t, L(s, d), bstr(n), x, 0, 0);
        }
    }
    chk(kind, what, n);
}
static void mkdir_(int i, int d, const char *n)
{
    unlock(i);
    int s; for (s = 0; s < 2; s++) { P(s, ACTION_CREATE_DIR, L(s, d), bstr(n), 0, 0, 0); lk[s][i] = r1[s]; }
    chk('L', "makedir", n);
}
static void rename_(int d, const char *a, int e, const char *b)
{
    int s; static char t[600]; for (s = 0; s < 2; s++) P(s, ACTION_RENAME_OBJECT, L(s, d), bstr(a), L(s, e), bstr(b), 0);
    sprintf(t, "%.200s -> %.200s", a, b); chk('B', "rename", t);
}
static void link_(int d, const char *n, int to, const char *soft)
{
    int s; for (s = 0; s < 2; s++) P(s, ACTION_MAKE_LINK, L(s, d), bstr(n), soft ? (LONG)soft : L(s, to), soft ? LINK_SOFT : LINK_HARD, 0);
    chk('B', soft ? "softlink" : "hardlink", n);
}
static void readlink_(int d, const char *n, LONG size)
{
    int s; for (s = 0; s < 2; s++) { memset(buf[s], 0x55, 300); P(s, ACTION_READ_LINK, L(s, d), (LONG)n, (LONG)buf[s], size, 0); }
    chk('N', "readlink", n);
    if (r1[0] == r1[1] && r1[0] > 0 && strcmp(buf[0], buf[1])) { fails++; printf("readlink text: %s / %s\n", buf[0], buf[1]); }
    else if (!quiet && r1[0] > 0) printf("      is \"%s\"\n", buf[0]);
}
static LONG age(struct DateStamp *d)
{
    struct DateStamp n; DateStamp(&n);
    return (n.ds_Days - d->ds_Days) * 86400 + (n.ds_Minute - d->ds_Minute) * 60 + (n.ds_Tick - d->ds_Tick) / 50;
}
static int fibsame(void)
{
    struct FileInfoBlock *a = fib[0], *b = fib[1]; LONG x = age(&a->fib_Date) - age(&b->fib_Date);
    int nm = 1 + (UBYTE)a->fib_FileName[0];
    if (nm > 32) nm = 32;
    return a->fib_DirEntryType == b->fib_DirEntryType && a->fib_EntryType == b->fib_EntryType && !memcmp(a->fib_FileName, b->fib_FileName, nm)
        && a->fib_Protection == b->fib_Protection && a->fib_Size == b->fib_Size && a->fib_NumBlocks == b->fib_NumBlocks && x > -3 && x < 3
        && !memcmp(a->fib_Comment, b->fib_Comment, 1 + (UBYTE)a->fib_Comment[0]) && a->fib_OwnerUID == b->fib_OwnerUID && a->fib_OwnerGID == b->fib_OwnerGID;
}
static void fibshow(int s)
{
    struct FileInfoBlock *f = fib[s]; UBYTE *n = f->fib_FileName, *c = f->fib_Comment;
    printf("      %s: type %ld/%ld name(%d) \"%.*s\" prot %lx size %ld blocks %ld comment \"%.*s\" own %d.%d age %ld\n", who[s], f->fib_DirEntryType, f->fib_EntryType,
        n[0], n[0], n + 1, f->fib_Protection, f->fib_Size, f->fib_NumBlocks, c[0], c + 1, f->fib_OwnerUID, f->fib_OwnerGID, age(&f->fib_Date));
}
static void cmpfib(const char *what)
{
    if (r1[0] && r1[1]) {
        if (!fibsame()) { fails++; if (shown++ < 60) { printf("DIFFERS fib after %s\n", what); fibshow(0); fibshow(1); } }
        else if (!quiet) fibshow(0);
    }
}
static void exam(int i)
{
    int s; for (s = 0; s < 2; s++) { memset(fib[s], 0, sizeof(*fib[s])); P(s, ACTION_EXAMINE_OBJECT, L(s, i), MKBADDR(fib[s]), 0, 0, 0); }
    chk('B', "examine", ""); cmpfib("examine");
}
static int exnext(int i)
{
    int s; for (s = 0; s < 2; s++) P(s, ACTION_EXAMINE_NEXT, L(s, i), MKBADDR(fib[s]), 0, 0, 0);
    chk('B', "exnext", ""); cmpfib("exnext");
    return r1[0] && r1[1];
}
static void examfh(int i)
{
    if (!fh[0][i] || !fh[1][i]) return;
    int s; for (s = 0; s < 2; s++) { memset(fib[s], 0, sizeof(*fib[s])); P(s, ACTION_EXAMINE_FH, fh[s][i]->fh_Arg1, MKBADDR(fib[s]), 0, 0, 0); }
    chk('B', "examine-fh", ""); cmpfib("examine-fh");
}
static void rd(int i, LONG n)
{
    if (!fh[0][i] || !fh[1][i]) return;
    int s; char t[24]; for (s = 0; s < 2; s++) { memset(buf[s], 0x55, BUFS); P(s, ACTION_READ, fh[s][i]->fh_Arg1, (LONG)buf[s], n, 0, 0); }
    sprintf(t, "%ld", n); chk('N', "read", t);
    if (!grown && memcmp(buf[0], buf[1], BUFS)) { fails++; if (shown++ < 60) printf("DIFFERS data read\n"); }
}
static void wr(int i, LONG n)
{
    if (!fh[0][i] || !fh[1][i]) return;
    int s, k; char t[24]; for (k = 0; k < n && k < BUFS; k++) src[k] = rnd(256);
    for (s = 0; s < 2; s++) P(s, ACTION_WRITE, fh[s][i]->fh_Arg1, (LONG)src, n, 0, 0);
    sprintf(t, "%ld", n); chk('N', "write", t);
}
static void sk(int i, LONG pos, LONG mode, LONG t)
{
    if (!fh[0][i] || !fh[1][i]) return;
    int s; char x[40]; for (s = 0; s < 2; s++) P(s, t, fh[s][i]->fh_Arg1, pos, mode, 0, 0);
    sprintf(x, "%ld mode %ld", pos, mode); chk('N', t == ACTION_SEEK ? "seek" : "setsize", x);
}
static void fhl(int l, int i, LONG t, const char *what)
{
    if (!fh[0][i] || !fh[1][i]) return;
    unlock(l);
    int s; for (s = 0; s < 2; s++) { P(s, t, fh[s][i]->fh_Arg1, 0, 0, 0, 0); lk[s][l] = r1[s]; }
    chk('L', what, "");
}
static void ll(char kind, int l, int i, LONG t, LONG a2, const char *what)            /* lock in, lock out in l (or -1) */
{
    if (l >= 0 && l != i) unlock(l);
    int s; for (s = 0; s < 2; s++) { P(s, t, L(s, i), a2, 0, 0, 0); if (l >= 0) lk[s][l] = r1[s]; }
    chk(kind, what, "");
}
static void samelock(int a, int b)
{
    int s; for (s = 0; s < 2; s++) P(s, ACTION_SAME_LOCK, L(s, a), L(s, b), 0, 0, 0);
    chk('N', "samelock", "");
}
static void exall(int i, LONG size, LONG type)
{
    int s, n[2] = { 0, 0 }; char *names[2]; char t[32]; struct ExAllControl *ec[2];
    names[0] = AllocVec(8000, MEMF_CLEAR); names[1] = AllocVec(8000, MEMF_CLEAR);
    for (s = 0; s < 2; s++) {
        int calls = 0; char *o = names[s];
        ec[s] = AllocDosObject(DOS_EXALLCONTROL, NULL);
        do {
            struct ExAllData *d = (void *)buf[s];
            P(s, ACTION_EXAMINE_ALL, L(s, i), (LONG)buf[s], size, type, (LONG)ec[s]);
            if (!r1[s] && r2[s] != ERROR_NO_MORE_ENTRIES) break;
            if (ec[s]->eac_Entries) for (; d && o < names[s] + 7600; d = d->ed_Next) {
                n[s]++;
                o += sprintf(o, "%s", d->ed_Name);
                if (type >= ED_TYPE) o += sprintf(o, ",%ld", d->ed_Type);
                if (type >= ED_SIZE) o += sprintf(o, ",%ld", d->ed_Size);
                if (type >= ED_PROTECTION) o += sprintf(o, ",%lx", d->ed_Prot);
                if (type >= ED_COMMENT) o += sprintf(o, ",%s", d->ed_Comment ? (char *)d->ed_Comment : "(null)");
                *o++ = ' '; *o = 0;
            }
        } while (r1[s] && ++calls < 200);
        o += sprintf(o, "[key %s]", ec[s]->eac_LastKey ? "set" : "0");
        FreeDosObject(DOS_EXALLCONTROL, ec[s]);
    }
    sprintf(t, "size %ld type %ld", size, type); chk('B', "exall", t);
    if (strcmp(names[0], names[1])) { fails++; if (shown++ < 60) printf("DIFFERS exall %s\n  orig %d %s\n  ours %d %s\n", t, n[0], names[0], n[1], names[1]); }
    else if (!quiet) printf("      %d: %s\n", n[0], names[0]);
    FreeVec(names[0]); FreeVec(names[1]);
}
static void info(void)
{
    struct InfoData *id = (void *)AllocVec(2 * sizeof(*id) + 8, MEMF_CLEAR); int s;
    for (s = 0; s < 2; s++) P(s, ACTION_DISK_INFO, MKBADDR(id + s), 0, 0, 0, 0);
    chk('B', "disk-info", "");
    for (s = 0; s < 2; s++) printf("      %s: err %ld unit %ld state %ld blocks %ld used %ld bytes %ld type %08lx vol %s inuse %ld\n", who[s], id[s].id_NumSoftErrors, id[s].id_UnitNumber,
        id[s].id_DiskState, id[s].id_NumBlocks, id[s].id_NumBlocksUsed, id[s].id_BytesPerBlock, id[s].id_DiskType, id[s].id_VolumeNode ? "set" : "0", id[s].id_InUse);
    FreeVec(id);
}
static void raw(char kind, LONG t, LONG a, LONG b, LONG c, LONG d, const char *what)
{
    int s; for (s = 0; s < 2; s++) P(s, t, a, b, c, d, 0);
    chk(kind, what, "");
}

/* the whole tree of both, step by step */
static void walk(int depth, int i)
{
    if (depth > 6) return;
    exam(i);
    if (!r1[0] || !r1[1] || fib[0]->fib_DirEntryType < 0) return;
    while (exnext(i)) {
        struct FileInfoBlock keep[2]; char n[40]; int l;
        if (fib[0]->fib_DirEntryType == ST_USERDIR) {
            for (l = 0; l < NL; l++) if (!lk[0][l] && !lk[1][l]) break;
            if (l == NL) continue;
            keep[0] = *fib[0]; keep[1] = *fib[1];
            memcpy(n, fib[0]->fib_FileName + 1, 31); n[(UBYTE)fib[0]->fib_FileName[0]] = 0;
            locate(l, i, n, SHARED_LOCK);
            if (lk[0][l] && lk[1][l]) walk(depth + 1, l);
            unlock(l);
            *fib[0] = keep[0]; *fib[1] = keep[1];
        }
    }
}

static BOOL start(int s, const char *file, const char *name)
{
    struct DeviceNode *d; BPTR seg = LoadSeg((STRPTR)file); struct DevProc *dp; char t[20];
    if (!seg) { printf("no %s\n", file); return FALSE; }
    d = (struct DeviceNode *)MakeDosEntry((STRPTR)name, DLT_DEVICE);
    d->dn_StackSize = 1200; d->dn_Priority = 10; d->dn_SegList = seg; d->dn_GlobalVec = -1;
    AddDosEntry((struct DosList *)d);
    sprintf(t, "%s:", name);
    dp = GetDeviceProc(t, NULL);
    if (!dp) { printf("%s does not start (%ld)\n", file, IoErr()); return FALSE; }
    port[s] = dp->dvp_Port;
    FreeDeviceProc(dp);
    return TRUE;
}
static void cleanup(void) { int i; for (i = 0; i < NF; i++) closef(i); for (i = 0; i < NL; i++) unlock(i); }
#define SEC(x) (DateStamp(&secd), printf("--- %s (at %ld.%02ld)\n", x, secd.ds_Minute * 60 + secd.ds_Tick / 50, secd.ds_Tick % 50 * 2), fflush(stdout))
static struct DateStamp secd;
static char dev[2][20] = { "OLDR", "NEWR" };

static void put(const char *n, LONG size) { int q = quiet; openf(NF - 1, 1006, -1, n); if (fh[0][NF - 1] && fh[1][NF - 1] && size) wr(NF - 1, size); closef(NF - 1); quiet = q; }

static void errors(void)
{
    SEC("two on one file"); openf(0, 1004, -1, "two"); wr(0, 100); openf(1, 1004, -1, "two"); sk(1, 60, -1, ACTION_SEEK); sk(0, 20, -1, ACTION_SET_FILE_SIZE); sk(0, 0, 0, ACTION_SEEK); sk(1, 0, 0, ACTION_SEEK); examfh(0); rd(0, 10); rd(1, 10);
    sk(1, 10, -1, ACTION_SEEK); sk(0, 20, -1, ACTION_SET_FILE_SIZE); sk(0, 0, 0, ACTION_SEEK); examfh(1); sk(0, 5, -1, ACTION_SEEK); sk(1, 15, -1, ACTION_SET_FILE_SIZE); sk(1, 0, 0, ACTION_SEEK); sk(0, 15, -1, ACTION_SEEK); sk(1, -10, 1, ACTION_SET_FILE_SIZE); sk(1, 0, 0, ACTION_SEEK); sk(0, 0, 0, ACTION_SEEK); examfh(1); closef(0); closef(1);
    SEC("archive bit of a drawer"); mkdir_(0, -1, "aD"); unlock(0); put("aD/x", 9); put("aD/z", 9); mkdir_(0, -1, "aD/s"); unlock(0);
#define AD(x) on2('B', ACTION_SET_PROTECT, -1, "aD", 0x1f, "protect"); x; locate(1, -1, "aD", SHARED_LOCK); exam(1); unlock(1);
#define AF(t, x) AD(openf(0, t, -1, "aD/x"); x; closef(0))
    AD(openf(0, 1006, -1, "aD")) AD(openf(0, 1005, -1, "aD")) AD(openf(0, 1004, -1, "aD")) AD(mkdir_(0, -1, "aD")) AD(on2('B', ACTION_DELETE_OBJECT, -1, "aD", 0, "delete")) AD(rename_(-1, "aD", -1, "AD")) AD(rename_(-1, "aD", -1, "aD"))
    AD(rename_(-1, "aD", -1, "aD/q")) AD(rename_(-1, "aD", -1, "aE"); rename_(-1, "aE", -1, "aD")) AD(rename_(-1, "aD", -1, "two")) AD(on2('B', ACTION_SET_COMMENT, -1, "aD", (LONG)"c", "comment"))
    AD(locate(0, -1, "aD", EXCLUSIVE_LOCK); unlock(0)) AD(mkdir_(0, -1, "aD/t"); unlock(0)) AD(on2('B', ACTION_DELETE_OBJECT, -1, "aD/t", 0, "delete")) AD(rename_(-1, "aD/z", -1, "aD/y")) AD(rename_(-1, "aD/y", -1, "az")) AD(rename_(-1, "az", -1, "aD/z"))
    AD(rename_(-1, "two", -1, "aD")) AD(rename_(-1, "aD/s", -1, "aD")) mkdir_(0, -1, "aF"); unlock(0); AD(rename_(-1, "aF", -1, "aD")) AD(rename_(-1, "aF", -1, "aD/")) AD(link_(-1, "aD", 0, "x")) AD(locate(0, -1, "aF", SHARED_LOCK); link_(-1, "aD", 0, NULL); unlock(0))
    AD(locate(0, -1, "aD", EXCLUSIVE_LOCK); rename_(-1, "aF", -1, "aD"); unlock(0)) AD(locate(0, -1, "aD", EXCLUSIVE_LOCK); locate(2, 0, "", SHARED_LOCK); unlock(0)) AD(locate(0, -1, "aD", EXCLUSIVE_LOCK); openf(0, 1004, -1, "aD"); mkdir_(2, -1, "aD"); on2('B', ACTION_DELETE_OBJECT, -1, "aD", 0, "delete"); unlock(0))
#define PB(v) on2('B', ACTION_SET_PROTECT, -1, "aD", v, "protect")
#define LX(n) locate(1, -1, n, SHARED_LOCK); exam(1); unlock(1)
    AD(PB(0); locate(0, -1, "aD", EXCLUSIVE_LOCK); PB(0x1f); unlock(0)) AD(PB(0); locate(0, -1, "aD", SHARED_LOCK); PB(0x1f); unlock(0)) AD(locate(0, -1, "aD", EXCLUSIVE_LOCK); on2('B', ACTION_SET_COMMENT, -1, "aD", (LONG)"d", "comment"); unlock(0))
    AD(locate(0, -1, "aD", EXCLUSIVE_LOCK); mkdir_(2, 0, "in"); unlock(2); on2('B', ACTION_DELETE_OBJECT, 0, "in", 0, "delete"); unlock(0)) AD(locate(0, -1, "aD", EXCLUSIVE_LOCK); openf(0, 1006, 0, "in"); wr(0, 1); closef(0); on2('B', ACTION_DELETE_OBJECT, 0, "in", 0, "delete"); unlock(0))
    mkdir_(0, -1, "aG"); on2('B', ACTION_SET_PROTECT, -1, "aG", 0x1f, "protect"); unlock(0); LX("aG"); on2('B', ACTION_SET_PROTECT, -1, "aG", 0, "protect"); on2('B', ACTION_DELETE_OBJECT, -1, "aG", 0, "delete");
    { static struct DateStamp ds = { 4000, 5, 6 };
    mkdir_(0, -1, "aG"); on2('B', ACTION_SET_DATE, -1, "aG", (LONG)&ds, "date"); unlock(0); LX("aG"); on2('B', ACTION_DELETE_OBJECT, -1, "aG", 0, "delete"); }
    mkdir_(0, -1, "aG"); on2('B', ACTION_SET_PROTECT, 0, "", 0x1f, "protect"); exam(0); unlock(0); LX("aG"); on2('B', ACTION_SET_PROTECT, -1, "aG", 0x10, "protect"); LX("aG"); on2('B', ACTION_DELETE_OBJECT, -1, "aG", 0, "delete");
    AD(rename_(-1, "aD/s", -1, "as")) AD(rename_(-1, "as", -1, "aD/s")) AF(1004, wr(0, 0)) AF(1004, wr(0, 5)) AF(1005, wr(0, 5)) AF(1004, sk(0, 20, -1, ACTION_SET_FILE_SIZE)) AF(1005, rd(0, 3)) AF(1006, wr(0, 5)) AF(1006, rd(0, 0)) AF(1004, rd(0, 0))
    AD(openf(0, 1004, -1, "aD/new"); closef(0)) AD(openf(0, 1005, -1, "aD/no")) AD(on2('B', ACTION_DELETE_OBJECT, -1, "aD/no", 0, "delete")) AD(on2('B', ACTION_SET_PROTECT, -1, "aD/x", 0, "protect")) AD(on2('B', ACTION_SET_COMMENT, -1, "aD/x", (LONG)"c", "comment")) AD(link_(-1, "aD/l", 0, "x"))
    AD(locate(0, -1, "aD", SHARED_LOCK); link_(-1, "alnk", 0, NULL); unlock(0)) AD(on2('B', ACTION_DELETE_OBJECT, -1, "alnk", 0, "delete")) AD(locate(0, -1, "aD", SHARED_LOCK); openf(1, 1006, 0, "k"); wr(1, 1); closef(1); mkdir_(2, 0, "m"); unlock(2); unlock(0))
    SEC("rename to no name"); mkdir_(0, -1, "rn"); unlock(0); mkdir_(0, -1, "rm"); unlock(0); put("rf", 1); rename_(-1, "rn", -1, "rn/"); rename_(-1, "rn", -1, "rm/"); rename_(-1, "rf", -1, "rm/"); rename_(-1, "rn", -1, "");
    locate(0, -1, "rm", EXCLUSIVE_LOCK); rename_(-1, "rn", 0, ""); rename_(-1, "rn", -1, "rm/"); rename_(-1, "rf", 0, ""); rename_(-1, "rn", 0, "in"); rename_(0, "in", -1, "rn"); rename_(-1, "rm", 0, ""); unlock(0);
    locate(0, -1, "rm", SHARED_LOCK); rename_(-1, "rn", 0, ""); rename_(-1, "rm", 0, ""); rename_(-1, "rm", 0, "x"); unlock(0); mkdir_(0, -1, "rm/d"); rename_(-1, "rm", 0, ""); rename_(-1, "rm", -1, "rm/d/"); rename_(-1, "rm", 0, "y"); unlock(0);
    SEC("which error first"); if (nostop) nostop = 2;
    mkdir_(0, -1, "we"); put("we/f", 1); on2('B', ACTION_DELETE_OBJECT, -1, "we", 0, "delete full+locked"); rename_(0, "", -1, "x"); rename_(-1, "we/", -1, "x"); rename_(-1, "two", -1, "we/f/x"); rename_(-1, "two", -1, "we/f");
    unlock(0); on2('B', ACTION_SET_PROTECT, -1, "we", 1, "protect"); on2('B', ACTION_DELETE_OBJECT, -1, "we", 0, "delete full+protected"); on2('B', ACTION_SET_PROTECT, -1, "we", 0, "protect");
    locate(1, -1, "we/f", EXCLUSIVE_LOCK); on2('B', ACTION_DELETE_OBJECT, -1, "we/f", 0, "delete locked"); rename_(-1, "we/f", -1, "two"); rename_(-1, "we/f", -1, "no/two"); rename_(-1, "we/f", -1, "two/x"); rename_(-1, "we/f", -1, "we/"); rename_(-1, "nope", -1, "no/x"); unlock(1);
    /* Not here, because 3.1 dies some packets later: anything relative to a lock on a FILE. Its answers are ours: makedir "" 210, "x" 212;
     * open "" ok, new "x" 212; rename to "" or "x" 212, from "" 212; delete "/f/" 202. A locked and protected file: delete says 222 */
}

static void fixed(void)
{
    int i; static struct DateStamp ds = { 5000, 600, 100 }; static UBYTE big[] = "a_name_that_is_longer_than_thirty_characters";
    SEC("root"); exam(-1); locate(0, -1, "", SHARED_LOCK); exam(0); exnext(0); ll('L', 1, 0, ACTION_PARENT, 0, "parent of root"); unlock(1);
    ll('L', 1, 0, ACTION_COPY_DIR, 0, "duplock"); samelock(0, 1); unlock(1); ll('L', 1, -1, ACTION_COPY_DIR, 0, "duplock 0"); unlock(1); samelock(0, -1);
    locate(1, -1, "", EXCLUSIVE_LOCK); unlock(1); unlock(0); locate(1, -1, "", EXCLUSIVE_LOCK); unlock(1);
    raw('N', ACTION_IS_FILESYSTEM, 0, 0, 0, 0, "is-filesystem"); raw('L', ACTION_CURRENT_VOLUME, 0, 0, 0, 0, "current-volume"); info();
    SEC("files"); openf(0, 1005, -1, "none"); openf(0, 1006, -1, "f1"); openf(1, 1005, -1, "f1"); openf(1, 1006, -1, "f1"); openf(1, 1004, -1, "f1"); locate(0, -1, "f1", SHARED_LOCK);
    examfh(0); wr(0, 10); examfh(0); sk(0, 0, 0, ACTION_SEEK); sk(0, -4, 0, ACTION_SEEK); rd(0, 2); rd(0, 100); rd(0, 5); rd(0, 0); rd(0, -1); sk(0, -1, -1, ACTION_SEEK); sk(0, 11, -1, ACTION_SEEK);
    sk(0, 1, 1, ACTION_SEEK); sk(0, -3, 1, ACTION_SEEK); sk(0, 0, 5, ACTION_SEEK); sk(0, 3, -1, ACTION_SET_FILE_SIZE); examfh(0); sk(0, 0, 0, ACTION_SEEK); sk(0, 100, -1, ACTION_SET_FILE_SIZE); sk(0, 0, 0, ACTION_SEEK); examfh(0);
    sk(0, 5, 0, ACTION_SET_FILE_SIZE); sk(0, 5, 1, ACTION_SET_FILE_SIZE); sk(0, -500, 1, ACTION_SET_FILE_SIZE); examfh(0); wr(0, -5); wr(0, 0);
    on2('B', ACTION_DELETE_OBJECT, -1, "f1", 0, "delete open"); fhl(1, 0, ACTION_COPY_DIR_FH, "duplock-fh"); fhl(2, 0, ACTION_PARENT_FH, "parent-fh"); exam(1); exam(2); unlock(1); unlock(2);
    closef(0);
    openf(0, 1005, -1, "f1"); openf(1, 1005, -1, "F1"); openf(2, 1004, -1, "f1"); wr(0, 4); on2('B', ACTION_SET_PROTECT, -1, "f1", 15, "protect open"); closef(0); closef(1); closef(2);
    openf(0, 1005, -1, "f1"); openf(0, 1004, -1, "f1"); openf(0, 1006, -1, "f1"); on2('B', ACTION_DELETE_OBJECT, -1, "f1", 0, "delete protected"); rename_(-1, "f1", -1, "f2"); rename_(-1, "f2", -1, "f1");
    on2('B', ACTION_SET_PROTECT, -1, "f1", 0x12345670, "protect"); locate(0, -1, "f1", SHARED_LOCK); exam(0);
    openf(0, 1005, -1, "f1"); closef(0); openf(0, 1006, -1, "f1"); unlock(0);
    openf(1, 1006, -1, "f1"); wr(1, 5); closef(1); locate(0, -1, "f1", SHARED_LOCK); exam(0); unlock(0);
    openf(0, 1004, -1, "new4"); wr(0, 3); fhl(1, 0, ACTION_COPY_DIR_FH, "dup of update"); exam(1); unlock(1); closef(0);
    SEC("one lock, other uses"); locate(0, -1, "f1", SHARED_LOCK); locate(1, -1, "f1", EXCLUSIVE_LOCK); openf(0, 1006, -1, "f1"); openf(0, 1004, -1, "f1"); closef(0); on2('B', ACTION_DELETE_OBJECT, -1, "f1", 0, "delete locked"); rename_(-1, "f1", -1, "f3"); rename_(-1, "f3", -1, "f1");
    { int s; for (s = 0; s < 2; s++) P(s, ACTION_CHANGE_MODE, CHANGE_LOCK, lk[s][0], EXCLUSIVE_LOCK, 0, 0); chk('B', "changemode excl", ""); }
    locate(1, -1, "f1", SHARED_LOCK); unlock(1); { int s; for (s = 0; s < 2; s++) P(s, ACTION_CHANGE_MODE, CHANGE_LOCK, lk[s][0], SHARED_LOCK, 0, 0); chk('B', "changemode shared", ""); }
    locate(1, -1, "f1", SHARED_LOCK); { int s; for (s = 0; s < 2; s++) P(s, ACTION_CHANGE_MODE, CHANGE_LOCK, lk[s][0], EXCLUSIVE_LOCK, 0, 0); chk('B', "changemode excl, 2 locks", ""); } unlock(1);
    { int s; for (s = 0; s < 2; s++) P(s, ACTION_CHANGE_MODE, 7, lk[s][0], EXCLUSIVE_LOCK, 0, 0); chk('B', "changemode type 7", ""); }
    openf(0, 1005, -1, "f1"); if (fh[0][0] && fh[1][0]) { int s; unlock(0); for (s = 0; s < 2; s++) P(s, ACTION_CHANGE_MODE, CHANGE_FH, MKBADDR(fh[s][0]), MODE_NEWFILE, 0, 0); chk('B', "changemode fh 1006", ""); openf(1, 1005, -1, "f1"); closef(1);
        for (s = 0; s < 2; s++) P(s, ACTION_CHANGE_MODE, CHANGE_FH, MKBADDR(fh[s][0]), MODE_OLDFILE, 0, 0); chk('B', "changemode fh 1005", ""); }
    if (fh[0][0] && fh[1][0]) { int s; for (s = 0; s < 2; s++) { P(s, ACTION_FH_FROM_LOCK, MKBADDR(fh[s][0]), 0, 0, 0, 0); } chk('B', "fh-from-lock 0", ""); } closef(0); unlock(0);
    locate(0, -1, "f1", SHARED_LOCK); { int s; for (s = 0; s < 2; s++) { fh[s][0] = AllocDosObject(DOS_FILEHANDLE, NULL); P(s, ACTION_FH_FROM_LOCK, MKBADDR(fh[s][0]), lk[s][0], 0, 0, 0); if (!r1[s]) { FreeDosObject(DOS_FILEHANDLE, fh[s][0]); fh[s][0] = 0; } else lk[s][0] = 0; } chk('B', "fh-from-lock", ""); }
    if (fh[0][0] && fh[1][0]) { rd(0, 20); wr(0, 2); } closef(0); unlock(0);
    SEC("drawers"); mkdir_(0, -1, "d1"); exam(0); mkdir_(1, -1, "d1"); mkdir_(1, -1, "f1"); locate(1, -1, "d1", SHARED_LOCK); unlock(1); unlock(0); locate(1, -1, "d1", EXCLUSIVE_LOCK); unlock(1);
    openf(0, 1005, -1, "d1"); openf(0, 1006, -1, "d1"); openf(0, 1004, -1, "d1"); openf(0, 1005, -1, ""); openf(0, 1006, -1, ""); mkdir_(0, -1, "d1/d2"); mkdir_(1, 0, "d3"); unlock(1); ll('L', 1, 0, ACTION_PARENT, 0, "parent"); exam(1); unlock(1);
    mkdir_(1, -1, "no/d"); mkdir_(1, -1, "f1/d"); mkdir_(1, -1, ""); mkdir_(1, -1, "d1/"); mkdir_(1, -1, "x1/"); unlock(1); locate(1, -1, "x1", SHARED_LOCK); unlock(1);
    on2('B', ACTION_DELETE_OBJECT, -1, "d1", 0, "delete full"); on2('B', ACTION_DELETE_OBJECT, -1, "d1/d2/d3", 0, "delete empty"); on2('B', ACTION_DELETE_OBJECT, -1, "d1/d2", 0, "delete locked dir"); on2('B', ACTION_DELETE_OBJECT, -1, "", 0, "delete root"); on2('B', ACTION_DELETE_OBJECT, -1, "nope", 0, "delete missing");
    on2('B', ACTION_DELETE_OBJECT, 0, "", 0, "delete by lock"); unlock(0);
    SEC("paths"); mkdir_(0, -1, "d1/p"); put("d1/p/file", 700); for (i = 0; i < 24; i++) { static const char *const p[] = { "d1/p/file", "d1//d1", "/", "//", "file", "/p/file", ":f1", "x:f1", "Ram Disk:f1", "f1/", "f1//f1", "d1/p/", "d1/p//", "d1/p//p", "D1/P/FILE", "file/", "file/x", "file//file", "nix/", "nix/x", "nix//f1", "f1/x", "a:b:f1", "/p" };
        locate(1, i % 2 && i > 3 ? 0 : i == 4 || i == 5 || i == 14 || i == 23 ? 0 : -1, p[i], SHARED_LOCK); if (r1[0] && r1[1]) exam(1); unlock(1); }
    for (i = 0; i < 4; i++) { static const char *const p[] = { "/", "//", "///", "////" }; locate(1, 0, p[i], SHARED_LOCK); if (r1[0] && r1[1]) exam(1); unlock(1); }
    SEC("names"); put(big, 5); locate(1, -1, big, SHARED_LOCK); if (lk[0][1] && lk[1][1]) exam(1); unlock(1); big[30] = 0; locate(1, -1, big, SHARED_LOCK); unlock(1); big[30] = 'Z'; locate(1, -1, big, SHARED_LOCK); unlock(1); mkdir_(1, -1, big); unlock(1); on2('B', ACTION_DELETE_OBJECT, -1, big, 0, "delete long");
    put("\xe9t\xe9", 1); locate(1, -1, "\xc9T\xc9", SHARED_LOCK); unlock(1); put("a?b#c", 1); locate(1, -1, "A?B#C", SHARED_LOCK); unlock(1); put("\xf7", 1); locate(1, -1, "\xd7", SHARED_LOCK); unlock(1); put("\xff", 1); locate(1, -1, "\xdf", SHARED_LOCK); unlock(1); put("tab\tname", 1); put(" ", 1); put("a:", 1); put("a:q", 1); put("semi;", 1);
    locate(1, -1, "q", SHARED_LOCK); unlock(1);
    SEC("rename"); rename_(-1, "f1", -1, "F1"); locate(1, -1, "f1", SHARED_LOCK); exam(1); unlock(1); rename_(-1, "f1", -1, "f1"); rename_(-1, "f1", -1, "new4"); rename_(-1, "nope", -1, "zz"); rename_(-1, "d1", -1, "d1/p/in"); rename_(-1, "d1", -1, "d1/in"); rename_(-1, "f1", -1, "no/x"); rename_(-1, "f1", -1, "d1/moved"); rename_(-1, "d1/moved", -1, "f1"); rename_(-1, "f1", 0, "here"); rename_(0, "here", -1, "f1"); rename_(-1, "", -1, "root"); rename_(-1, "f1", -1, ""); rename_(-1, "f1", -1, "d1"); rename_(-1, "f1", -1, "d1/"); rename_(-1, "f1", -1, big);
    rename_(-1, big, -1, "f1"); rename_(-1, "d1/p", -1, "p2"); ll('L', 1, 0, ACTION_PARENT, 0, "parent of moved"); exam(1); unlock(1); rename_(-1, "p2", -1, "d1/p"); put("ro", 3); on2('B', ACTION_SET_PROTECT, -1, "ro", 1, "protect d"); rename_(-1, "ro", -1, "ro2"); on2('B', ACTION_DELETE_OBJECT, -1, "ro2", 0, "delete d-prot");
    on2('B', ACTION_SET_PROTECT, -1, "ro2", 4, "protect w"); openf(0, 1006, -1, "ro2"); closef(0); openf(0, 1004, -1, "ro2"); if (fh[0][0] && fh[1][0]) wr(0, 2); closef(0); openf(0, 1005, -1, "ro2"); if (fh[0][0] && fh[1][0]) wr(0, 2); closef(0); on2('B', ACTION_SET_PROTECT, -1, "ro2", 8, "protect r"); openf(0, 1005, -1, "ro2"); closef(0); on2('B', ACTION_SET_PROTECT, -1, "ro2", 0x10, "protect a"); openf(0, 1005, -1, "ro2"); if (fh[0][0] && fh[1][0]) wr(0, 2); closef(0); locate(1, -1, "ro2", SHARED_LOCK); exam(1); unlock(1);
    SEC("facts"); on2('B', ACTION_SET_COMMENT, -1, "f1", (LONG)"a comment", "comment"); on2('B', ACTION_SET_DATE, -1, "f1", (LONG)&ds, "date"); on2('B', ACTION_SET_OWNER, -1, "f1", 0x00050007, "owner"); locate(1, -1, "f1", SHARED_LOCK); exam(1); unlock(1);
    on2('B', ACTION_SET_COMMENT, -1, "f1", (LONG)"0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789", "comment 100"); locate(1, -1, "f1", SHARED_LOCK); exam(1); unlock(1);
    on2('B', ACTION_SET_COMMENT, -1, "", (LONG)"root", "comment root"); on2('B', ACTION_SET_PROTECT, -1, "", 5, "protect root"); on2('B', ACTION_SET_DATE, -1, "", (LONG)&ds, "date root"); exam(-1); on2('B', ACTION_SET_PROTECT, -1, "", 0, "protect root"); on2('B', ACTION_SET_COMMENT, -1, "nope", (LONG)"x", "comment missing"); on2('B', ACTION_SET_COMMENT, -1, "d1", (LONG)"drawer", "comment"); locate(1, -1, "d1", SHARED_LOCK); exam(1); unlock(1);
    on2('B', ACTION_SET_DATE, -1, "f1", (LONG)&ds, "date"); openf(0, 1005, -1, "f1"); wr(0, 1); closef(0); locate(1, -1, "f1", SHARED_LOCK); exam(1); unlock(1);
    SEC("archive bit"); put("ar", 9);
#define AR(x) on2('B', ACTION_SET_PROTECT, -1, "ar", 0x10, "protect"); x; locate(1, -1, "ar", SHARED_LOCK); exam(1); unlock(1);
    AR(on2('B', ACTION_SET_COMMENT, -1, "ar", (LONG)"c", "comment")) AR(on2('B', ACTION_SET_DATE, -1, "ar", (LONG)&ds, "date")) AR(rename_(-1, "ar", -1, "AR"))
    AR(openf(0, 1005, -1, "ar"); closef(0)) AR(openf(0, 1004, -1, "ar"); closef(0)) AR(openf(0, 1004, -1, "ar"); wr(0, 0); closef(0)) AR(openf(0, 1004, -1, "ar"); sk(0, 0, 1, ACTION_SET_FILE_SIZE); closef(0))
    AR(openf(0, 1004, -1, "ar"); sk(0, 3, -1, ACTION_SET_FILE_SIZE); closef(0)) AR(openf(0, 1005, -1, "ar"); on2('B', ACTION_SET_PROTECT, -1, "ar", 0x10, "protect"); wr(0, 1); on2('B', ACTION_SET_PROTECT, -1, "ar", 0x10, "protect"); wr(0, 1); examfh(0); closef(0))
    AR(openf(0, 1005, -1, "ar"); wr(0, 1); on2('B', ACTION_SET_PROTECT, -1, "ar", 0x10, "protect"); closef(0)) AR(openf(0, 1006, -1, "aR"); on2('B', ACTION_SET_PROTECT, -1, "ar", 0x10, "protect"); closef(0))
    AR(openf(0, 1005, -1, "ar"); rd(0, 1); closef(0)) 
#define DT(x) on2('B', ACTION_SET_DATE, -1, "ar", (LONG)&ds, "date"); on2('B', ACTION_SET_PROTECT, -1, "ar", 0x10, "protect"); x; examfh(0); on2('B', ACTION_SET_DATE, -1, "ar", (LONG)&ds, "date"); closef(0); locate(1, -1, "ar", SHARED_LOCK); exam(1); unlock(1);
    DT(openf(0, 1005, -1, "ar"); wr(0, 1)) DT(openf(0, 1004, -1, "ar"); sk(0, 5, -1, ACTION_SET_FILE_SIZE)) DT(openf(0, 1006, -1, "ar")) DT(openf(0, 1005, -1, "ar"))
    on2('B', ACTION_SET_DATE, -1, "d1", (LONG)&ds, "date"); openf(0, 1006, -1, "d1/dd"); closef(0); locate(1, -1, "d1", SHARED_LOCK); exam(1); unlock(1); on2('B', ACTION_SET_DATE, -1, "d1", (LONG)&ds, "date"); openf(0, 1005, -1, "d1/dd"); wr(0, 1); closef(0); locate(1, -1, "d1", SHARED_LOCK); exam(1); unlock(1);
    on2('B', ACTION_SET_DATE, -1, "d1", (LONG)&ds, "date"); openf(0, 1006, -1, "d1/dd"); closef(0); locate(1, -1, "d1", SHARED_LOCK); exam(1); unlock(1); on2('B', ACTION_SET_DATE, -1, "d1", (LONG)&ds, "date"); rename_(-1, "d1/dd", -1, "d1/de"); locate(1, -1, "d1", SHARED_LOCK); exam(1); unlock(1);
    on2('B', ACTION_SET_DATE, -1, "d1", (LONG)&ds, "date"); on2('B', ACTION_SET_PROTECT, -1, "d1/de", 0, "protect"); on2('B', ACTION_SET_COMMENT, -1, "d1/de", (LONG)"q", "comment"); locate(1, -1, "d1", SHARED_LOCK); exam(1); unlock(1); on2('B', ACTION_DELETE_OBJECT, -1, "d1/de", 0, "delete"); locate(1, -1, "d1", SHARED_LOCK); exam(1); unlock(1);
    on2('B', ACTION_SET_DATE, -1, "d1", (LONG)&ds, "date"); rename_(-1, "ar", -1, "d1/ar"); locate(1, -1, "d1", SHARED_LOCK); exam(1); unlock(1); on2('B', ACTION_SET_DATE, -1, "d1", (LONG)&ds, "date"); rename_(-1, "d1/ar", -1, "ar"); locate(1, -1, "d1", SHARED_LOCK); exam(1); unlock(1);
    mkdir_(0, -1, "ad"); unlock(0); on2('B', ACTION_SET_PROTECT, -1, "ad", 0x10, "protect"); put("ad/x", 1); locate(1, -1, "ad", SHARED_LOCK); exam(1); unlock(1);
    errors();
    SEC("sizes"); for (i = 0; i < 12; i++) { static const short z[] = { 0, 1, 511, 512, 513, 1023, 1024, 1025, 2048, 4095, 4097, 5999 }; char n[8]; sprintf(n, "z%d", z[i]); put(n, z[i]); locate(1, -1, n, SHARED_LOCK); exam(1); unlock(1); }
    SEC("links"); locate(1, -1, "f1", SHARED_LOCK); link_(-1, "h1", 1, NULL); link_(-1, "h1", 1, NULL); link_(-1, "d1/h2", 1, NULL); unlock(1); locate(1, -1, "h1", SHARED_LOCK); exam(1); locate(2, -1, "f1", SHARED_LOCK); samelock(1, 2); ll('L', 3, 1, ACTION_PARENT, 0, "parent of link"); unlock(3); unlock(1); unlock(2);
    openf(0, 1005, -1, "h1"); if (fh[0][0] && fh[1][0]) { wr(0, 9); examfh(0); } closef(0); locate(1, -1, "f1", SHARED_LOCK); exam(1); unlock(1); on2('B', ACTION_SET_PROTECT, -1, "h1", 2, "protect link"); locate(1, -1, "f1", SHARED_LOCK); exam(1); unlock(1); on2('B', ACTION_SET_PROTECT, -1, "h1", 0, "protect link");
    on2('B', ACTION_DELETE_OBJECT, -1, "f1", 0, "delete linked"); locate(1, -1, "h1", SHARED_LOCK); if (r1[0] && r1[1]) exam(1); unlock(1); locate(1, -1, "d1/h2", SHARED_LOCK); if (r1[0] && r1[1]) exam(1); unlock(1); on2('B', ACTION_DELETE_OBJECT, -1, "h1", 0, "delete link"); on2('B', ACTION_DELETE_OBJECT, -1, "d1/h2", 0, "delete link"); put("f1", 20);
    locate(1, -1, "d1", SHARED_LOCK); link_(-1, "hd", 1, NULL); unlock(1); locate(1, -1, "hd", SHARED_LOCK); if (r1[0] && r1[1]) { exam(1); exnext(1); } unlock(1); locate(1, -1, "hd/p/file", SHARED_LOCK); unlock(1); on2('B', ACTION_DELETE_OBJECT, -1, "hd", 0, "delete dir link");
    link_(-1, "s1", 0, "f1"); link_(-1, "s1", 0, "f1"); link_(-1, "s2", 0, "RAM:none/x"); locate(1, -1, "s1", SHARED_LOCK); openf(0, 1005, -1, "s1"); openf(0, 1006, -1, "s1"); locate(1, -1, "s1/x", SHARED_LOCK); readlink_(-1, "s1", 200); readlink_(-1, "s2", 200); readlink_(-1, "s2", 5); readlink_(-1, "s2/more/y", 200); readlink_(-1, "f1", 200); readlink_(-1, "nope", 200);
    exam(-1); on2('B', ACTION_SET_PROTECT, -1, "s1", 1, "protect softlink"); on2('B', ACTION_SET_COMMENT, -1, "s1", (LONG)"c", "comment softlink"); rename_(-1, "s1", -1, "s3"); on2('B', ACTION_DELETE_OBJECT, -1, "s3", 0, "delete softlink"); mkdir_(1, -1, "s2"); unlock(1);
    SEC("exall"); locate(1, -1, "", SHARED_LOCK); exall(1, 6000, ED_COMMENT); exall(1, 200, ED_NAME); exall(1, 200, ED_COMMENT); exall(1, 30, ED_SIZE); exall(1, 4, ED_NAME); exall(1, 6000, 9); exall(1, 6000, ED_OWNER); unlock(1); locate(1, -1, "f1", SHARED_LOCK); exall(1, 6000, ED_NAME); unlock(1);
    SEC("records"); openf(0, 1004, -1, "f1"); openf(1, 1004, -1, "f1"); if (fh[0][0] && fh[1][0] && fh[0][1] && fh[1][1]) { int s, k; static const struct { int f; LONG o, l, m; } r[] = { {0,0,10,REC_EXCLUSIVE_IMMED},{1,5,5,REC_EXCLUSIVE_IMMED},{1,10,5,REC_EXCLUSIVE_IMMED},{1,0,3,REC_SHARED_IMMED},{0,20,5,REC_SHARED_IMMED},{1,20,5,REC_SHARED_IMMED},{1,22,1,REC_EXCLUSIVE_IMMED},{0,0,10,REC_EXCLUSIVE_IMMED},{1,3,2,REC_EXCLUSIVE},{0,100,0,REC_EXCLUSIVE_IMMED},{0,0,4,9} };
        for (k = 0; k < 11; k++) { char t[40]; for (s = 0; s < 2; s++) P(s, ACTION_LOCK_RECORD, fh[s][r[k].f]->fh_Arg1, r[k].o, r[k].l, r[k].m, 0); sprintf(t, "%d %ld+%ld m%ld", r[k].f, r[k].o, r[k].l, r[k].m); chk('B', "lockrecord", t); }
        for (k = 0; k < 6; k++) { char t[40]; for (s = 0; s < 2; s++) P(s, ACTION_FREE_RECORD, fh[s][r[k].f]->fh_Arg1, r[k].o, r[k].l, 0, 0); sprintf(t, "%d %ld+%ld", r[k].f, r[k].o, r[k].l); chk('B', "freerecord", t); } }
    closef(0); closef(1);
    SEC("the rest"); raw('B', ACTION_RENAME_DISK, bstr("Other"), 0, 0, 0, "relabel"); exam(-1); raw('B', ACTION_RENAME_DISK, bstr("Ram Disk"), 0, 0, 0, "relabel"); raw('B', ACTION_INHIBIT, 1, 0, 0, 0, "inhibit"); raw('B', ACTION_INHIBIT, 0, 0, 0, 0, "uninhibit"); raw('B', ACTION_FLUSH, 0, 0, 0, 0, "flush"); raw('N', ACTION_MORE_CACHE, 10, 0, 0, 0, "morecache"); raw('N', ACTION_WRITE_PROTECT, -1, 0, 0, 0, "write-protect"); put("wp", 1); raw('N', ACTION_WRITE_PROTECT, 0, 0, 0, 0, "write-enable");
    raw('B', ACTION_FORMAT, bstr("Fmt"), ID_DOS_DISK, 0, 0, "format"); raw('N', ACTION_SERIALIZE_DISK, 0, 0, 0, 0, "serialize"); raw('N', ACTION_WAIT_CHAR, 0, 0, 0, 0, "wait-char"); raw('N', ACTION_SCREEN_MODE, 0, 0, 0, 0, "screen-mode"); raw('N', ACTION_NIL, 0, 0, 0, 0, "nil"); raw('N', 12345, 0, 0, 0, 0, "unknown"); raw('N', ACTION_DISK_CHANGE, 0, 0, 0, 0, "disk-change");
    { static struct NotifyRequest nr[2]; int s, k; static char full[2][40]; ULONG m[2]; for (s = 0; s < 2; s++) { nr[s].nr_FullName = full[s]; strcpy(full[s], "f1"); nr[s].nr_Flags = NRF_SEND_SIGNAL; nr[s].nr_stuff.nr_Signal.nr_Task = FindTask(NULL); nr[s].nr_stuff.nr_Signal.nr_SignalNum = AllocSignal(-1); m[s] = 1L << nr[s].nr_stuff.nr_Signal.nr_SignalNum; }
#define NN(x) { ULONG g = SetSignal(0, m[0] | m[1]); tests++; printf("notify %-22s orig %d ours %d%s\n", x, !!(g & m[0]), !!(g & m[1]), !(g & m[0]) != !(g & m[1]) ? (fails++, "   <--") : ""); }
        for (k = 0; k < 3; k++) { static const char *const on[] = { "f1", "d1", "later" }; printf("notify on %s\n", on[k]); for (s = 0; s < 2; s++) { char t[40]; sprintf(t, "%s:%s", dev[s], on[k]); strcpy(full[s], t); nr[s].nr_Flags = NRF_SEND_SIGNAL; P(s, ACTION_ADD_NOTIFY, (LONG)&nr[s], 0, 0, 0, 0); } chk('B', "add-notify", on[k]); NN("at start");
            openf(0, 1005, -1, "f1"); NN("open"); rd(0, 1); closef(0); NN("read, close"); openf(0, 1005, -1, "f1"); wr(0, 1); NN("write"); closef(0); NN("close"); on2('B', ACTION_SET_PROTECT, -1, "f1", 0, "protect"); NN("protect f1"); on2('B', ACTION_SET_COMMENT, -1, "f1", (LONG)"n", "comment"); NN("comment f1"); on2('B', ACTION_SET_DATE, -1, "f1", (LONG)&ds, "date"); NN("date f1");
            put("d1/new", 2); NN("new file in d1"); on2('B', ACTION_DELETE_OBJECT, -1, "d1/new", 0, "delete"); NN("delete in d1"); mkdir_(1, -1, "d1/nd"); unlock(1); NN("makedir in d1"); on2('B', ACTION_DELETE_OBJECT, -1, "d1/nd", 0, "delete"); NN("rmdir in d1"); rename_(-1, "f1", -1, "f9"); NN("rename f1 away"); rename_(-1, "f9", -1, "f1"); NN("rename back");
            put("later", 3); NN("later made"); on2('B', ACTION_DELETE_OBJECT, -1, "later", 0, "delete"); NN("later deleted"); on2('B', ACTION_DELETE_OBJECT, -1, "f1", 0, "delete"); NN("f1 deleted"); put("f1", 9); NN("f1 made again"); on2('B', ACTION_SET_COMMENT, -1, "d1", (LONG)"n", "comment"); NN("comment d1");
            for (s = 0; s < 2; s++) P(s, ACTION_REMOVE_NOTIFY, (LONG)&nr[s], 0, 0, 0, 0); chk('B', "remove-notify", ""); openf(0, 1005, -1, "f1"); wr(0, 1); closef(0); NN("after removing"); } }
    info();
    SEC("characters"); mkdir_(0, -1, "ch"); quiet = 1;
    for (i = 1; i < 256; i++) { char n[4]; if (i % 32 == 0) SEC(".."); if (i == '/' || i == ':') continue; sprintf(n, "<%c", i); put(n, 0); on2('B', ACTION_DELETE_OBJECT, -1, n, 0, "delete char"); }
    for (i = 33; i < 256; i++) { char n[2]; if (i % 32 == 0) SEC("..."); int k; if (i == '/' || i == ':' || (i >= 127 && i < 161)) continue; n[0] = i; n[1] = 0; openf(0, 1006, 0, n); closef(0);
        for (k = 33; k < 256; k++) { char m[2]; m[0] = k; m[1] = 0; if (k == ':' || k == '/') continue; if (k == i || (k ^ i) == 32 || k == i + 1) locate(1, 0, m, SHARED_LOCK); } unlock(1); on2('B', ACTION_DELETE_OBJECT, 0, n, 0, "delete"); }
    quiet = 0; unlock(0); on2('B', ACTION_DELETE_OBJECT, -1, "ch", 0, "delete");
    SEC("space"); info(); mkdir_(0, -1, "sp"); info(); for (i = 0; i < 5; i++) { static const short z[] = { 0, 1, 1024, 5000, 100 }; char n[8]; sprintf(n, "sp/%d", i); put(n, z[i]); info(); } for (i = 0; i < 5; i++) { char n[8]; sprintf(n, "sp/%d", i); on2('B', ACTION_DELETE_OBJECT, -1, n, 0, "delete"); }
    unlock(0); on2('B', ACTION_DELETE_OBJECT, -1, "sp", 0, "delete");
    SEC("tree"); walk(0, -1);
}

static const char *const nm[] = { "a", "b", "c", "A", "bb", "dir", "dir/a", "dir/b", "dir/sub", "dir/sub/a", "sub", "/a", "/", "", "/dir/b", ":a", ":dir/sub", "dir/", "a/b", "lnk", "dir/lnk", "x:dir/a", "sub/a", "0123456789012345678901234567890123" };
/* a file made longer has old memory in it with 3.1, zeros with ours: data is not compared after that (runs with skip 24 do) */
static int isfile(int i)
{
    if (i < 0 || !lk[1][i]) return 0;
    P(1, ACTION_EXAMINE_OBJECT, lk[1][i], MKBADDR(fib[1]), 0, 0, 0);
    return fib[1]->fib_DirEntryType < 0;
}
static int watch;       /* compare the drawers after every step: which one made the difference? */
static void look(void)
{
    static const char *w[] = { "a", "b", "c", "bb", "sub", "dir", "lnk", "dir/a", "dir/b", "dir/sub", "dir/lnk", "sub/a", "a/b", "dir/sub/a" };
    int i, s; LONG p[2];
    for (i = 0; i < 14; i++) {
        for (s = 0; s < 2; s++) {
            p[s] = -1;
            P(s, ACTION_LOCATE_OBJECT, 0, bstr(w[i]), SHARED_LOCK, 0, 0);
            if (r1[s]) { LONG l = r1[s]; P(s, ACTION_EXAMINE_OBJECT, l, MKBADDR(fib[s]), 0, 0, 0); p[s] = fib[s]->fib_Protection; P(s, ACTION_FREE_LOCK, l, 0, 0, 0, 0); }
        }
        if (p[0] != p[1]) { printf("DIFFERS protection of %s: orig %lx ours %lx after %s\n", w[i], p[0], p[1], step); fflush(stdout); watch = 0; fails++; return; }
    }
}
static int exists(int d, const char *n)
{
    P(1, ACTION_LOCATE_OBJECT, L(1, d), bstr(n), SHARED_LOCK, 0, 0);
    if (!r1[1]) return r2[1] != ERROR_OBJECT_NOT_FOUND;
    P(1, ACTION_FREE_LOCK, r1[1], 0, 0, 0, 0);
    return 1;
}
static ULONG stepno, dbg;
static char skip[40];       /* kinds of steps to leave out: 7,8,9,10; 34..39: see case 7; 35 (no opening as new over a file there is) keeps 3.1's alive */
/* 3.1 goes down when a file is closed that was opened through a lock on a file (as "" or "/name"): no empty names either
 * opening "/" to write from the root brings 3.1 down, too: no names with a / in front there */
static int links;       /* random hard links: 3.1's handler uses freed memory after them and brings the machine down */
static void once(void)
{
    const char *n = nm[rnd(sizeof(nm) / sizeof(nm[0]))], *m = nm[rnd(sizeof(nm) / sizeof(nm[0]))];
    int d = (int)rnd(NL * 2) - NL, l = rnd(NL - 2), f = rnd(NF), e = (int)rnd(NL * 2) - NL;
    struct DateStamp ds; ds.ds_Days = rnd(9000); ds.ds_Minute = rnd(1440); ds.ds_Tick = rnd(3000);
    if (d >= NL - 2 || (d >= 0 && !lk[0][d])) d = -1; if (e >= NL - 2 || (e >= 0 && !lk[0][e])) e = -1; if (d < 0) d = -1; if (e < 0) e = -1;
    { ULONG c = rnd(34); if (skip[c]) return; sprintf(step, "step %lu kind %lu d %d %s e %d %s l %d f %d", stepno, c, d, n, e, m, l, f); if (dbg) { printf("%lu: case %lu d %d %s e %d %s l %d f %d\n", dbg, c, d, n, e, m, l, f); fflush(stdout); }
    if (isfile(d)) d = -1; if (isfile(e) && c != 31) e = -1;           /* see errors() */
    switch (c) {
    case 0: case 1: case 2: unlock(l); locate(l, d, n, rnd(4) ? SHARED_LOCK : EXCLUSIVE_LOCK); sync_lock(l); break;
    case 3: case 4: case 5: case 6: unlock(l); break;
    case 7: case 8: case 9: case 10: closef(f); if (n[0] == '/' || !n[0]) n = "a";
        { LONG t = 1004 + rnd(3);
          if (skip[34]) d = -1;                                         /* not relative to a lock */
          if ((skip[35] && t == 1006 && exists(d, n)) || (skip[36] && t == 1004) || (skip[37] && t == 1005)) break;
          if (skip[38] && n[strlen(n) - 1] == '/') break;               /* a name with / at the end */
          if (skip[39] && (fh[0][0] || fh[0][1] || fh[0][2] || fh[0][3] || fh[0][4] || fh[0][5])) break;    /* one file at a time */
          openf(f, t, d, n); sync_file(f); } break;
    case 11: case 12: closef(f); break;
    case 13: case 14: unlock(l); if (n[0] == '/') n = "dir"; mkdir_(l, d, n); sync_lock(l); break;
    case 15: case 16: on2('B', ACTION_DELETE_OBJECT, d, n, 0, "delete"); break;
    case 17: case 18: if (m[0] == '/') m = "c"; rename_(d, n, e, m); break;
    case 19: case 20: if (fh[0][f]) wr(f, rnd(rnd(3) ? 40 : 3000)); break;
    case 21: case 22: if (fh[0][f]) rd(f, rnd(rnd(2) ? 60 : 5000)); break;
    case 23: if (fh[0][f]) sk(f, (LONG)rnd(6000) - 2500, (LONG)rnd(3) - 1, ACTION_SEEK); break;
    case 24: grown = 1; if (fh[0][f]) sk(f, (LONG)rnd(6000) - 1500, (LONG)rnd(3) - 1, ACTION_SET_FILE_SIZE); break;
    case 25: on2('B', ACTION_SET_PROTECT, d, n, rnd(4) ? 0 : rnd(256), "protect"); break;
    case 26: if (rnd(2)) on2('B', ACTION_SET_COMMENT, d, n, (LONG)m, "comment"); else on2('B', ACTION_SET_DATE, d, n, (LONG)&ds, "date"); break;
    case 27: exam(d); if (rnd(2) && r1[0] && r1[1] && fib[0]->fib_DirEntryType >= 0) while (rnd(6) && exnext(d)) ; break;
    case 28: unlock(l); if (d == l) d = -1; ll('L', l, d, rnd(2) ? ACTION_PARENT : ACTION_COPY_DIR, 0, "parent/dup"); sync_lock(l); break;
    case 29: if (fh[0][f]) { if (rnd(2)) examfh(f); else { unlock(l); fhl(l, f, rnd(2) ? ACTION_COPY_DIR_FH : ACTION_PARENT_FH, "fh lock"); sync_lock(l); } } break;
    case 30: samelock(d, e); break;
    case 31: if (n[0] == '/') n = "c"; if (links && e >= 0 && lk[0][e]) link_(d, n, e, NULL); else link_(d, n, 0, m); break;
    case 32: readlink_(d, n, 100); break;
    case 33: if (d >= 0) exall(d, rnd(2) ? 6000 : 300, 1 + rnd(7)); break;
    }
    }
}

int main(int argc, char **argv)
{
    ULONG n = argc > 3 ? atol(argv[3]) : 0, i; int s; ULONG f0;
    if (argc < 3) { printf("ramcmp ORIGINAL OURS [ROUNDS [SEED]]\n"); return 10; }
    if (argc > 5) { strcat(dev[0], argv[5]); strcat(dev[1], argv[5]); }
    if (argc > 6 && argv[6][0] == 'l') links = 1;
    watch = argc > 6 && argv[6][0] == 'w';
    nostop = argc > 6 && argv[6][0] == 'n';
    if (argc > 7) { const char *k = argv[7]; while (*k) { LONG v = atol(k); if (v >= 0 && v < 40) skip[v] = 1; while (*k && *k != ',') k++; if (*k) k++; } }
    if (argc > 4) seed = atol(argv[4]);
    for (s = 0; s < 2; s++) { buf[s] = AllocVec(BUFS + 100, MEMF_CLEAR); fib[s] = AllocVec(sizeof(struct FileInfoBlock), MEMF_CLEAR); }
    src = AllocVec(BUFS, MEMF_CLEAR);
    /* two volumes with one name must have different dates */
    Delay(100);
    if (!start(0, argv[1], dev[0])) return 20;
    Delay(100);
    if (!start(1, argv[2], dev[1])) return 20;
    if (setjmp(out)) { printf("stopped at step %lu\n", stepno); return 20; }
    quiet = 1; mkdir_(0, -1, "x"); unlock(0); on2('B', ACTION_DELETE_OBJECT, -1, "x", 0, "delete"); quiet = 0;    /* the same date for both roots */
    if (argc <= 6 || argv[6][0] == 'f' || 0) fixed();
    else if (nostop) errors();
    cleanup(); f0 = fails;
    printf("=== fixed cases: %lu tests, %lu differences\n", tests, fails);
    fflush(stdout);
    quiet = !(argc > 6 && argv[6][0] == 't'); shown = 0; tests = 0;
    for (i = 0; i < n && fails < f0 + (dbg ? 1 : 40); i++) { stepno = i + 1; if (argc > 6 && argv[6][0] == 't') dbg = i + 1; once(); if (watch) look(); if (!(i % (dbg ? 25 : 250))) { SEC("steps"); shown += 0; walk(0, -1); } }
    cleanup(); walk(0, -1);
    printf("=== random: %lu of %lu steps, %lu tests, %lu differences\nfinished\n", i, n, tests, fails - f0);
    return fails ? 5 : 0;
}
