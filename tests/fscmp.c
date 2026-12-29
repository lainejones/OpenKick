/* SPDX-License-Identifier: MPL-2.0 */
/* fscmp rom|MODULE IMAGE GROUP... - a file system on a disk that lies in memory: 3.1's from the ROM, or a module file. Sends packets and prints the answers; tests/fstest.py
 * compares the output of two runs. IMAGE: a file with the disk's blocks, or DOSn for an empty disk that is formatted first. Groups: make (fills an empty disk, writes IMAGE.adf), and
 * info walk locate read exall locks odd rnd N; "io" in front: what the device is asked for, too. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/errors.h>
#include <exec/libraries.h>
#include <exec/devices.h>
#include <devices/trackdisk.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/exall.h>
#include <dos/notify.h>
#include <dos/record.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define R(r) __asm(#r)

/* ---- the disk ---- */
static UBYTE *disk; static ULONG size = 901120, changes = 1, ios, logio; static struct Device *dev; static struct Library *ab;
static struct { UWORD c; ULONG len, off; } iolog[4000]; static BOOL prot, out_, bad_; static struct Interrupt *chint;
static ULONG d_open(register struct IOStdReq *io R(a1), register ULONG unit R(d0)) { io->io_Error = 0; io->io_Unit = (void *)dev; dev->dd_Library.lib_OpenCnt++; return 0; }
static ULONG d_close(void) { return 0; }
static ULONG d_zero(void) { return 0; }
static UBYTE *shadow; static LONG snapat = -1; static ULONG steps, cyl, wrote;      /* the disk as it was after so many writes: the power fails */
/* a hard disk of 300 MB: only blocks that were written take memory */
static UBYTE **chunk; static ULONG nchunk;
static void bigio(BOOL w, ULONG o, UBYTE *p, ULONG l)
{
    for (; l; l -= 512, o += 512, p += 512) {
        UBYTE **c = &chunk[o >> 11], *q; if (!*c && w) if (!(*c = AllocMem(2048, MEMF_CLEAR))) { printf("NO MEMORY for the disk\n"); fflush(stdout); }
        q = *c ? *c + (o & 2047) : 0; if (w) { if (q) CopyMem(p, q, 512); } else if (q) CopyMem(q, p, 512); else memset(p, 0, 512);
    }
}
static void d_begin(register struct IOStdReq *io R(a1))
{
    ULONG o = io->io_Offset, l = io->io_Length; UWORD c = io->io_Command & 0x7fff;
    io->io_Error = 0;
    if (ios < 4000) { iolog[ios].c = c; iolog[ios].len = l; iolog[ios].off = o; } ios++;
    switch (c) {
    case CMD_READ: case CMD_WRITE: case TD_FORMAT:
        if (out_) { io->io_Error = TDERR_DiskChanged; break; }
        if (bad_) { io->io_Error = TDERR_NoSecHdr; break; }
        if (o >= size || l > size - o || (o | l) & 511) { io->io_Error = IOERR_BADLENGTH; io->io_Actual = 0; break; }
        if (c != CMD_READ && prot) { io->io_Error = TDERR_WriteProt; break; }
        { ULONG y = o / 11264; steps += y > cyl ? y - cyl : cyl - y; cyl = (o + l - 1) / 11264; }
        if (chunk) bigio(c != CMD_READ, o, io->io_Data, l); else if (c == CMD_READ) CopyMem(disk + o, io->io_Data, l); else { if (snapat > 0 && !--snapat) { CopyMem(disk, shadow, size); CopyMem(io->io_Data, shadow + o, l / 1024 * 512); snapat = -1; } wrote += l; CopyMem(io->io_Data, disk + o, l); }
        io->io_Actual = l; break;
    case TD_CHANGENUM: io->io_Actual = changes; break;
    case TD_CHANGESTATE: io->io_Actual = out_ ? 0xff : 0; break;
    case TD_PROTSTATUS: io->io_Actual = prot ? 0xff : 0; break;
    case TD_REMOVE: chint = io->io_Data; io->io_Actual = 0; break;
    case TD_ADDCHANGEINT: chint = io->io_Data; io->io_Flags &= ~IOF_QUICK; return;
    case CMD_UPDATE: case CMD_CLEAR: case TD_MOTOR: case TD_REMCHANGEINT: case CMD_FLUSH: case TD_SEEK: io->io_Actual = 0; break;
    default: io->io_Error = IOERR_NOCMD;
    }
    if (!(io->io_Flags & IOF_QUICK)) ReplyMsg(&io->io_Message);
}
static APTR vec[] = { d_open, d_close, d_zero, d_zero, d_begin, d_zero, (APTR)-1 };

/* ---- packets ---- */
static struct MsgPort *port; static LONG r1, r2; static char bn[8][260] __attribute__((aligned(4))); static int bni;
static BPTR bstr(const char *s) { char *b = bn[bni++ & 7]; int l = strlen(s); if (l > 255) l = 255; b[0] = l; memcpy(b + 1, s, l); b[l + 1] = 0; return MKBADDR(b); }
static LONG P(LONG t, LONG a, LONG b, LONG c, LONG d) { SetIoErr(-77); r1 = DoPkt(port, t, a, b, c, d, 0); r2 = IoErr(); return r1; }
static void res(const char *s) { printf("%s: %ld err %ld\n", s, r1, r2); }
static struct FileInfoBlock *fib; static struct FileHandle *fh; static UBYTE *buf; static ULONG seed = 1;
static ULONG rnd(ULONG n) { seed = seed * 1103515245UL + 12345; return (seed >> 12) % n; }
static BPTR lock(BPTR l, const char *n, LONG mode) { return P(ACTION_LOCATE_OBJECT, l, bstr(n), mode, 0); }
static void unlock(BPTR l) { P(ACTION_FREE_LOCK, l, 0, 0, 0); }
static LONG open_(LONG t, BPTR l, const char *n) { memset(fh, 0, sizeof(*fh)); return P(t, MKBADDR(fh), l, bstr(n), 0); }
static BOOL nokey;           /* after writing the block numbers may differ */
static struct DateStamp start_;
static char *when_(struct DateStamp *d) { static char b[60]; if (nokey && d->ds_Days >= start_.ds_Days) return "now"; sprintf(b, "%ld %ld %ld", d->ds_Days, d->ds_Minute, d->ds_Tick); return b; }
static void show(const char *s)
{
    int i; printf("%s \"", s); for (i = 1; i <= (UBYTE)fib->fib_FileName[0]; i++) printf((UBYTE)fib->fib_FileName[i] < 127 ? "%c" : "\\%02x", (UBYTE)fib->fib_FileName[i]);
    printf("\" key %ld type %ld/%ld prot %lx size %ld blocks %ld date %s owner %d %d \"%.*s\"\n", nokey ? 0 : fib->fib_DiskKey, fib->fib_DirEntryType, fib->fib_EntryType, fib->fib_Protection, fib->fib_Size, fib->fib_NumBlocks,
        when_(&fib->fib_Date), fib->fib_OwnerUID, fib->fib_OwnerGID, fib->fib_Comment[0], fib->fib_Comment + 1);
}
static ULONG sum(const UBYTE *b, LONG n) { ULONG s = 0; while (n-- > 0) s = (s << 5 | s >> 27) + *b++; return s; }
static void fill(UBYTE *b, LONG n, ULONG k) { LONG i; for (i = 0; i < n; i++) b[i] = i * 7 + (i >> 8) + k; }

/* ---- groups ---- */
static struct DateStamp when = { 5000, 600, 100 };
static void stamp(const char *n) { when.ds_Minute = (when.ds_Minute + 7) % 1440; P(ACTION_SET_DATE, 0, 0, bstr(n), (LONG)&when); if (!r1) res(n); }
static const char *odd1[] = { "Umlaut\xe4\xf6", "UMLAUT\xc4\xd6x", "\xe9t\xe9", "name with blanks", "123456789012345678901234567890", "a", "B", "#?*", "div\xf7mul\xd7", 0 };
static void mk(const char *n, LONG l, ULONG k)
{
    LONG a, d; fill(buf, l, k); if (!open_(ACTION_FINDOUTPUT, 0, n)) { res(n); return; } a = fh->fh_Arg1;
    for (d = 0; d < l; d += 5000) if (P(ACTION_WRITE, a, (LONG)buf + d, l - d < 5000 ? l - d : 5000, 0) <= 0) res("write");
    P(ACTION_END, a, 0, 0, 0); stamp(n);
}
static void make(void)
{
    static const LONG sz[] = { 0, 1, 100, 487, 488, 489, 511, 512, 513, 976, 1024, 35136, 35137, 36864, 36865, 70272, 73728, 73729, 100000 }; char n[80]; int i; BPTR l;
    for (i = 0; i < sizeof(sz) / 4; i++) { sprintf(n, "size%ld", sz[i]); mk(n, sz[i], i); }
    for (i = 0; odd1[i]; i++) mk(odd1[i], 600 + i, i);
    if ((l = P(ACTION_CREATE_DIR, 0, bstr("Dir1"), 0, 0))) unlock(l); if ((l = P(ACTION_CREATE_DIR, 0, bstr("Dir1/Sub"), 0, 0))) unlock(l); if ((l = P(ACTION_CREATE_DIR, 0, bstr("Many"), 0, 0))) unlock(l);
    if ((l = P(ACTION_CREATE_DIR, 0, bstr("Empty"), 0, 0))) unlock(l);
    mk("Dir1/one", 10, 1); mk("Dir1/Sub/two", 2000, 2);
    for (i = 0; i < 160; i++) { sprintf(n, "Many/file%03d", i * 7); mk(n, i & 7, i); }
    P(ACTION_SET_COMMENT, 0, 0, bstr("size100"), bstr("a comment")); if (!r1) res("comment"); P(ACTION_SET_COMMENT, 0, 0, bstr("Dir1"), bstr("1234567890123456789012345678901234567890123456789012345678901234567890123456789")); if (!r1) res("comment");
    P(ACTION_SET_PROTECT, 0, 0, bstr("size1"), 0x5a); P(ACTION_SET_PROTECT, 0, 0, bstr("size512"), 0x0f);
    P(ACTION_SET_OWNER, 0, 0, bstr("size512"), 0x00120034); res("owner");
    if ((l = lock(0, "size100", ACCESS_READ))) { P(ACTION_MAKE_LINK, 0, bstr("hard1"), l, 0); res("hard link"); P(ACTION_MAKE_LINK, 0, bstr("Dir1/hard2"), l, 0); res("hard link"); unlock(l); }
    if ((l = lock(0, "Dir1/Sub", ACCESS_READ))) { P(ACTION_MAKE_LINK, 0, bstr("harddir"), l, 0); res("hard link, drawer"); unlock(l); }
    P(ACTION_MAKE_LINK, 0, bstr("soft1"), (LONG)"Dir1/one", 1); res("soft link"); P(ACTION_MAKE_LINK, 0, bstr("Dir1/soft2"), (LONG)"size1024", 1); res("soft link"); P(ACTION_MAKE_LINK, 0, bstr("softdir"), (LONG)"Dir1/Sub", 1); res("soft link");
    stamp("Dir1/Sub"); stamp("Dir1"); stamp("Many"); stamp("Empty"); stamp("hard1");
}
/* long names, DOS\6 and DOS\7: a name of n characters that starts with c, and a comment of so many */
static const char *longn(int c, int n) { static char s[4][140]; static int k; char *p = s[k = k + 1 & 3]; int i; for (i = 0; i < n; i++) p[i] = 'a' + (i * 7 + c) % 26; p[n] = 0; if (n) p[0] = c; return p; }
static void note(const char *n, int l) { P(ACTION_SET_COMMENT, 0, 0, bstr(n), bstr(longn('c', l))); printf("comment of %d for %d: %ld/%ld\n", l, (int)strlen(n), r1, r2); }
static void longs(void)
{
    static const UBYTE nl[] = { 29, 30, 31, 32, 33, 50, 71, 72, 73, 80, 100, 106, 107, 108, 120 }, cl[] = { 0, 1, 2, 3, 4, 5, 6, 10, 32, 33, 60, 79 }; int i, k; BPTR l; char s[300];
    for (i = 0; i < 15; i++) { printf("name of %d\n", nl[i]); mk(longn('A' + i, nl[i]), 700 + i, i); }
    for (i = 0; i < 12; i++) { mk(longn('a' + i, 107 - cl[i]), 30, i); note(longn('a' + i, 107 - cl[i]), cl[i]); mk(longn('n' + i, 110 - cl[i] > 107 ? 107 : 110 - cl[i]), 30, i); note(longn('n' + i, 110 - cl[i] > 107 ? 107 : 110 - cl[i]), cl[i]); }
    if ((l = P(ACTION_CREATE_DIR, 0, bstr(longn('0', 100)), 0, 0))) unlock(l); res("drawer"); note(longn('0', 100), 79);
    sprintf(s, "%s/%s", longn('0', 100), longn('1', 90)); mk(s, 40, 3); stamp(longn('0', 100));
    mk("short", 5, 5); note("short", 79); if ((l = lock(0, "short", ACCESS_READ))) { P(ACTION_MAKE_LINK, 0, bstr(longn('2', 95)), l, 0); res("hard link"); unlock(l); } note(longn('2', 95), 40); stamp(longn('2', 95));
    P(ACTION_MAKE_LINK, 0, bstr(longn('3', 95)), (LONG)"size1", 1); res("soft link"); (void)k;
}
static void info(void)
{
    static struct InfoData i __attribute__((aligned(4))); int k; BPTR l = lock(0, "", ACCESS_READ); struct DosList *v;
    for (k = 0; k < 2; k++) {
        memset(&i, 0x55, sizeof(i)); P(k ? ACTION_INFO : ACTION_DISK_INFO, k ? l : MKBADDR(&i), k ? MKBADDR(&i) : 0, 0, 0); res(k ? "Info" : "DiskInfo");
        printf("  errors %ld unit %ld state %ld blocks %ld used %ld bytes %ld type %lx volume %d\n", i.id_NumSoftErrors, i.id_UnitNumber, i.id_DiskState, i.id_NumBlocks, i.id_NumBlocksUsed, i.id_BytesPerBlock, i.id_DiskType, i.id_VolumeNode != 0);
    }
    P(ACTION_INFO, 0, MKBADDR(&i), 0, 0); res("Info, no lock");
    if ((v = BADDR(i.id_VolumeNode))) { UBYTE *b = BADDR(v->dol_Name); printf("  volume \"%.*s\" type %ld task %d lock %ld date %ld %ld %ld locklist %d disktype %lx\n", *b, b + 1, v->dol_Type, v->dol_Task == port, v->dol_Lock,
        v->dol_misc.dol_volume.dol_VolumeDate.ds_Days, v->dol_misc.dol_volume.dol_VolumeDate.ds_Minute, v->dol_misc.dol_volume.dol_VolumeDate.ds_Tick, v->dol_misc.dol_volume.dol_LockList != 0, v->dol_misc.dol_volume.dol_DiskType); }
    if (l) { struct FileLock *f = BADDR(l); printf("  lock: key %ld access %ld task %d volume %d\n", f->fl_Key, f->fl_Access, f->fl_Task == port, f->fl_Volume == i.id_VolumeNode); } unlock(l);
    P(ACTION_CURRENT_VOLUME, 0, 0, 0, 0); printf("current volume: %d err %ld\n", r1 == i.id_VolumeNode, r2); P(ACTION_IS_FILESYSTEM, 0, 0, 0, 0); printf("IsFileSystem: %ld\n", r1);
}
static void readall(BPTR d, const char *n)
{
    static const LONG piece[] = { 100000, 512, 488, 1000, 77 }; int k; LONG got, tot = 0; ULONG s;
    for (k = 0; k < (nokey && tot > 5000 ? 2 : 5); k++) {
        if (!open_(ACTION_FINDINPUT, d, n)) { printf("   open: 0 err %ld\n", r2); return; }
        for (tot = 0; (got = P(ACTION_READ, fh->fh_Arg1, (LONG)buf + tot, piece[k], 0)) > 0; tot += got) if (tot > 150000) break;
        s = sum(buf, tot); printf("%s%ld/%lx/%ld/%ld", k ? " " : "   read ", tot, s, got, r2); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); if (tot == 0) break;
    }
    printf("\n");
}
static void walk1(BPTR l, int depth)
{
    static char name[8][40]; int n = 0; ULONG ex = 0; struct FileInfoBlock keep; BPTR s;
    P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); if (!r1) { res("examine"); return; }
    if (!depth) fib->fib_Date.ds_Minute = fib->fib_Date.ds_Tick = 0; show("examine");
    while (P(ACTION_EXAMINE_NEXT, l, MKBADDR(fib), 0, 0)) {
        if (++n > 400) { printf("does not end\n"); break; }
        show("next"); keep = *fib; memcpy(name[depth], fib->fib_FileName + 1, (UBYTE)fib->fib_FileName[0]); name[depth][(UBYTE)fib->fib_FileName[0]] = 0;
        if (fib->fib_DirEntryType < 0) { if (!strncmp(name[depth], "file", 4) && (nokey ? name[depth][strlen(name[depth]) - 1] != '7' : n & 15)) ex++; else readall(l, name[depth]); }
        else if (nokey && fib->fib_DirEntryType == ST_LINKDIR) ;
        else if (depth < 5 && (s = lock(l, name[depth], ACCESS_READ))) { walk1(s, depth + 1); P(ACTION_PARENT, s, 0, 0, 0); if (r1) { BPTR q = r1; P(ACTION_SAME_LOCK, q, l, 0, 0); printf("parent: same %ld err %ld\n", r1, r2); unlock(q); } unlock(s); }
        else if (fib->fib_DirEntryType > 0) res("lock");
        *fib = keep;
    }
    res("end");
}
static void walk(void) { BPTR l = lock(0, "", ACCESS_READ); walk1(l, 0); unlock(l); printf("unlock: %ld\n", r1); }
static void locate(void)
{
    static const char *n[] = { "", ":", "/", "//", "Dir1", "dir1", "DIR1/", "Dir1//", "Dir1/Sub", "Dir1/Sub/", "Dir1/Sub//", "Dir1/Sub///", "Dir1/Sub////", "Dir1/Sub/two", "Dir1/sub/TWO/", "Dir1/Sub/two//", "Dir1/Sub/two/x", "nosuch", "nosuch/x", "Dir1/nosuch", "size1/x",
        "XYZ:Dir1", "XYZ:", ":Dir1", "Dir1:size1", "UMLAUT\xc4\xd6", "umlaut\xe4\xf6X", "\xc9T\xc9", "\xc9t\xe9", "DIV\xd7MUL\xf7", "123456789012345678901234567890", "1234567890123456789012345678901", "12345678901234567890123456789", "name with blanks", " a", "a ", "#?*",
        "soft1", "Soft1", "softdir", "softdir/two", "Dir1/soft2", "hard1", "Dir1/hard2", "harddir", "harddir/two", "harddir/", "harddir//Dir1", "Many/file007", "Many/FILE1113", "Many/file001", "Empty", "Empty/x", "Empty/", 0 };
    int i, k; BPTR l, base, x_; char s[300];
    for (k = 0; k < 3; k++) {
        base = k ? lock(0, k == 1 ? "Dir1" : "Dir1/one", ACCESS_READ) : 0; printf("from %s\n", k ? k == 1 ? "Dir1" : "a file" : "the root");
        for (i = 0; n[i]; i++) { l = lock(base, n[i], ACCESS_READ); printf("lock \"%s\": %s err %ld", n[i], l ? "yes" : "no", r2); if (l) { P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); printf(" key %ld", ((struct FileLock *)BADDR(l))->fl_Key); if (r1) show(""); else printf(" %ld\n", r2); unlock(l); } else printf("\n");
            open_(ACTION_FINDINPUT, base, n[i]); printf("   open: %ld err %ld\n", r1, r2); if (r1) P(ACTION_END, fh->fh_Arg1, 0, 0, 0); }
        unlock(base);
    }
    memset(s, 'x', 299); s[299] = 0; x_ = lock(0, s, -2); printf("very long: %s\n", x_ ? "yes" : "no"); if (x_) { P(ACTION_EXAMINE_OBJECT, x_, MKBADDR(fib), 0, 0); show(""); unlock(x_); } for (i = 0; i < 200; i++) s[i] = i & 1 ? '/' : 'a'; s[200] = 0; lock(0, s, -2); res("deep");
    for (i = 0; i < 6; i++) { static const char *q[] = { "soft1", "Dir1/soft2", "softdir/two", "size1", "nosuch", "softdir" }; memset(buf, 0, 300); P(ACTION_READ_LINK, 0, (LONG)q[i], (LONG)buf, 200); res("ReadLink"); printf("   \"%s\"\n", buf); }
}
static void read_(void)
{
    static const LONG pos[][2] = { { 0, -1 }, { 10, -1 }, { 0, 0 }, { -5, 0 }, { 5, 1 }, { -6, 1 }, { 99991, 0 }, { 0, 1 }, { 1, 0 }, { -100000, 1 }, { -1, -1 }, { 100001, -1 }, { 100000, -1 }, { 1, 1 }, { -100001, 1 }, { 36864, -1 }, { 512, 0 }, { -513, 0 }, { 0, 5 }, { 3, 2 }, { 70272, -1 } };
    static struct FileHandle f2 __attribute__((aligned(4))); int i; LONG a;
    open_(ACTION_FINDINPUT, 0, "size100000"); if (!r1) { res("open"); return; } a = fh->fh_Arg1; printf("fh: port %ld type %d\n", (LONG)fh->fh_Port, fh->fh_Type == port);
    for (i = 0; i < sizeof(pos) / 8; i++) { P(ACTION_SEEK, a, pos[i][0], pos[i][1], 0); printf("Seek %ld %ld: %ld err %ld", pos[i][0], pos[i][1], r1, r2); memset(buf, 0, 1000); P(ACTION_READ, a, (LONG)buf, 600, 0); printf(" Read %ld err %ld sum %lx\n", r1, r2, sum(buf, 700)); }
    P(ACTION_READ, a, (LONG)buf, 0, 0); res("Read 0"); P(ACTION_READ, a, (LONG)buf, -1, 0); res("Read -1"); P(ACTION_EXAMINE_FH, a, MKBADDR(fib), 0, 0); res("ExamineFH"); show("");
    P(ACTION_COPY_DIR_FH, a, 0, 0, 0); if (r1) { BPTR l = r1; printf("DupLockFromFH: key %ld access %ld err %ld\n", ((struct FileLock *)BADDR(l))->fl_Key, ((struct FileLock *)BADDR(l))->fl_Access, r2); f2 = *fh; P(ACTION_FH_FROM_LOCK, MKBADDR(&f2), l, 0, 0); res("OpenFromLock"); if (r1) { P(ACTION_READ, f2.fh_Arg1, (LONG)buf, 10, 0); printf("  %ld %lx\n", r1, sum(buf, 10)); P(ACTION_END, f2.fh_Arg1, 0, 0, 0); } else unlock(l); } else res("DupLockFromFH");
    P(ACTION_PARENT_FH, a, 0, 0, 0); if (r1) { printf("ParentOfFH: key %ld err %ld\n", ((struct FileLock *)BADDR(r1))->fl_Key, r2); unlock(r1); } else res("ParentOfFH");
    P(ACTION_END, a, 0, 0, 0); printf("Close: %d err %ld\n", r1 != 0, r2); open_(ACTION_FINDINPUT, 0, "Dir1"); res("open a drawer"); open_(ACTION_FINDINPUT, 0, ""); res("open the root"); open_(ACTION_FINDINPUT, 0, "size1"); res("open without r"); if (r1) P(ACTION_END, fh->fh_Arg1, 0, 0, 0);
    open_(ACTION_FINDINPUT, 0, "size512"); res("open, none allowed"); if (r1) P(ACTION_END, fh->fh_Arg1, 0, 0, 0);
}
static void exall1(const char *w, int t, LONG size, BOOL where)      /* where: offsets and rounds, too. 3.1 keeps room for the largest entry there is, ours does not: the parts differ */
{
    static struct ExAllControl *c; int rounds = 0; LONG more, err; ULONG i, n = 0; struct ExAllData *e; BPTR l = lock(0, w, ACCESS_READ);
    if (!c) c = AllocDosObject(DOS_EXALLCONTROL, 0);
    memset(c, 0, sizeof(*c)); printf("exall \"%s\" type %d in %ld\n", w, t, size);
    do {
        SetIoErr(-77); more = DoPkt(port, ACTION_EXAMINE_ALL, l, (LONG)buf, size, t, (LONG)c); err = IoErr(); n += c->eac_Entries; if (where) printf("  %ld err %ld entries %ld key %d\n", more, err, c->eac_Entries, c->eac_LastKey != 0);
        for (i = 0, e = (void *)buf; i < c->eac_Entries && e; i++, e = e->ed_Next) { printf("    "); if (where) printf("%d ", (int)((UBYTE *)e - buf)); printf("\"%s\"", e->ed_Name); if (t > 1) printf(" %ld", e->ed_Type); if (t > 2) printf(" %ld", e->ed_Size); if (t > 3) printf(" %lx", e->ed_Prot); if (t > 4) printf(" %ld %ld %ld", e->ed_Days, e->ed_Mins, e->ed_Ticks); if (t > 5) printf(" \"%s\"", e->ed_Comment ? (char *)e->ed_Comment : "(0)"); if (t > 6) printf(" %d %d", e->ed_OwnerUID, e->ed_OwnerGID); if (where) printf(" next %ld", e->ed_Next ? (LONG)((UBYTE *)e->ed_Next - buf) : -1); printf("\n"); }
    } while (more && ++rounds < 100);
    printf("  all: %ld entries, end %ld err %ld\n", n, more, err);
    if (more) { DoPkt(port, ACTION_EXAMINE_ALL_END, l, (LONG)buf, size, t, (LONG)c); printf("  ended\n"); }
    unlock(l);
}
static void exall(void)
{
    static const char *w[] = { "", "Dir1", "Empty", "size1" }; int k, t;
    for (k = 0; k < 4; k++) for (t = 1; t <= 8; t++) exall1(w[k], t, 6000, TRUE);
    for (t = 1; t <= 8; t += 3) { exall1("Many", t, 3000, FALSE); exall1("", t, 400, FALSE); exall1("Dir1", t, 200, FALSE); }
}
static void small(void) { static const LONG s[] = { 100, 60, 30, 8 }; int i, t; for (t = 1; t <= 7; t += 6) for (i = 0; i < 4; i++) exall1("Dir1", t, s[i], TRUE); }     /* ours only: 3.1 answers "nothing, go on" for ever */
static void locks(void)
{
    static const char *n[] = { "size100", "Dir1", "", "hard1" }; int i, a, b; static const LONG m[] = { -2, -1, 0, 5 }; BPTR x, y; struct FileHandle *k = fh; static struct FileHandle f2 __attribute__((aligned(4)));
    for (i = 0; i < 4; i++) for (a = 0; a < 4; a++) { x = lock(0, n[i], m[a]); printf("%s %ld: %s err %ld", n[i], m[a], x ? "yes" : "no", r2); if (x) printf(" access %ld", ((struct FileLock *)BADDR(x))->fl_Access);
        for (b = 0; b < 4; b++) { y = lock(0, i == 3 ? "size100" : n[i], m[b]); printf(", then %ld: %s %ld", m[b], y ? "yes" : "no", r2); if (y) { P(ACTION_SAME_LOCK, x, y, 0, 0); printf(" same %ld/%ld", r1, r2); unlock(y); } }
        P(ACTION_COPY_DIR, x, 0, 0, 0); printf(", dup %s %ld", r1 ? "yes" : "no", r2); if (r1) { y = r1; unlock(y); } if (i != 1 && i != 2) { static const LONG q[] = { ACTION_FINDINPUT, ACTION_FINDUPDATE }; fh = &f2; for (b = 0; b < 2; b++) { open_(q[b], 0, "size100"); printf(", open %ld: %ld %ld", q[b], r1, r2); if (r1) P(ACTION_END, fh->fh_Arg1, 0, 0, 0); } fh = k; }
        printf("\n"); unlock(x); }
    P(ACTION_COPY_DIR, 0, 0, 0, 0); printf("dup 0: %d err %ld\n", r1 != 0, r2); if (r1) unlock(r1); P(ACTION_PARENT, 0, 0, 0, 0); res("parent of 0"); unlock(0); res("unlock 0"); x = lock(0, "", -2); P(ACTION_PARENT, x, 0, 0, 0); res("parent of the root"); P(ACTION_SAME_LOCK, x, 0, 0, 0); res("same, 0"); unlock(x);
    P(ACTION_EXAMINE_OBJECT, 0, MKBADDR(fib), 0, 0); res("examine 0"); if (r1) { fib->fib_Date.ds_Minute = fib->fib_Date.ds_Tick = 0; show(""); }
    x = lock(0, "size1", -2); P(ACTION_EXAMINE_OBJECT, x, MKBADDR(fib), 0, 0); P(ACTION_EXAMINE_NEXT, x, MKBADDR(fib), 0, 0); res("next of a file"); if (r1) show(""); unlock(x);
    x = lock(0, "Many", -2); P(ACTION_EXAMINE_OBJECT, x, MKBADDR(fib), 0, 0); 
    for (i = 0; i < 9; i++) {      /* what does the next one hang on: the key, the name or the lock? */
        static const LONG key[] = { 1, 99999, 0, -1, 880, 0, 0, 0, 0 };
        P(ACTION_EXAMINE_OBJECT, x, MKBADDR(fib), 0, 0); for (a = 0; a < 3; a++) P(ACTION_EXAMINE_NEXT, x, MKBADDR(fib), 0, 0);
        if (i < 5) fib->fib_DiskKey = key[i]; else if (i == 5) memset(fib->fib_FileName, 0, 32); else if (i == 6) strcpy(fib->fib_FileName, "\7file007"); else if (i == 7) fib->fib_DirEntryType = 0; else { P(ACTION_EXAMINE_OBJECT, x, MKBADDR(fib), 0, 0); }
        P(ACTION_EXAMINE_NEXT, x, MKBADDR(fib), 0, 0); printf("changed %d: %ld err %ld", i, r1, r2); if (r1) show(""); else printf("\n");
    } unlock(x);
}
static void odd(void)
{
    static const UWORD t[] = { 2, 4, 6, 10, 11, 12, 13, 14, 20, 35, 99, 500, 994, 995, 996, 997, 998, 999, 1000, 1002, 1003, 1009, 1010, 1011, 1012, 1032, 1035, 1037, 1038, 3000, 4196, 4202, 5555 }; int i;
    for (i = 0; i < sizeof(t) / 2; i++) { P(t[i], 0, 0, 0, 0); printf("packet %d: %ld err %ld\n", t[i], r1, r1 ? 0 : r2); fflush(stdout); }
}
static ULONG ticks(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static void speed(void)
{
    static const LONG n[] = { 100000, 8192, 512, 100, 16 }; int i, r; ULONG t, c; BPTR l, x; LONG a;
    for (i = 0; i < 5; i++) { open_(ACTION_FINDINPUT, 0, "size100000"); a = fh->fh_Arg1; ios = 0; for (t = ticks(), c = r = 0; ticks() - t < 50; r++) { P(ACTION_SEEK, a, 0, -1, 0); while (P(ACTION_READ, a, (LONG)buf, n[i], 0) > 0) c += r1; } t = ticks() - t; printf("read %ld at a time: %ld KB/s, %ld requests a file\n", n[i], c / 1024 * 50 / t, ios / r); P(ACTION_END, a, 0, 0, 0); }
    ios = 0; for (t = ticks(), c = 0; ticks() - t < 50; c++) unlock(lock(0, "Many/file1106", -2)); t = ticks() - t; printf("lock and unlock: %ld/s, %ld requests\n", c * 50 / t, ios / c);
    l = lock(0, "Many", -2); ios = 0; for (t = ticks(), c = r = 0; ticks() - t < 50; r++) { P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); while (P(ACTION_EXAMINE_NEXT, l, MKBADDR(fib), 0, 0)) c++; } t = ticks() - t; printf("list: %ld entries/s, %ld requests a drawer of %ld\n", c * 50 / t, ios / r, c / r); unlock(l);
    open_(ACTION_FINDINPUT, 0, "size100000"); a = fh->fh_Arg1; ios = 0; seed = 5; for (t = ticks(), c = 0; ticks() - t < 50; c++) { P(ACTION_SEEK, a, rnd(99000), -1, 0); P(ACTION_READ, a, (LONG)buf, 100, 0); } t = ticks() - t; printf("jump and read 100: %ld/s, %ld requests in 100\n", c * 50 / t, ios * 100 / c); P(ACTION_END, a, 0, 0, 0); x = 0; (void)x;
}
static void look(const char *s, BPTR l, LONG a)
{
    static struct InfoData i __attribute__((aligned(4))); struct DosList *v; struct FileHandle *k = fh; static struct FileHandle f2 __attribute__((aligned(4)));
    Delay(40); memset(&i, 0, sizeof(i)); P(ACTION_DISK_INFO, MKBADDR(&i), 0, 0, 0); printf("@ %s: DiskInfo %ld err %ld state %ld type %lx blocks %ld used %ld bytes %ld volume %d\n", s, r1, r2, i.id_DiskState, i.id_DiskType, i.id_NumBlocks, i.id_NumBlocksUsed, i.id_BytesPerBlock, i.id_VolumeNode != 0);
    v = LockDosList(LDF_VOLUMES | LDF_READ); while ((v = NextDosEntry(v, LDF_VOLUMES))) { UBYTE *b = BADDR(v->dol_Name); if (!strncmp(b + 1, "TestDisk", 8) || !strncmp(b + 1, "Another", 7)) printf("   volume \"%.*s\" task %d locks %d\n", *b, b + 1, v->dol_Task == port ? 1 : v->dol_Task ? 2 : 0, v->dol_misc.dol_volume.dol_LockList != 0); } UnLockDosList(LDF_VOLUMES | LDF_READ);
    P(ACTION_LOCATE_OBJECT, 0, bstr("Dir1"), -2, 0); printf("   lock: %s %ld", r1 ? "yes" : "no", r2); if (r1) unlock(r1); P(ACTION_CURRENT_VOLUME, 0, 0, 0, 0); printf(", volume %d %ld", r1 != 0, r2); fh = &f2; open_(ACTION_FINDINPUT, 0, "size1024"); printf(", open %ld %ld", r1, r2); if (r1) P(ACTION_END, f2.fh_Arg1, 0, 0, 0); fh = k;
    if (l) { P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); printf(", old lock: examine %ld %ld", r1, r2); P(ACTION_COPY_DIR, l, 0, 0, 0); printf(" dup %s %ld", r1 ? "yes" : "no", r2); if (r1) unlock(r1); P(ACTION_LOCATE_OBJECT, l, bstr("one"), -2, 0); printf(" lock %s %ld", r1 ? "yes" : "no", r2); if (r1) unlock(r1); P(ACTION_INFO, l, MKBADDR(&i), 0, 0); printf(" info %ld %ld", r1, r2); }
    if (a) { P(ACTION_READ, a, (LONG)buf, 100, 0); printf(", old file: %ld %ld", r1, r2); }
    printf("\n"); fflush(stdout);
}
static void change(BOOL gone) { out_ = gone; changes++; if (chint) Cause(chint); }
static void states(BOOL with)
{
    BPTR l = 0; LONG a = 0; UBYTE *root = disk + 880 * 512; ULONG i, s, *q = (ULONG *)root, boot = *(ULONG *)disk;
    ((struct Process *)FindTask(0))->pr_WindowPtr = (APTR)-1;
    if (with) { l = lock(0, "Dir1", -2); open_(ACTION_FINDINPUT, 0, "size100000"); a = fh->fh_Arg1; }
    look("the disk", l, a); prot = TRUE; change(FALSE); look("write protected", l, a); prot = FALSE; change(TRUE); look("taken out", l, a); change(FALSE); look("back", l, a);
    P(ACTION_INHIBIT, -1, 0, 0, 0); res("inhibit"); look("inhibited", l, a); P(ACTION_INHIBIT, 0, 0, 0, 0); res("off"); look("and not any more", l, a);
    change(TRUE); Delay(20); *(ULONG *)disk = 0x12345678; change(FALSE); look("foreign disk", l, a); change(TRUE); Delay(20); *(ULONG *)disk = 0x4b49434b; change(FALSE); look("KICK disk", l, a);
    change(TRUE); Delay(20); *(ULONG *)disk = 0x444f5306; change(FALSE); look("DOS6", l, a); change(TRUE); Delay(20); *(ULONG *)disk = boot; bad_ = TRUE; change(FALSE); look("cannot be read", l, a); bad_ = FALSE;
    if (with) unlock(l); if (with) { P(ACTION_END, a, 0, 0, 0); printf("close: %d %ld\n", r1 != 0, r2); }
    change(TRUE); Delay(20); memcpy(root + 432, "\7Another", 8); q[5] = 0; for (s = i = 0; i < 128; i++) s += q[i]; q[5] = -s; change(FALSE); look("another disk", 0, 0);
}
static void badroot(void) { change(TRUE); Delay(20); disk[880 * 512 + 20] ^= 1; change(FALSE); look("sum of the root wrong", 0, 0); }
/* ---- writing ---- */
static void wr(LONG type, const char *n, LONG l, LONG piece, ULONG k)      /* open, write, close; then what is there */
{
    fflush(stdout);
    LONG a, d, x; fill(buf, l > 0 ? l : 0, k); open_(type, 0, n); printf("open %ld \"%s\": %ld err %ld", type, n, r1, r2); if (!r1) { printf("\n"); return; } a = fh->fh_Arg1;
    for (d = 0; d < l; d += x) { x = l - d < piece ? l - d : piece; P(ACTION_WRITE, a, (LONG)buf + d, x, 0); if (r1 != x) { printf(", write at %ld: %ld err %ld", d, r1, r2); break; } }
    P(ACTION_EXAMINE_FH, a, MKBADDR(fib), 0, 0); printf(", examine %ld size %ld", r1, fib->fib_Size); P(ACTION_END, a, 0, 0, 0); printf(", close %d\n", r1 != 0); P(ACTION_EXAMINE_OBJECT, x = lock(0, n, -2), MKBADDR(fib), 0, 0); if (x) { show("  "); unlock(x); } readall(0, n);
}
static void sk(LONG a, LONG o, LONG m) { fflush(stdout); P(ACTION_SEEK, a, o, m, 0); printf(" seek %ld %ld: %ld/%ld", o, m, r1, r2); }
static void wt(LONG a, LONG l, ULONG k) { fflush(stdout); fill(buf, l > 0 ? l : 0, k); P(ACTION_WRITE, a, (LONG)buf, l, 0); printf(" write %ld: %ld/%ld", l, r1, r1 == l ? 0 : r2); }
static void sz(LONG a, LONG o, LONG m) { fflush(stdout); P(ACTION_SET_FILE_SIZE, a, o, m, 0); printf(" setsize %ld %ld: %ld/%ld", o, m, r1, r2); }
static void files(void)
{
    static const LONG s[] = { 0, 1, 487, 488, 489, 512, 513, 1024, 36864, 36865, 35137, 80000 }, p[] = { 100000, 512, 100, 7000 }; char n[40]; int i; LONG a, b; static struct FileHandle f2 __attribute__((aligned(4))); struct FileHandle *k = fh;
    for (i = 0; i < 12; i++) { sprintf(n, "new%ld", s[i]); wr(ACTION_FINDOUTPUT, n, s[i], p[i & 3], i); }
    wr(ACTION_FINDOUTPUT, "size73729", 700, 100, 3); wr(ACTION_FINDOUTPUT, "size1", 5, 5, 4); wr(ACTION_FINDOUTPUT, "size512", 5, 5, 4); wr(ACTION_FINDOUTPUT, "size100", 5, 5, 4); wr(ACTION_FINDOUTPUT, "Dir1", 5, 5, 4); wr(ACTION_FINDOUTPUT, "", 5, 5, 4); wr(ACTION_FINDOUTPUT, "nosuch/x", 5, 5, 4); wr(ACTION_FINDOUTPUT, "Dir1/new", 5, 5, 4); wr(ACTION_FINDOUTPUT, "hard1", 9, 5, 4); wr(ACTION_FINDOUTPUT, "soft1", 9, 5, 4);
    wr(ACTION_FINDOUTPUT, "1234567890123456789012345678901234", 9, 5, 4); wr(ACTION_FINDOUTPUT, "Dir1/slash/", 9, 5, 4); wr(ACTION_FINDOUTPUT, "SIZE487", 12, 5, 4); wr(ACTION_FINDOUTPUT, "neg", -5, 5, 4);
    wr(ACTION_FINDUPDATE, "size36865", 1000, 300, 7); wr(ACTION_FINDUPDATE, "upd", 1000, 300, 7); wr(ACTION_FINDINPUT, "size1024", 20, 20, 7); wr(ACTION_FINDUPDATE, "nosuch/upd", 1000, 300, 7); wr(ACTION_FINDUPDATE, "size0", 1000, 300, 7);
    open_(ACTION_FINDUPDATE, 0, "size70272"); a = fh->fh_Arg1; printf("jumps:"); sk(a, 500, -1); wt(a, 1000, 1); sk(a, 0, 0); sk(a, 0, 1); wt(a, 3000, 2); sk(a, 0, 0); sk(a, -10, 1); wt(a, 600, 3); wt(a, 0, 3); wt(a, -1, 3); sk(a, 36800, -1); wt(a, 200, 4); sk(a, 0, 0); P(ACTION_END, a, 0, 0, 0); printf("\n"); readall(0, "size70272");
    open_(ACTION_FINDUPDATE, 0, "size73728"); a = fh->fh_Arg1; printf("sizes:"); sk(a, 100, -1); sz(a, 50000, -1); sk(a, 0, 0); sz(a, 50, -1); sk(a, 0, 0); sk(a, 0, 1); sz(a, 60, -1); sz(a, 20, 0); sz(a, -10, 1); sk(a, 0, 1); sk(a, 0, 0); sz(a, -5, -1); sz(a, 0, -1); sk(a, 0, 0); wt(a, 700, 5); sz(a, 512, -1); sk(a, 0, 0); P(ACTION_END, a, 0, 0, 0); printf("\n"); readall(0, "size73728");
    open_(ACTION_FINDUPDATE, 0, "size36864"); a = fh->fh_Arg1; fh = &f2; open_(ACTION_FINDINPUT, 0, "size36864"); printf("two handles: %ld", r1); b = f2.fh_Arg1; fh = k; if (r1) { sk(b, 36000, -1); P(ACTION_READ, b, (LONG)buf, 100, 0); sk(a, 0, 1); wt(a, 5000, 9); sk(b, 0, 1); sk(b, -4000, 1); P(ACTION_READ, b, (LONG)buf, 5000, 0); printf(" read %ld sum %lx", r1, sum(buf, r1)); sz(a, 100, -1); sk(b, 0, 0); P(ACTION_READ, b, (LONG)buf, 5000, 0); printf(" read %ld/%ld", r1, r2); P(ACTION_END, b, 0, 0, 0); } P(ACTION_END, a, 0, 0, 0); printf("\n"); readall(0, "size36864");
    fh = &f2; open_(ACTION_FINDINPUT, 0, "size976"); b = f2.fh_Arg1; fh = k; for (i = 0; i < 3; i++) { static const LONG t[] = { ACTION_FINDINPUT, ACTION_FINDUPDATE, ACTION_FINDOUTPUT }; open_(t[i], 0, "size976"); printf("while open, %ld: %ld/%ld\n", t[i], r1, r2); if (r1) P(ACTION_END, fh->fh_Arg1, 0, 0, 0); } P(ACTION_END, b, 0, 0, 0);
    fh = &f2; open_(ACTION_FINDOUTPUT, 0, "size976"); b = f2.fh_Arg1; fh = k; for (i = 0; i < 3; i++) { static const LONG t[] = { ACTION_FINDINPUT, ACTION_FINDUPDATE, ACTION_FINDOUTPUT }; open_(t[i], 0, "size976"); printf("while written, %ld: %ld/%ld\n", t[i], r1, r2); if (r1) P(ACTION_END, fh->fh_Arg1, 0, 0, 0); } printf("lock: %d", (int)(a = lock(0, "size976", -2)) != 0); printf(" %ld\n", r2); unlock(a); P(ACTION_END, b, 0, 0, 0);
}
/* a file gets longer, its old end in the middle of a block, at the end of one, in the last one of a list block; what stands in the new part nobody promises */
static void del(const char *n);
static void grow(void)
{
    static const LONG o[] = { 0, 1, 300, 487, 488, 489, 511, 512, 513, 1315, 35100, 36800, 36864 }, by[] = { 1, 300, 512, 3625, 40000 }; int i, k; LONG a, x;
    for (i = 0; i < 13; i++) for (k = 0; k < 5; k++) {
        del("grown"); open_(ACTION_FINDOUTPUT, 0, "grown"); printf("%ld + %ld: open %ld", o[i], by[k], r1); if (!r1) { printf("\n"); return; } a = fh->fh_Arg1;
        if (o[i]) wt(a, o[i], i); sz(a, o[i] + by[k], -1); sk(a, 0, 0); sk(a, -1, 1); wt(a, 700, 77); sk(a, 0, -1);
        P(ACTION_READ, a, (LONG)buf, o[i], 0); printf(" read %ld sum %lx", r1, sum(buf, r1 > 0 ? r1 : 0)); sk(a, -700, 1); P(ACTION_READ, a, (LONG)buf, 1000, 0); printf(" end %ld sum %lx", r1, sum(buf, r1 > 0 ? r1 : 0));
        P(ACTION_END, a, 0, 0, 0); P(ACTION_EXAMINE_OBJECT, x = lock(0, "grown", -2), MKBADDR(fib), 0, 0); printf(", size %ld blocks %ld\n", fib->fib_Size, fib->fib_NumBlocks); unlock(x); if (i == 12 && k == 4) del("grown");
    }
}
static void del(const char *n) { P(ACTION_DELETE_OBJECT, 0, bstr(n), 0, 0); printf("delete \"%s\": %ld err %ld\n", n, r1, r1 ? 0 : r2); }
static void ren(const char *a, const char *b) { P(ACTION_RENAME_OBJECT, 0, bstr(a), 0, bstr(b)); printf("rename \"%s\" \"%s\": %ld err %ld\n", a, b, r1, r2); }
static void dir(const char *n) { BPTR l = P(ACTION_CREATE_DIR, 0, bstr(n), 0, 0); printf("makedir \"%s\": %s err %ld", n, l ? "yes" : "no", r2); if (l) { printf(" access %ld", ((struct FileLock *)BADDR(l))->fl_Access); unlock(l); } printf("\n"); }
static void dirs(void)
{
    BPTR l; struct FileHandle *f = fh;
    dir("New"); dir("new"); dir("New/a"); dir("New/a/b"); dir("size1"); dir("nosuch/x"); dir(""); dir("New/"); dir("New/c/"); dir("size1/x"); dir("XYZ:colon"); dir("123456789012345678901234567890xyz"); dir("soft1"); dir("softdir/x"); dir("harddir/x"); dir("a:b:c"); dir("#?"); dir(" ");
    del("New"); del("New/a/b"); del("New/a"); del("New/c"); del("NEW"); del("New"); del(""); del("Many"); del("nosuch"); del("size1/x"); del("size512"); del("size1"); del("Empty/"); del("harddir/x"); del("size0"); del("Umlaut\xe4\xf6"); del("soft1"); del("Many/file007"); del("Many/file1113");
    l = lock(0, "size513", -2); del("size513"); ren("size513", "sz513"); unlock(l); del("sz513"); l = lock(0, "Dir1", -2); del("Dir1"); ren("Dir1", "DirX"); P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); res("examine"); show(""); unlock(l);
    ren("size976", "SIZE976"); ren("size976", "size976"); ren("a", "B"); ren("a", "DirX/a"); ren("DirX/a", "Many/A"); ren("Many/a", "c"); ren("nosuch", "x"); ren("size487", "nosuch/x"); ren("DirX", "DirX/Sub/in"); ren("DirX", "DirX/in"); ren("DirX/Sub", "Sub2"); ren("Sub2", "Many/Sub2"); ren("size488", ""); ren("", "x"); ren("size488", "Many/"); ren("size488", "123456789012345678901234567890123"); ren("softdir", "soft3"); ren("harddir", "hard3"); ren("size512", "s512"); ren("size489", "x:Many/s489"); ren("size511", "Many/s511/");
    open_(ACTION_FINDINPUT, 0, "size1024"); ren("size1024", "open1024"); P(ACTION_READ, fh->fh_Arg1, (LONG)buf, 100, 0); printf("read %ld\n", r1); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); fh = f;
}
static void attrs(void)
{
    static const char *n[] = { "size100", "Dir1", "", "nosuch", "hard1", "soft1", "size512", "Dir1/one", "harddir" }; char c[120]; int i, k; BPTR l; struct DateStamp d = { 6000, 1, 2 };
    for (i = 0; i < 9; i++) { printf("%s:", n[i]); P(ACTION_SET_PROTECT, 0, 0, bstr(n[i]), 0xffff0012 + i); printf(" protect %ld/%ld", r1, r2); P(ACTION_SET_OWNER, 0, 0, bstr(n[i]), 0x00050006 + i); printf(" owner %ld/%ld", r1, r2); P(ACTION_SET_DATE, 0, 0, bstr(n[i]), (LONG)&d); printf(" date %ld/%ld", r1, r2); P(ACTION_SET_COMMENT, 0, 0, bstr(n[i]), bstr("hello")); printf(" comment %ld/%ld\n", r1, r2); if ((l = lock(0, n[i], -2))) { P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); show("  "); unlock(l); } }
    for (i = 78; i < 82; i++) { for (k = 0; k < i; k++) c[k] = 'a' + k % 26; c[i] = 0; P(ACTION_SET_COMMENT, 0, 0, bstr("a"), bstr(c)); printf("comment of %d: %ld/%ld\n", i, r1, r2); if ((l = lock(0, "a", -2))) { P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); show("  "); unlock(l); } }
    for (i = 0; i < 9; i++) {
        LONG a; P(ACTION_SET_PROTECT, 0, 0, bstr("Many/file007"), i == 8 ? 0x8008 : 1 << i); printf("bit %d:", i);
        for (k = 0; k < 3; k++) { static const LONG m[] = { 1005, 1004, 1006 }; open_(m[k], 0, "Many/file007"); printf(" open %ld %ld/%ld", m[k], r1, r2); if (r1) { a = fh->fh_Arg1; wt(a, 10, 1); sk(a, 0, -1); P(ACTION_READ, a, (LONG)buf, 5, 0); printf(" read %ld/%ld", r1, r1 < 0 ? r2 : 0); sz(a, 7, -1); P(ACTION_END, a, 0, 0, 0); } if ((l = lock(0, "Many/file007", -2))) { P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); printf(" prot %lx size %ld", fib->fib_Protection, fib->fib_Size); unlock(l); } }
        printf("\n"); if (i < 4) { ren("Many/file007", "Many/F007"); ren("Many/F007", "Many/file007"); del("Many/file007"); wr(1006, "Many/file007", 20, 20, 1); }
    }
    l = lock(0, "B", -1); ren("B", "BB"); ren("BB", "B"); unlock(l); l = lock(0, "Empty", -1); ren("Empty", "Emp"); ren("Emp", "Empty"); del("Empty"); dir("Empty/x"); wr(1006, "Empty/x", 5, 5, 1); unlock(l);
    l = lock(0, "B", -1); P(ACTION_SET_PROTECT, 0, 0, bstr("B"), 1); res("protect, locked"); P(ACTION_SET_COMMENT, 0, 0, bstr("B"), bstr("x")); res("comment, locked"); P(ACTION_SET_DATE, 0, 0, bstr("B"), (LONG)&d); res("date, locked"); unlock(l); d.ds_Minute = 5000; P(ACTION_SET_DATE, 0, 0, bstr("B"), (LONG)&d); res("odd date"); P(ACTION_SET_PROTECT, 0, 0, bstr("B"), 0x10); l = lock(0, "B", -2); P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); show("  "); unlock(l); wr(ACTION_FINDUPDATE, "B", 5, 5, 1);
}
static void lnk(const char *n, const char *to, LONG soft) { BPTR l = 0; if (!soft && !(l = lock(0, to, -2))) { printf("no %s\n", to); return; } P(ACTION_MAKE_LINK, 0, bstr(n), soft ? (LONG)to : l, soft); printf("link \"%s\" to \"%s\" %ld: %ld err %ld\n", n, to, soft, r1, r2); unlock(l); }
static void longw(void)         /* names and comments that grow and shrink past what fits together */
{
    static const UBYTE len[] = { 1, 30, 31, 60, 100, 106, 107, 31, 5, 106, 40 }, cl[] = { 0, 4, 5, 10, 11, 49, 50, 79 }; int i, k; char a[140], s[300];
    for (k = 0; k < 8; k++) {
        sprintf(a, "L%d", k); wr(1006, a, 30, 30, 1); note(a, cl[k]);
        for (i = 0; i < 11; i++) { strcpy(s, longn('A' + k, len[i])); ren(a, s); strcpy(a, s); if (i == 6) note(a, cl[7 - k]); if (i == 8) note(a, cl[k]); }
        if (k & 1) lnk(longn('p' + k, 90 + k), a, 0); note(longn('p' + k, 90 + k), cl[k]);
        if (k & 2) { del(a); ren(longn('p' + k, 90 + k), longn('q' + k, 105)); }
        if (k == 4) { dir(longn('5', 104)); note(longn('5', 104), 60); sprintf(s, "%s/%s", longn('5', 104), longn('6', 100)); ren(a, s); note(s, 79); }
    }
    del(longn('B', 40)); del(longn('5', 104)); for (i = 0; i < 12; i++) { del(longn('n' + i, 100)); del(longn('a' + i, 107)); }
}
static void links(void)
{
    lnk("l1", "size100", 0); lnk("Dir1/l2", "size100", 0); lnk("l1", "size1", 0); lnk("size1", "size100", 0); lnk("nosuch/l", "size100", 0); lnk("l3", "l1", 0); lnk("l4", "hard1", 0); lnk("ld", "Dir1", 0); lnk("ld/in", "Dir1", 0); lnk("Dir1/Sub/up", "Dir1", 0); lnk("lr", "", 0); lnk("s1", "a/b/c", 1); lnk("s1", "x", 1); lnk("s2", "", 1); lnk("s3", "Work:some/where", 1); lnk("s4", "size1", 1); lnk("softdir/x", "size1", 1);
    walk(); del("size100"); walk(); del("hard1"); del("l1"); wr(ACTION_FINDOUTPUT, "Dir1/hard2", 1000, 100, 5); walk(); del("Dir1/hard2"); del("Dir1/l2"); del("l3"); del("l4"); lnk("l5", "l4", 0); del("ld"); del("harddir"); ren("l3", "l6"); ren("l4", "Dir1/l4"); ren("s1", "Dir1/s1"); del("Dir1/s1"); del("s3"); del("Dir1/Sub/two"); lnk("l7", "Dir1/Sub", 0); del("Dir1/Sub"); walk(); del("harddir"); del("l7");
}
static void full(void)
{
    LONG a = 0, n = 0, w = 0; int i; char s[20]; static struct InfoData d __attribute__((aligned(4))); fill(buf, 100000, 1);
    open_(ACTION_FINDOUTPUT, 0, "big"); a = fh->fh_Arg1; for (i = 0; i < 100; i++) { P(ACTION_WRITE, a, (LONG)buf, 20000, 0); if (r1 != 20000) break; n += r1; } printf("big: more than 100000 %d, end %ld err %ld\n", n > 100000, r1, r2); P(ACTION_SEEK, a, 0, 1, 0); P(ACTION_SEEK, a, 0, 0, 0); printf("size a whole number of pieces %d\n", (int)(r1 % 20000)); P(ACTION_WRITE, a, (LONG)buf, 60000, 0); res("again"); P(ACTION_END, a, 0, 0, 0); printf("close %d\n", r1 != 0);
    for (i = 0; i < 100; i++) { sprintf(s, "f%d", i); open_(ACTION_FINDOUTPUT, 0, s); if (!r1) { a = 0; break; } P(ACTION_WRITE, fh->fh_Arg1, (LONG)buf, 100, 0); a = r1; w = r2; P(ACTION_END, fh->fh_Arg1, 0, 0, 0); if (a != 100) break; } printf("small ones: end %ld err %ld, write %ld err %ld\n", r1, r2, a, w);
    for (i = 0; i < 50; i++) { P(ACTION_CREATE_DIR, 0, bstr("no room"), 0, 0); if (!r1) break; unlock(r1); P(ACTION_RENAME_OBJECT, 0, bstr("no room"), 0, bstr((sprintf(s, "d%d", i), s))); } printf("makedir: err %ld\n", r2);
    P(ACTION_DISK_INFO, MKBADDR(&d), 0, 0, 0); printf("free: %ld\n", d.id_NumBlocks - d.id_NumBlocksUsed <= 2 ? 0 : d.id_NumBlocks - d.id_NumBlocksUsed); del("big"); wr(ACTION_FINDOUTPUT, "after", 50000, 9000, 2);
}
static void label(void)
{
    static const char *n[] = { "New name", "", "a:b", "123456789012345678901234567890123", "with/slash", "TestDisk" }; int i;
    for (i = 0; i < 6; i++) { P(ACTION_RENAME_DISK, bstr(n[i]), 0, 0, 0); fflush(stdout); printf("relabel \"%s\": %ld err %ld\n", n[i], r1, r2); info(); }
    P(ACTION_FORMAT, bstr("x"), 0x444f5301, 0, 0); res("format, in use"); P(ACTION_INHIBIT, -1, 0, 0, 0); for (i = 0; i < 6; i++) { fflush(stdout); P(ACTION_FORMAT, bstr(i ? "Formatted" : ""), 0x444f5300 + i, 0, 0); res("format"); }
    P(4200, 0, 0, 0, 0); res("serialize, inhibited"); P(ACTION_INHIBIT, 0, 0, 0, 0); Delay(20); printf("type on disk %lx\n", *(ULONG *)disk); info(); P(ACTION_INHIBIT, -1, 0, 0, 0); P(ACTION_FORMAT, bstr("a:b"), 0x444f5301, 0, 0); res("format, bad name"); P(ACTION_INHIBIT, 0, 0, 0, 0); Delay(20); printf("type on disk %lx\n", *(ULONG *)disk); P(ACTION_INHIBIT, -1, 0, 0, 0); P(ACTION_FORMAT, bstr("Last"), 0x444f5300 + (*(ULONG *)disk & 7 ? 3 : 1), 0, 0); P(ACTION_INHIBIT, 0, 0, 0, 0); Delay(20); info(); walk(); wr(ACTION_FINDOUTPUT, "x", 1000, 100, 1);
    P(4200, 0, 0, 0, 0); res("serialize"); P(ACTION_WRITE_PROTECT, -1, 1234, 0, 0); res("protect"); wr(ACTION_FINDOUTPUT, "y", 1000, 100, 1); del("x"); info(); P(ACTION_WRITE_PROTECT, 0, 99, 0, 0); res("wrong key"); P(ACTION_WRITE_PROTECT, 0, 1234, 0, 0); r2 = 0; res("right key"); wr(ACTION_FINDOUTPUT, "z", 100, 100, 1); Delay(200); prot = TRUE; changes++; if (chint) Cause(chint); Delay(30); wr(ACTION_FINDOUTPUT, "y", 1000, 100, 1); del("x"); dir("x2"); info(); prot = FALSE; changes++; if (chint) Cause(chint); Delay(30);
}
static void modes(void)
{
    static const LONG m[] = { 1004, 1005, 1006, -1, -2, 7 }; int i, k; LONG a; BPTR l;
    for (k = 0; k < 2; k++) for (i = 0; i < 6; i++) { open_(k ? 1006 : 1005, 0, "size1024"); a = MKBADDR(fh); P(ACTION_CHANGE_MODE, CHANGE_FH, a, m[i], 0); printf("file %d to %ld: %ld/%ld", k, m[i], r1, r2); l = lock(0, "size1024", -2); printf(" lock %d\n", l != 0); unlock(l); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); }
    for (i = 0; i < 6; i++) { l = lock(0, "Dir1", -2); P(ACTION_CHANGE_MODE, CHANGE_LOCK, l, m[i], 0); printf("lock to %ld: %ld/%ld access %ld\n", m[i], r1, r2, ((struct FileLock *)BADDR(l))->fl_Access); unlock(l); }
    l = lock(0, "Dir1", -2); a = lock(0, "Dir1", -2); P(ACTION_CHANGE_MODE, CHANGE_LOCK, l, -1, 0); res("two, one alone"); unlock(a); unlock(l);
}
static int lastly = 0;
static void rndwrite(ULONG s, int n, BOOL lk)
{
    static const char *nm[] = { "r1", "r2", "R3", "long name of a file 1", "Dir1/r1", "Dir1/r2", "Many/r1", "New/r1", "New/In/r2", "New/r5", "x", "Y", "Dir1/Sub/z" }, *dn[] = { "New", "New/In", "Dir1/d", "d", "Many/d", "New/r5" }; static struct FileHandle f[3] __attribute__((aligned(4))); BOOL op[3] = { 0, 0, 0 }; int i, k; LONG l; ULONG j; const char *a, *b; char c[80]; struct FileHandle *keep = fh;
    seed = s;
    for (i = 0; i < n; i++) {
        a = rnd(6) ? nm[rnd(13)] : dn[rnd(6)]; b = rnd(6) ? nm[rnd(13)] : dn[rnd(6)]; k = rnd(20); if (!lk && (k == 13 || k == 14)) k = 0; l = rnd(3) ? rnd(3000) : rnd(30000); if (!rnd(4)) l = l / 512 * 512; j = rnd(3); printf("%d: ", i); if (!(i & 7) || i > lastly) fflush(stdout);
        switch (k) {
        case 0: case 1: case 2: case 3: open_(ACTION_FINDOUTPUT, 0, a); printf("make %s %ld: %ld/%ld", a, l, r1, r2); if (r1) { fill(buf, l, i); P(ACTION_WRITE, fh->fh_Arg1, (LONG)buf, l, 0); printf(" %ld/%ld", r1, r1 == l ? 0 : r2); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); } printf("\n"); break;
        case 4: case 5: del(a); break;
        case 6: case 7: ren(a, b); break;
        case 8: case 9: dir(dn[rnd(6)]); break;
        case 10: for (l = 0, k = rnd(79); l < k; l++) c[l] = 'A' + (l + i) % 26; c[l] = 0; P(ACTION_SET_COMMENT, 0, 0, bstr(a), bstr(c)); printf("comment %s %ld: %ld/%ld\n", a, l, r1, r2); break;
        case 11: P(ACTION_SET_PROTECT, 0, 0, bstr(a), rnd(8) ? 0 : 1 << rnd(4)); printf("protect %s: %ld/%ld\n", a, r1, r2); break;
        case 12: when.ds_Tick = rnd(3000); P(ACTION_SET_DATE, 0, 0, bstr(a), (LONG)&when); printf("date %s: %ld/%ld\n", a, r1, r2); break;
        case 13: lnk(b, a, 0); break;
        case 14: lnk(b, a, 1); break;
        case 15: fh = &f[j]; if (op[j]) { P(ACTION_END, fh->fh_Arg1, 0, 0, 0); printf("close %ld\n", j); op[j] = FALSE; } else { open_(rnd(2) ? ACTION_FINDUPDATE : ACTION_FINDINPUT, 0, a); op[j] = r1 != 0; printf("open %ld %s: %ld/%ld\n", j, a, r1, r2); } fh = keep; break;
        default: if (!op[j]) { printf("-\n"); break; } P(ACTION_SEEK, f[j].fh_Arg1, l, rnd(2) ? -1 : 0, 0); printf("%ld seek %ld: %ld/%ld", j, l, r1, r2); if (k == 16) { if (!rnd(3)) { P(ACTION_SET_FILE_SIZE, f[j].fh_Arg1, -(l / 2), 1, 0); printf(" size -%ld: %ld/%ld", l / 2, r1, r2); if (r1 > 0) { P(ACTION_SEEK, f[j].fh_Arg1, 0, 1, 0); } } }
            else if (k < 19) { l = rnd(3) ? rnd(2000) : rnd(40000); fill(buf + 1, l, i); P(ACTION_WRITE, f[j].fh_Arg1, (LONG)buf + (rnd(3) ? 0 : 1), l, 0); printf(" write %ld: %ld/%ld", l, r1, r1 == l ? 0 : r2); }
            else { P(ACTION_READ, f[j].fh_Arg1, (LONG)buf, l, 0); printf(" read %ld: %ld/%ld", l, r1, r2); if (r1 > 0) printf(" %lx", sum(buf, r1)); } printf("\n");
        }
    }
    for (j = 0; j < 3; j++) if (op[j]) P(ACTION_END, f[j].fh_Arg1, 0, 0, 0);
}
static void save(void)
{
    if (chunk) { BPTR f; ULONG i; P(ACTION_FLUSH, 0, 0, 0, 0); if ((f = Open("Test:after.big", MODE_NEWFILE))) { Write(f, &size, 4); for (i = 0; i < nchunk; i++) if (chunk[i]) { Write(f, &i, 4); Write(f, chunk[i], 2048); } Close(f); } return; }
    BPTR f; P(ACTION_FLUSH, 0, 0, 0, 0); Delay(250); if ((f = Open("Test:after.adf", MODE_NEWFILE))) { Write(f, shadow ? shadow : disk, size); Close(f); }
}
static void big(void)
{
    ULONG t0 = ticks();
#define T(s) do { if (logio) printf("[%s %ld]", s, ticks() - t0); fflush(stdout); t0 = ticks(); } while (0)
    int i; char s[40]; LONG a, d; info(); unlock(P(ACTION_CREATE_DIR, 0, bstr("Many"), 0, 0));
    for (i = 0; i < 150; i++) { sprintf(s, "Many/file %d", i); open_(ACTION_FINDOUTPUT, 0, s); if (!r1) { res(s); break; } fill(buf, i * 17, i); P(ACTION_WRITE, fh->fh_Arg1, (LONG)buf, i * 17, 0); if (r1 != i * 17) res("write"); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); }
    T("150 files"); open_(ACTION_FINDOUTPUT, 0, "large"); a = fh->fh_Arg1; fill(buf, 200000, 1); for (i = 0; i < 20; i++) { P(ACTION_WRITE, a, (LONG)buf + i * 2, 150000 - i, 0); if (r1 != 150000 - i) res("write"); }
    T("3 MB"); for (i = 0; i < 40; i++) { d = rnd(2900000); P(ACTION_SEEK, a, d, -1, 0); P(ACTION_WRITE, a, (LONG)buf, rnd(9000), 0); } P(ACTION_SEEK, a, 0, -1, 0); { ULONG q = 0, n = 0; while ((d = P(ACTION_READ, a, (LONG)buf, 65536, 0)) > 0) { q = q * 3 + sum(buf, d); n += d; } T("jumps, read"); printf("read %ld sum %lx\n", n, q); }
    sz(a, 1000001, -1); T("shorter"); P(ACTION_END, a, 0, 0, 0); printf("\n"); open_(ACTION_FINDOUTPUT, 0, "reserved"); a = fh->fh_Arg1; sz(a, 25000000, -1); T("longer"); sk(a, 0, 0); sz(a, 20000000, -1); T("5 MB shorter"); P(ACTION_END, a, 0, 0, 0); printf("\n"); del("Many/file 7"); info();
    unlock(P(ACTION_CREATE_DIR, 0, bstr("after"), 0, 0)); P(ACTION_FLUSH, 0, 0, 0, 0); Delay(150); P(ACTION_INHIBIT, -1, 0, 0, 0); P(ACTION_INHIBIT, 0, 0, 0, 0); Delay(50); info(); { BPTR l = lock(0, "Many", -2); int n = 0; P(ACTION_EXAMINE_OBJECT, l, MKBADDR(fib), 0, 0); while (P(ACTION_EXAMINE_NEXT, l, MKBADDR(fib), 0, 0)) n += fib->fib_Size; unlock(l); printf("sizes %d\n", n); }
}
static ULONG *root_(void) { return (ULONG *)(disk + 880 * 512); }
static void sums(ULONG *b, int at) { ULONG s = 0; int i; b[at] = 0; for (i = 0; i < 128; i++) s += b[i]; b[at] = -s; }
static void repair(int how)      /* 0: wait; 1: write at once; 2: a block that two files have */
{
    ULONG *r = root_(), *m; int i; BPTR l; LONG a, b;
    if (how == 2) { l = lock(0, "size1024", -2); a = ((struct FileLock *)BADDR(l))->fl_Key; unlock(l); l = lock(0, "size1000", -2); b = l ? ((struct FileLock *)BADDR(l))->fl_Key : 0; if (!b) { unlock(l); l = lock(0, "size513", -2); b = ((struct FileLock *)BADDR(l))->fl_Key; } unlock(l); }
    P(ACTION_INHIBIT, -1, 0, 0, 0); m = (ULONG *)disk + r[128 - 49] * 128; r[128 - 50] = 0; sums(r, 5); for (i = 1; i < 128; i++) m[i] = how == 1 ? ~0 : 0; sums(m, 0);
    if (how == 2) { ULONG *x = (ULONG *)disk + a * 128, *y = (ULONG *)disk + b * 128; x[77] = y[77]; sums(x, 5); }
    P(ACTION_INHIBIT, 0, 0, 0, 0); if (how != 1) Delay(300); if (how != 1) info(); wr(ACTION_FINDOUTPUT, "after repair", 3000, 700, 1); del("size1"); info();
}
static void wspeed(void)
{
    static const LONG n[] = { 100000, 8192, 512, 100 }; int i, k; ULONG t; LONG a; char s[20]; fill(buf, 100000, 3); P(ACTION_FLUSH, 0, 0, 0, 0); Delay(150);
#define W(what) do { P(ACTION_FLUSH, 0, 0, 0, 0); Delay(150); printf("%s: %ld ticks, %ld requests, %ld steps, %ld blocks written\n", what, t, ios, steps, wrote / 512); if (logio) { ULONG q; for (q = 0; q < ios && q < 4000; q++) printf("  %d %ld at %ld\n", iolog[q].c, iolog[q].len / 512, iolog[q].off >> 9); } fflush(stdout); } while (0)
    for (i = 0; i < 4; i++) { ios = steps = wrote = 0; t = ticks(); for (k = 0; k < 2; k++) { LONG d; open_(ACTION_FINDOUTPUT, 0, k ? "spB" : "spA"); a = fh->fh_Arg1; for (d = 0; d < 100000; d += r1) { P(ACTION_WRITE, a, (LONG)buf, 100000 - d < n[i] ? 100000 - d : n[i], 0); if (r1 <= 0) break; } P(ACTION_END, a, 0, 0, 0); } t = ticks() - t; sprintf(s, "2 x 100000 by %ld", n[i]); W(s); }
    ios = steps = wrote = 0; t = ticks(); P(ACTION_DELETE_OBJECT, 0, bstr("spA"), 0, 0); P(ACTION_DELETE_OBJECT, 0, bstr("spB"), 0, 0); t = ticks() - t; W("delete two large ones");
    ios = steps = wrote = 0; t = ticks(); for (k = 0; k < 40; k++) { sprintf(s, "small%d", k); open_(ACTION_FINDOUTPUT, 0, s); P(ACTION_WRITE, fh->fh_Arg1, (LONG)buf, 700, 0); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); P(ACTION_SET_PROTECT, 0, 0, bstr(s), 2); } t = ticks() - t; W("40 small files with protection bits");
    ios = steps = wrote = 0; t = ticks(); for (k = 0; k < 40; k++) { sprintf(s, "small%d", k); P(ACTION_DELETE_OBJECT, 0, bstr(s), 0, 0); } t = ticks() - t; W("delete them");
    ios = steps = wrote = 0; t = ticks(); for (k = 0; k < 20; k++) { sprintf(s, "d%d", k); unlock(P(ACTION_CREATE_DIR, 0, bstr(s), 0, 0)); } t = ticks() - t; W("20 drawers");
}
static void swap(void)          /* another disk while something is not written yet: it must stay as it is */
{
    ULONG *r = root_(), was; LONG a; UBYTE *keep = AllocMem(size, 0); int i; ULONG s;
    wr(ACTION_FINDOUTPUT, "before", 3000, 700, 1); Delay(100); /* a second of rest: "before" must be on the disk now */ open_(ACTION_FINDOUTPUT, 0, "half"); a = fh->fh_Arg1; fill(buf, 5000, 1); P(ACTION_WRITE, a, (LONG)buf, 5000, 0); res("write");
    change(TRUE); Delay(20); CopyMem(disk, keep, size); memcpy((UBYTE *)r + 432, "\7Another", 8); r[128 - 50] = ~0; sums(r, 5); for (s = i = 0; i < size / 4; i++) s = s * 5 + ((ULONG *)disk)[i]; was = s; change(FALSE); Delay(50);
    P(ACTION_WRITE, a, (LONG)buf, 5000, 0); printf("write to a disk that is away: %ld\n", r1); P(ACTION_END, a, 0, 0, 0); Delay(150); for (s = i = 0; i < size / 4; i++) s = s * 5 + ((ULONG *)disk)[i]; printf("the other disk is as it was: %d\n", s == was);
    change(TRUE); Delay(20); CopyMem(keep, disk, size); change(FALSE); Delay(300); FreeMem(keep, size); wr(ACTION_FINDOUTPUT, "later", 100, 100, 1);
    open_(ACTION_FINDOUTPUT, 0, "quick"); P(ACTION_WRITE, fh->fh_Arg1, (LONG)buf, 5000, 0); change(TRUE); change(FALSE); Delay(20); P(ACTION_WRITE, fh->fh_Arg1, (LONG)buf, 500, 0); res("the same disk again"); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); 
}
static void rndread(ULONG s, int n)
{
    static struct FileHandle f[4] __attribute__((aligned(4))); static const char *q[] = { "size100000", "size73729", "size36865", "size513" }; int i, k; LONG a, b; seed = s;
    for (i = 0; i < 4; i++) { fh = &f[i]; open_(ACTION_FINDINPUT, 0, q[i]); }
    for (i = 0; i < n; i++) { k = rnd(4); if (rnd(2)) { a = rnd(110000) - 5000; b = rnd(3) - 1; if (b == 1) a = -a; if (rnd(2)) a = a / 512 * 512; P(ACTION_SEEK, f[k].fh_Arg1, a, b, 0); printf("%d seek %ld %ld: %ld/%ld\n", k, a, b, r1, r2); } a = rnd(4) ? rnd(1200) : rnd(60000); b = rnd(4); buf[a + b] = 0x77; P(ACTION_READ, f[k].fh_Arg1, (LONG)buf + b, a, 0); printf("%d read %ld: %ld/%ld %lx %x\n", k, a, r1, r2, r1 > 0 ? sum(buf + b, r1) : 0, buf[a + b]); }
    for (i = 0; i < 4; i++) P(ACTION_END, f[i].fh_Arg1, 0, 0, 0);
}

/* ---- notification: who hears of what ---- */
static BOOL rom_;
#define NW 16
static struct NotifyRequest nr[NW]; static struct MsgPort *np; static int heard[NW], nws;
static void drain(BOOL reply) { struct NotifyMessage *m; while ((m = (struct NotifyMessage *)GetMsg(np))) { int i = m->nm_NReq - nr; if (i >= 0 && i < NW) heard[i]++; else printf(" [strange message]"); if (reply) ReplyMsg(&m->nm_ExecMessage); } }
static void ev(const char *s)
{
    int i; LONG a = r1, b = r2; Delay(3); drain(TRUE); printf("%s: %s/%ld ->", s, a ? "yes" : "no", a ? 0 : b);
    for (i = 0; i < NW; i++) if (heard[i]) { printf(" %s", nr[i].nr_FullName); if (heard[i] > 1) printf("*%d", heard[i]); heard[i] = 0; }
    printf("\n"); fflush(stdout); Delay(1);
}
static int watch(const char *n, ULONG flags)
{
    struct NotifyRequest *q = &nr[nws]; memset(q, 0, sizeof(*q)); q->nr_Name = q->nr_FullName = (STRPTR)n; q->nr_Flags = flags; q->nr_Handler = port;
    if (flags & NRF_SEND_SIGNAL) { q->nr_stuff.nr_Signal.nr_Task = FindTask(0); q->nr_stuff.nr_Signal.nr_SignalNum = SIGBREAKB_CTRL_E; } else q->nr_stuff.nr_Msg.nr_Port = np;
    P(ACTION_ADD_NOTIFY, (LONG)q, 0, 0, 0); printf("add \"%s\" %lx: %ld/%ld flags %lx", n, flags, r1, r2, q->nr_Flags); Delay(2); drain(TRUE); printf(" at once %d\n", heard[nws]); heard[nws] = 0;
    if (r1) return nws++;
    memset(q, 0, sizeof(*q)); return -1;
}
static void unwatch(int i) { P(ACTION_REMOVE_NOTIFY, (LONG)&nr[i], 0, 0, 0); printf("remove \"%s\" flags %lx count %ld\n", nr[i].nr_FullName, nr[i].nr_Flags, nr[i].nr_MsgCount); fflush(stdout); }
static void put(LONG type, const char *n, LONG l) { LONG a; if (!open_(type, 0, n)) { ev(n); return; } a = fh->fh_Arg1; ev(type == ACTION_FINDOUTPUT ? "  new" : type == ACTION_FINDINPUT ? "  old" : "  update"); if (l >= 0) { fill(buf, l, 3); P(ACTION_WRITE, a, (LONG)buf, l, 0); ev("  write"); } P(ACTION_END, a, 0, 0, 0); ev("  close"); }
#define DO(t, a, b, c, d, s) P(t, a, b, c, d); ev(s)
static void notify(void)
{
    LONG a, b; BPTR l; static struct DateStamp d = { 6000, 1, 2 };
    np = CreateMsgPort(); nws = 0;
    watch("XYZ:size100", 1); watch("XYZ:", 1); watch("XYZ:Dir1", 1); watch("XYZ:Dir1/one", 1); watch("XYZ:notthere", 1); watch("XYZ:Dir1/Sub", 1); watch("XYZ:hard1", 1); watch("xyz:SIZE100", 1); watch("XYZ:nodir/x", 1); watch("TestDisk:Dir1/", 1); watch("XYZ:Dir1/new", 1);
    watch("XYZ:soft1", 1); watch("size100", 1); watch("XYZ:harddir", 1);
    printf("- read\n"); put(ACTION_FINDINPUT, "size100", -1); l = lock(0, "size100", ACCESS_READ); ev("lock"); unlock(l); ev("unlock");
    printf("- new file\n"); put(ACTION_FINDOUTPUT, "notthere", 10); printf("- again\n"); put(ACTION_FINDOUTPUT, "notthere", 700); printf("- empty\n"); put(ACTION_FINDOUTPUT, "notthere", -1);
    printf("- update, write\n"); put(ACTION_FINDUPDATE, "size100", 5); printf("- update, nothing\n"); put(ACTION_FINDUPDATE, "size100", -1); printf("- update, write 0\n"); put(ACTION_FINDUPDATE, "size100", 0); printf("- old, write\n"); put(ACTION_FINDINPUT, "size100", 200);
    printf("- another file\n"); put(ACTION_FINDOUTPUT, "size1024", 10); printf("- in a drawer\n"); put(ACTION_FINDOUTPUT, "Dir1/one", 20); put(ACTION_FINDOUTPUT, "Dir1/new", 20); put(ACTION_FINDOUTPUT, "Dir1/other", 20); printf("- deeper\n"); put(ACTION_FINDOUTPUT, "Dir1/Sub/two", 20);
    printf("- through links\n"); put(ACTION_FINDUPDATE, "hard1", 20); put(ACTION_FINDUPDATE, "Dir1/hard2", 20); put(ACTION_FINDOUTPUT, "harddir/two", 20);
    printf("- size\n"); open_(ACTION_FINDUPDATE, 0, "size100"); a = fh->fh_Arg1; DO(ACTION_SET_FILE_SIZE, a, 50, OFFSET_BEGINNING, 0, "shorter"); DO(ACTION_SET_FILE_SIZE, a, 50, OFFSET_BEGINNING, 0, "same"); open_(ACTION_FINDUPDATE, 0, "size100"); b = fh->fh_Arg1; fill(buf, 9, 1); DO(ACTION_WRITE, b, (LONG)buf, 9, 0, "second writes");
    DO(ACTION_END, a, 0, 0, 0, "first closed"); DO(ACTION_END, b, 0, 0, 0, "second closed"); DO(ACTION_FLUSH, 0, 0, 0, 0, "flush");
    printf("- attributes\n"); DO(ACTION_SET_PROTECT, 0, 0, bstr("size100"), 2, "protect"); DO(ACTION_SET_PROTECT, 0, 0, bstr("size100"), 0, "protect"); DO(ACTION_SET_COMMENT, 0, 0, bstr("size100"), bstr("note"), "comment"); DO(ACTION_SET_DATE, 0, 0, bstr("size100"), (LONG)&d, "date"); DO(ACTION_SET_OWNER, 0, 0, bstr("size100"), 5, "owner"); DO(ACTION_SET_OWNER, 0, 0, bstr("size100"), 0, "owner");
    DO(ACTION_SET_COMMENT, 0, 0, bstr("Dir1"), bstr("note"), "comment on a drawer"); DO(ACTION_SET_PROTECT, 0, 0, bstr("Dir1/one"), 0, "protect in a drawer"); DO(ACTION_SET_COMMENT, 0, 0, bstr("nothing"), bstr("note"), "comment on nothing");
    printf("- names\n"); DO(ACTION_RENAME_OBJECT, 0, bstr("size100"), 0, bstr("other"), "size100 -> other"); put(ACTION_FINDUPDATE, "other", 3); DO(ACTION_RENAME_OBJECT, 0, bstr("other"), 0, bstr("size100"), "other -> size100"); DO(ACTION_RENAME_OBJECT, 0, bstr("size100"), 0, bstr("Size100"), "size100 -> Size100");
    DO(ACTION_RENAME_OBJECT, 0, bstr("Dir1/new"), 0, bstr("moved"), "Dir1/new -> moved"); DO(ACTION_RENAME_OBJECT, 0, bstr("moved"), 0, bstr("Dir1/new"), "moved -> Dir1/new"); DO(ACTION_RENAME_OBJECT, 0, bstr("Dir1"), 0, bstr("Dir9"), "Dir1 -> Dir9"); put(ACTION_FINDOUTPUT, "Dir9/one", 20); put(ACTION_FINDOUTPUT, "Dir9/Sub/two", 20); DO(ACTION_RENAME_OBJECT, 0, bstr("Dir9"), 0, bstr("Dir1"), "Dir9 -> Dir1"); put(ACTION_FINDOUTPUT, "Dir1/one", 21);
    printf("- drawers\n"); l = P(ACTION_CREATE_DIR, 0, bstr("nodir"), 0, 0); ev("makedir nodir"); unlock(l); ev("unlock"); put(ACTION_FINDOUTPUT, "nodir/x", 5); DO(ACTION_DELETE_OBJECT, 0, bstr("nodir/x"), 0, 0, "delete nodir/x"); DO(ACTION_DELETE_OBJECT, 0, bstr("nodir"), 0, 0, "delete nodir"); l = P(ACTION_CREATE_DIR, 0, bstr("Dir1/D"), 0, 0); ev("makedir Dir1/D"); unlock(l); ev("unlock"); l = P(ACTION_CREATE_DIR, 0, bstr("Dir1/new"), 0, 0); ev("makedir, exists");
    printf("- links\n"); l = lock(0, "size1", ACCESS_READ); DO(ACTION_MAKE_LINK, 0, bstr("Dir1/hx"), l, 0, "hard link"); unlock(l); DO(ACTION_MAKE_LINK, 0, bstr("Dir1/sx"), (LONG)"size1", 1, "soft link"); DO(ACTION_DELETE_OBJECT, 0, bstr("Dir1/hx"), 0, 0, "delete hard link"); DO(ACTION_DELETE_OBJECT, 0, bstr("Dir1/sx"), 0, 0, "delete soft link");
    printf("- delete\n"); DO(ACTION_DELETE_OBJECT, 0, bstr("notthere"), 0, 0, "notthere"); DO(ACTION_DELETE_OBJECT, 0, bstr("notthere"), 0, 0, "again"); DO(ACTION_DELETE_OBJECT, 0, bstr("Dir1/new"), 0, 0, "Dir1/new"); DO(ACTION_DELETE_OBJECT, 0, bstr("hard1"), 0, 0, "hard1"); DO(ACTION_DELETE_OBJECT, 0, bstr("size100"), 0, 0, "size100, has a link"); put(ACTION_FINDOUTPUT, "size100", 5);
}
static void notdisk(void)
{
    int i; LONG a, b; BPTR l; np = CreateMsgPort(); nws = 0; watch("XYZ:size100", 1); watch("XYZ:", 1); watch("XYZ:Dir1/one", 1); watch("TestDisk:size1", 1); watch("XYZ:late", 1); watch("XYZ:late/x", 1); watch("XYZ:Empty", 1);
    printf("- two handles\n"); open_(ACTION_FINDUPDATE, 0, "size100"); a = fh->fh_Arg1; open_(ACTION_FINDINPUT, 0, "size100"); b = fh->fh_Arg1; fill(buf, 9, 1); DO(ACTION_WRITE, a, (LONG)buf, 9, 0, "first writes"); DO(ACTION_END, a, 0, 0, 0, "first closed"); DO(ACTION_END, b, 0, 0, 0, "second closed");
    open_(ACTION_FINDUPDATE, 0, "size100"); a = fh->fh_Arg1; open_(ACTION_FINDINPUT, 0, "size100"); b = fh->fh_Arg1; DO(ACTION_WRITE, a, (LONG)buf, 9, 0, "first writes"); DO(ACTION_END, b, 0, 0, 0, "second closed"); DO(ACTION_END, a, 0, 0, 0, "first closed");
    open_(ACTION_FINDUPDATE, 0, "size100"); a = fh->fh_Arg1; DO(ACTION_SET_FILE_SIZE, a, 5, OFFSET_BEGINNING, 0, "shorter"); DO(ACTION_END, a, 0, 0, 0, "closed"); open_(ACTION_FINDUPDATE, 0, "size100"); a = fh->fh_Arg1; DO(ACTION_SET_FILE_SIZE, a, 900, OFFSET_BEGINNING, 0, "longer"); DO(ACTION_END, a, 0, 0, 0, "closed");
    printf("- a drawer that comes later\n"); l = P(ACTION_CREATE_DIR, 0, bstr("late"), 0, 0); ev("makedir"); unlock(l); ev("unlock"); put(ACTION_FINDOUTPUT, "late/x", 5); DO(ACTION_DELETE_OBJECT, 0, bstr("late/x"), 0, 0, "delete late/x"); DO(ACTION_DELETE_OBJECT, 0, bstr("late"), 0, 0, "delete late"); DO(ACTION_DELETE_OBJECT, 0, bstr("Empty"), 0, 0, "delete Empty");
    DO(ACTION_RENAME_OBJECT, 0, bstr("Many"), 0, bstr("Empty"), "Many -> Empty"); put(ACTION_FINDOUTPUT, "Empty/x", 5);
    printf("- the disk\n"); DO(ACTION_RENAME_DISK, bstr("Other"), 0, 0, 0, "relabel"); DO(ACTION_RENAME_DISK, bstr("TestDisk"), 0, 0, 0, "relabel"); DO(ACTION_INHIBIT, -1, 0, 0, 0, "inhibit"); DO(ACTION_INHIBIT, 0, 0, 0, 0, "inhibit off"); Delay(20); ev("later"); put(ACTION_FINDOUTPUT, "size100", 6);
    P(ACTION_FLUSH, 0, 0, 0, 0); Delay(20); change(TRUE); Delay(30); ev("disk out"); change(FALSE); Delay(30); ev("disk in"); put(ACTION_FINDOUTPUT, "size100", 7); put(ACTION_FINDOUTPUT, "Dir1/one", 7);
    printf("- another disk\n"); P(ACTION_FLUSH, 0, 0, 0, 0); Delay(20); change(TRUE); Delay(30); { ULONG *r = root_(); r[128 - 7] ^= 1; sums(r, 5); } change(FALSE); Delay(30); ev("in"); put(ACTION_FINDOUTPUT, "size100", 6); put(ACTION_FINDOUTPUT, "size1", 6); P(ACTION_FLUSH, 0, 0, 0, 0); Delay(20); change(TRUE); Delay(30); { ULONG *r = root_(); r[128 - 7] ^= 1; sums(r, 5); } change(FALSE); Delay(30); ev("the first one again"); put(ACTION_FINDOUTPUT, "size100", 9); put(ACTION_FINDOUTPUT, "size1", 6);
    P(ACTION_FLUSH, 0, 0, 0, 0); Delay(20); change(TRUE); Delay(30); ev("disk out"); for (i = 0; i < nws; i += 5) unwatch(i); change(FALSE); Delay(30); ev("disk in");
    for (i = 0; i < nws; i++) unwatch(i); put(ACTION_FINDOUTPUT, "size100", 8);
}
static void notkind(void)
{
    LONG a, b; struct NotifyMessage *m; int i, k; np = CreateMsgPort();
    printf("- kinds of request\n"); nws = 0; i = watch("XYZ:size1", NRF_SEND_MESSAGE | NRF_NOTIFY_INITIAL); unwatch(i); nws = 0; i = watch("XYZ:nothing", NRF_SEND_MESSAGE | NRF_NOTIFY_INITIAL); if (i >= 0) unwatch(i);
    nws = 0; SetSignal(0, SIGBREAKF_CTRL_E); i = watch("XYZ:size1", NRF_SEND_SIGNAL | NRF_NOTIFY_INITIAL); printf("signal %ld\n", (SetSignal(0, SIGBREAKF_CTRL_E) & SIGBREAKF_CTRL_E) != 0); put(ACTION_FINDOUTPUT, "size1", 1); printf("signal %ld\n", (SetSignal(0, SIGBREAKF_CTRL_E) & SIGBREAKF_CTRL_E) != 0); unwatch(i);
    nws = 0; i = watch("XYZ:size1", 0); unwatch(i); nws = 0; i = watch("XYZ:size1", NRF_SEND_MESSAGE | NRF_SEND_SIGNAL); if (i >= 0) unwatch(i);
    for (k = 0; k < 2; k++) {
        nws = 0; i = watch("XYZ:size1", k ? NRF_SEND_MESSAGE | NRF_WAIT_REPLY : NRF_SEND_MESSAGE); if (i < 0) continue;
        for (a = 0; a < 3; a++) { open_(ACTION_FINDOUTPUT, 0, "size1"); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); Delay(3); printf("  written, count %ld flags %lx\n", nr[i].nr_MsgCount, nr[i].nr_Flags); }
        for (b = 0; b < 6; b++) {
            if (!(m = (struct NotifyMessage *)GetMsg(np))) { printf("  no message\n"); break; }
            printf("  message: class %lx code %x request %d length %d reply port %s type %d\n", m->nm_Class, m->nm_Code, m->nm_NReq == &nr[i], m->nm_ExecMessage.mn_Length, m->nm_ExecMessage.mn_ReplyPort == port ? "the handler's" : m->nm_ExecMessage.mn_ReplyPort ? "another" : "none", m->nm_ExecMessage.mn_Node.ln_Type);
            ReplyMsg(&m->nm_ExecMessage); Delay(3); printf("  answered, count %ld flags %lx\n", nr[i].nr_MsgCount, nr[i].nr_Flags);
        }
        open_(ACTION_FINDOUTPUT, 0, "size1"); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); Delay(3); printf("  again, count %ld\n", nr[i].nr_MsgCount); unwatch(i);
        while ((m = (struct NotifyMessage *)GetMsg(np))) { printf("  left over\n"); ReplyMsg(&m->nm_ExecMessage); } Delay(3); printf("  count %ld\n", nr[i].nr_MsgCount);
    }
    P(ACTION_FLUSH, 0, 0, 0, 0); Delay(20);
    prot = TRUE; change(TRUE); Delay(20); change(FALSE); Delay(30); nws = 0; i = watch("XYZ:size1", 1); if (i >= 0) unwatch(i); prot = FALSE; change(TRUE); Delay(20); nws = 0; i = watch("XYZ:size1", 1); change(FALSE); Delay(30); ev("disk in"); if (i >= 0) { put(ACTION_FINDOUTPUT, "size1", 3); unwatch(i); }
    if (!rom_) { P(ACTION_REMOVE_NOTIFY, (LONG)&nr[15], 0, 0, 0); res("remove, never added"); }        /* 3.1 does not come back */
}

/* ---- record locks ---- */
static struct StandardPacket wp[8]; static struct MsgPort *rp; static BOOL waits[8]; static ULONG since[8];
static const char *ago(int i) { static char b[30]; ULONG t = ticks() - since[i]; (void)b; return t <= 5 ? "at once" : "later"; }
static void got(void) { struct Message *m; while ((m = GetMsg(rp))) { int i = (struct StandardPacket *)m - wp; printf("   answer %d: %ld/%ld %s\n", i, wp[i].sp_Pkt.dp_Res1, wp[i].sp_Pkt.dp_Res2, ago(i)); waits[i] = FALSE; } fflush(stdout); }
static void rl(int i, LONG a, ULONG off, ULONG len, ULONG mode, ULONG t)     /* packet number i; the answer may come later */
{
    struct StandardPacket *p = &wp[i]; static const char *m[] = { "excl", "excl now", "shared", "shared now" };
    memset(p, 0, sizeof(*p)); p->sp_Msg.mn_Node.ln_Name = (char *)&p->sp_Pkt; p->sp_Pkt.dp_Link = &p->sp_Msg; p->sp_Pkt.dp_Port = rp; p->sp_Msg.mn_ReplyPort = rp; p->sp_Pkt.dp_Type = ACTION_LOCK_RECORD; p->sp_Pkt.dp_Arg1 = a; p->sp_Pkt.dp_Arg2 = off; p->sp_Pkt.dp_Arg3 = len; p->sp_Pkt.dp_Arg4 = mode; p->sp_Pkt.dp_Arg5 = t;
    since[i] = ticks(); waits[i] = TRUE; PutMsg(port, &p->sp_Msg); Delay(2); printf(" lock %d: %lu+%lu %s %ld\n", i, off, len, mode < 4 ? m[mode] : "?", t); got();
}
static void ru(LONG a, ULONG off, ULONG len) { P(ACTION_FREE_RECORD, a, off, len, 0); printf(" free %lu+%lu: %ld/%ld\n", off, len, r1, r1 ? 0 : r2); Delay(2); got(); }
static LONG op(const char *n) { open_(ACTION_FINDUPDATE, 0, n); if (!r1) res(n); return fh->fh_Arg1; }
static void cl(LONG a, const char *n) { P(ACTION_END, a, 0, 0, 0); printf(" close %s: %s\n", n, r1 ? "yes" : "no"); Delay(2); got(); }
static void records(void)
{
    LONG a = op("size1024"), b = op("size1024"), c = op("size1024"), o = op("size512"); int i;
    rp = CreateMsgPort(); 
    printf("- together or not\n"); rl(0, a, 0, 10, 0, 0); rl(1, b, 0, 10, 1, 0); rl(1, b, 0, 10, 0, 0); rl(1, b, 0, 10, 3, 0); rl(1, b, 0, 10, 2, 0); rl(1, b, 10, 10, 1, 0); rl(1, b, 9, 1, 1, 0); rl(1, o, 0, 10, 1, 0); rl(1, a, 0, 10, 1, 0); rl(1, a, 5, 10, 3, 0);
    ru(b, 0, 10); ru(a, 0, 5); ru(a, 1, 9); ru(a, 0, 11); ru(a, 0, 10); ru(a, 0, 10); ru(b, 10, 10); ru(o, 0, 10);
    printf("- shared\n"); rl(0, a, 0, 10, 2, 0); rl(1, b, 5, 10, 2, 0); rl(2, c, 0, 100, 3, 0); rl(3, c, 0, 1, 1, 0); rl(3, a, 0, 10, 2, 0); ru(a, 0, 10); ru(a, 0, 10); ru(a, 0, 10); ru(b, 5, 10); ru(c, 0, 100);
    printf("- strange\n"); rl(0, a, 0, 0, 1, 0); rl(1, b, 0, 0, 1, 0); rl(1, b, 0, 5, 1, 0); ru(b, 0, 5); ru(b, 0, 0); ru(a, 0, 0); rl(0, a, 5000, 10, 1, 0); rl(1, b, 5000, 1, 1, 0); ru(a, 5000, 10); ru(b, 5000, 1); rl(0, a, 0xfffffff0, 100, 1, 0); rl(1, b, 0, 10, 1, 0); rl(2, c, 0xfffffff8, 1, 1, 0); ru(a, 0xfffffff0, 100); ru(b, 0, 10); ru(c, 0xfffffff8, 1); rl(0, a, 0, 0xffffffff, 1, 0); rl(1, b, 100, 1, 1, 0); ru(b, 100, 1); ru(a, 0, 0xffffffff);
    rl(0, a, 5, 0, 1, 0); rl(1, b, 0, 10, 1, 0); ru(b, 0, 10); ru(a, 5, 0); rl(0, a, 0, 10, 1, 0); rl(1, b, 5, 0, 1, 0); ru(b, 5, 0); ru(a, 0, 10); rl(0, a, 0x7ffffff0, 0x100, 1, 0); rl(1, b, 0x80000000, 1, 1, 0); ru(b, 0x80000000, 1); ru(a, 0x7ffffff0, 0x100); rl(0, a, 0, 10, 4, 0); ru(a, 0, 10); rl(0, a, 0, 10, 7, 0); ru(a, 0, 10);
    printf("- length 0\n"); rl(0, a, 20, 0, 1, 0); rl(1, b, 19, 1, 1, 0); ru(b, 19, 1); rl(1, b, 20, 1, 1, 0); ru(b, 20, 1); rl(1, b, 21, 1, 1, 0); ru(b, 21, 1); rl(1, b, 5000, 1, 1, 0); ru(b, 5000, 1); ru(a, 20, 0);
    printf("- waiting\n"); rl(0, a, 0, 10, 1, 0); rl(1, b, 0, 10, 0, 50); Delay(80); got(); rl(1, b, 0, 10, 2, 50); Delay(80); got(); rl(1, b, 0, 10, 0, 150); ru(a, 0, 10); rl(0, a, 0, 10, 1, 0); ru(b, 0, 10); ru(a, 0, 10);
    printf("- several\n"); rl(0, a, 0, 10, 1, 0); rl(1, b, 0, 10, 2, 200); rl(2, c, 0, 10, 2, 200); rl(3, b, 5, 1, 0, 200); rl(4, c, 0, 5, 2, 200); ru(a, 0, 10); ru(b, 0, 10); ru(c, 0, 10); Delay(230); got(); ru(b, 5, 1); ru(c, 0, 5);
    printf("- does one that waits keep others out\n"); rl(0, a, 0, 10, 2, 0); rl(1, b, 0, 10, 0, 100); rl(2, c, 0, 10, 2, 0); rl(3, c, 0, 10, 3, 0); ru(c, 0, 10); ru(c, 0, 10); ru(a, 0, 10); Delay(110); got(); ru(b, 0, 10);
    printf("- order\n"); rl(0, a, 0, 10, 1, 0); for (i = 1; i < 5; i++) rl(i, i & 1 ? b : c, 0, 10, 0, 300 - 50 * i); for (i = 0; i < 5; i++) { ru(a, 0, 10); ru(b, 0, 10); ru(c, 0, 10); } Delay(300); got(); ru(b, 0, 10); ru(c, 0, 10);
    printf("- itself\n"); rl(0, a, 0, 10, 1, 0); rl(1, a, 0, 10, 0, 60); Delay(80); got(); rl(1, a, 0, 10, 2, 60); Delay(80); got(); ru(a, 0, 10); ru(a, 0, 10);
    printf("- reading and writing\n"); rl(0, a, 0, 600, 1, 0); P(ACTION_SEEK, b, 0, OFFSET_BEGINNING, 0); P(ACTION_READ, b, (LONG)buf, 100, 0); res("read"); P(ACTION_WRITE, b, (LONG)buf, 10, 0); res("write"); P(ACTION_SET_FILE_SIZE, b, 700, OFFSET_BEGINNING, 0); res("size");
    printf("- closing\n"); rl(1, b, 0, 10, 0, 100); cl(a, "a"); Delay(120); got(); ru(b, 0, 10); rl(1, c, 0, 10, 1, 0); ru(c, 0, 10); a = op("size1024"); rl(0, a, 0, 10, 1, 0); ru(a, 0, 10);
    printf("- the one that waits is closed\n"); rl(0, a, 0, 10, 1, 0); rl(1, b, 0, 10, 0, 100); cl(b, "b"); Delay(120); got(); ru(a, 0, 10); rl(2, c, 0, 10, 1, 0); ru(c, 0, 10); cl(a, "a"); cl(c, "c"); cl(o, "o");
    a = op("size1024"); b = op("size1024"); rl(0, a, 0, 10, 1, 0); rl(1, b, 0, 10, 1, 0); ru(a, 0, 10); cl(a, "a"); cl(b, "b");
    printf("- the longest wait\n"); a = op("size1024"); b = op("size1024"); rl(0, a, 0, 10, 1, 0); rl(1, b, 0, 10, 0, 0xffffffff); Delay(60); got(); rl(2, b, 0, 10, 0, 1); Delay(10); got(); ru(a, 0, 10); ru(b, 0, 10); cl(a, "a"); cl(b, "b");
}
/* nothing is lost: memory, after many rounds */
static void lost(void)
{
    ULONG m0 = 0, m1; int k, i; LONG a, b; struct Message *m; np = CreateMsgPort(); rp = CreateMsgPort();
    for (k = 0; k < 120; k++) {
        if (k == 20) { Delay(80); m0 = AvailMem(0); }
        for (i = 0; i < 4; i++) { memset(&nr[i], 0, sizeof(nr[i])); nr[i].nr_FullName = nr[i].nr_Name = i ? "XYZ:Dir1/one" : "XYZ:Dir1"; nr[i].nr_Flags = i == 2 ? NRF_SEND_MESSAGE | NRF_WAIT_REPLY : NRF_SEND_MESSAGE; nr[i].nr_stuff.nr_Msg.nr_Port = np; P(ACTION_ADD_NOTIFY, (LONG)&nr[i], 0, 0, 0); }
        for (i = 0; i < 2; i++) { open_(ACTION_FINDOUTPUT, 0, "Dir1/one"); P(ACTION_END, fh->fh_Arg1, 0, 0, 0); }
        P(ACTION_REMOVE_NOTIFY, (LONG)&nr[1], 0, 0, 0); while ((m = GetMsg(np))) ReplyMsg(m); for (i = 0; i < 4; i++) if (i != 1) P(ACTION_REMOVE_NOTIFY, (LONG)&nr[i], 0, 0, 0); while ((m = GetMsg(np))) ReplyMsg(m);
        a = op("size1024"); b = op("size1024");
        for (i = 0; i < 6; i++) { struct StandardPacket *p = &wp[i]; memset(p, 0, sizeof(*p)); p->sp_Msg.mn_Node.ln_Name = (char *)&p->sp_Pkt; p->sp_Pkt.dp_Link = &p->sp_Msg; p->sp_Pkt.dp_Port = rp; p->sp_Pkt.dp_Type = ACTION_LOCK_RECORD; p->sp_Pkt.dp_Arg1 = i & 1 ? b : a; p->sp_Pkt.dp_Arg2 = rnd(20); p->sp_Pkt.dp_Arg3 = rnd(20); p->sp_Pkt.dp_Arg4 = rnd(4); p->sp_Pkt.dp_Arg5 = rnd(3); PutMsg(port, &p->sp_Msg); }
        P(ACTION_END, a, 0, 0, 0); P(ACTION_END, b, 0, 0, 0);
        for (i = 0; i < 6; ) { WaitPort(rp); while (GetMsg(rp)) i++; }
    }
    Delay(80); m1 = AvailMem(0); printf("memory: %s\n", m1 + 2000 > m0 ? "the same" : "LOST"); if (m1 + 2000 <= m0) printf("  %ld\n", m0 - m1);
}
static void watched(int n)       /* many are told while much is written: the disk is as without them */
{
    static const char *w[] = { "XYZ:", "XYZ:a", "XYZ:Dir1", "XYZ:Dir1/one", "XYZ:Many", "XYZ:Many/file007", "XYZ:size1", "XYZ:size1024", "XYZ:hard1", "XYZ:Dir1/Sub/two", "XYZ:no", "XYZ:no/thing" }; int i;
    np = CreateMsgPort(); for (nws = i = 0; i < 12; i++) { memset(&nr[i], 0, sizeof(nr[i])); nr[i].nr_FullName = nr[i].nr_Name = (STRPTR)w[i]; nr[i].nr_Flags = NRF_SEND_SIGNAL; nr[i].nr_stuff.nr_Signal.nr_Task = FindTask(0); nr[i].nr_stuff.nr_Signal.nr_SignalNum = SIGBREAKB_CTRL_E; P(ACTION_ADD_NOTIFY, (LONG)&nr[i], 0, 0, 0); if (!r1) res(w[i]); }
    rndwrite(n, 400, FALSE); for (i = 0; i < 12; i++) P(ACTION_REMOVE_NOTIFY, (LONG)&nr[i], 0, 0, 0);
}
int main(int c, char **v)
{
    static struct { ULONG n[2]; struct FileSysStartupMsg m; struct DosEnvec e; char dn[24], nn[8]; } s __attribute__((aligned(4))); struct DeviceNode *d; struct Resident *r; int i; BPTR f, seg; char *img = v[2], name[80];
    if (c < 4) return 20;
    rom_ = !strcmp(v[1], "rom");
    if (!strncmp(img, "DOSBIG", 6)) { size = 600000 * 512UL; nchunk = (size >> 11) + 1; chunk = AllocMem(nchunk * 4, MEMF_CLEAR); }
    disk = AllocMem(chunk ? 901120 : size, MEMF_CLEAR); buf = AllocMem(200000, MEMF_CLEAR); fib = AllocDosObject(DOS_FIB, 0); fh = AllocMem(sizeof(*fh), MEMF_CLEAR);
    dev = (struct Device *)MakeLibrary(vec, 0, 0, sizeof(struct Device), 0); dev->dd_Library.lib_Node.ln_Type = NT_DEVICE; dev->dd_Library.lib_Node.ln_Name = "fscmp.device"; dev->dd_Library.lib_Version = 40; AddDevice(dev);
    if (strncmp(img, "DOS", 3)) { if (!(f = Open(img, MODE_OLDFILE))) { printf("no image\n"); return 20; } Read(f, disk, size); Close(f); }
    strcpy(s.dn + 1, "fscmp.device"); s.dn[0] = 13; s.m.fssm_Unit = 0; s.m.fssm_Device = MKBADDR(s.dn); s.m.fssm_Environ = MKBADDR(&s.e); s.e.de_TableSize = 16; s.e.de_SizeBlock = 128; s.e.de_Surfaces = 2; s.e.de_SectorPerBlock = 1; s.e.de_BlocksPerTrack = 11; s.e.de_Reserved = 2; s.e.de_HighCyl = 79; if (chunk) { s.e.de_Surfaces = 10; s.e.de_BlocksPerTrack = 60; s.e.de_HighCyl = 999; } s.e.de_NumBuffers = 20;
    s.e.de_BufMemType = MEMF_PUBLIC; s.e.de_MaxTransfer = 0x200000; s.e.de_Mask = 0x7ffffffe; s.e.de_DosType = strncmp(img, "DOS", 3) ? ((ULONG *)disk)[0] : 0x444f5300 + atoi(img + (chunk ? 6 : 3));
    if (!strcmp(v[1], "rom")) { if (!(r = FindResident("filesystem"))) return 20; seg = MKBADDR(r->rt_Init); } else if (!(seg = LoadSeg(v[1]))) { printf("no module\n"); return 20; }
    d = (struct DeviceNode *)MakeDosEntry("XYZ", DLT_DEVICE); d->dn_StackSize = 600; d->dn_Priority = 5; d->dn_Startup = MKBADDR(&s.m); d->dn_SegList = seg; d->dn_GlobalVec = strcmp(v[1], "rom") ? -1 : 0; if (c > 3 && !strcmp(v[3], "bcpl")) d->dn_GlobalVec = 0; AddDosEntry((struct DosList *)d);
    if (!(port = DeviceProc("XYZ:"))) { printf("does not start: %ld\n", IoErr()); return 20; }
    if (!strncmp(img, "DOS", 3)) { P(ACTION_INHIBIT, -1, 0, 0, 0); res("inhibit"); P(ACTION_FORMAT, bstr("TestDisk"), s.e.de_DosType, 0, 0); res("format"); P(ACTION_INHIBIT, 0, 0, 0, 0); res("inhibit off"); }
    Delay(25);
    if (!strcmp(v[3], "start")) { ULONG k; for (k = 0; k < ios && k < 4000; k++) printf("  %d %ld at %ld\n", iolog[k].c, iolog[k].len, iolog[k].off >> 9); }
    for (i = 3; i < c; i++) {
        printf("== %s\n", v[i]); if (!strcmp(v[i], "io")) { logio = 1; continue; } ios = 0;
        if (!strcmp(v[i], "make")) make(); if (!strcmp(v[i], "longs")) longs(); if (!strcmp(v[i], "info")) info(); if (!strcmp(v[i], "walk")) walk(); if (!strcmp(v[i], "locate")) locate(); if (!strcmp(v[i], "read")) read_(); if (!strcmp(v[i], "exall")) exall(); if (!strcmp(v[i], "speed")) speed(); if (!strcmp(v[i], "w")) { nokey = TRUE; ((struct Process *)port->mp_SigTask)->pr_WindowPtr = (APTR)-1; DateStamp(&start_); } if (!strcmp(v[i], "save")) save(); if (!strcmp(v[i], "repair") && i + 1 < c) repair(atoi(v[++i])); if (!strcmp(v[i], "wspeed")) wspeed(); if (!strcmp(v[i], "swap")) swap(); if (!strcmp(v[i], "big")) big(); if (!strcmp(v[i], "snap") && i + 1 < c) { shadow = AllocMem(size, 0); CopyMem(disk, shadow, size); snapat = atoi(v[++i]); }
        if (!strcmp(v[i], "files")) files(); if (!strcmp(v[i], "grow")) grow(); if (!strcmp(v[i], "longw")) longw(); if (!strcmp(v[i], "dirs")) dirs(); if (!strcmp(v[i], "attrs")) attrs(); if (!strcmp(v[i], "links")) links(); if (!strcmp(v[i], "full")) full(); if (!strcmp(v[i], "label")) label(); if (!strcmp(v[i], "modes")) modes();
        if (!strcmp(v[i], "rndw") && i + 1 < c) rndwrite(atoi(v[++i]), 400, FALSE); if (!strcmp(v[i], "rndl") && i + 1 < c) rndwrite(atoi(v[++i]), 400, TRUE); if (!strcmp(v[i], "small")) small(); if (!strcmp(v[i], "states")) states(FALSE); if (!strcmp(v[i], "badroot")) badroot(); if (!strcmp(v[i], "held")) states(TRUE); if (!strcmp(v[i], "locks")) locks(); if (!strcmp(v[i], "odd")) odd();
        if (!strcmp(v[i], "lost")) lost(); if (!strcmp(v[i], "watched") && i + 1 < c) watched(atoi(v[++i]));
        if (!strcmp(v[i], "notify")) notify(); if (!strcmp(v[i], "notdisk")) notdisk(); if (!strcmp(v[i], "notkind")) notkind(); if (!strcmp(v[i], "records")) records();
        if (!strcmp(v[i], "rnd") && i + 1 < c) rndread(atoi(v[++i]), 300);
        if (logio && !chunk) { ULONG k; printf("io: %ld\n", ios); for (k = 0; k < ios && k < 4000; k++) printf("  %d %ld at %ld\n", iolog[k].c, iolog[k].len, iolog[k].off >> 9); }
        fflush(stdout);
    }
    if (!chunk && !strncmp(img, "DOS", 3)) { P(ACTION_FLUSH, 0, 0, 0, 0); res("flush"); Delay(150); sprintf(name, "Test:%s.adf", img); if ((f = Open(name, MODE_NEWFILE))) { Write(f, disk, size); Close(f); } }
    printf("ended\n"); fflush(stdout); Wait(SIGBREAKF_CTRL_C); return 0;
}
