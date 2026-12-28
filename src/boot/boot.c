/* SPDX-License-Identifier: MPL-2.0 */
/* openkick.boot - loads the parts of OpenKick that are not in the ROM.
 *
 * SYS:OpenKick/Boot is a text file, read line by line:
 *
 *   ; comment
 *   MODULE file        LoadSeg the file and start every ROMTag in it (library, device, ...),
 *                      highest priority first
 *   RUN command        start a program in the background
 *   WAIT command       start a program and wait for it
 *   CLICK              empty floppy drives click again (openkick.noclick made them quiet)
 *
 * File names are relative to SYS:OpenKick. Without the file, or with the left mouse
 * button held down, nothing happens. What was done is in RAM:OpenKick.log.
 * No global variables: this runs in the ROM.
 */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/libraries.h>
#include <exec/resident.h>
#include <dos/dosextens.h>
#include <devices/trackdisk.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>

#define MAXTAGS 16
#define LINE 256

/* the word at the start of s; *rest = what follows it */
static int word(const char *s, const char *w, char **rest)
{
    while (*w)
        if ((*s++ & 0xdf) != *w++) return 0;
    if (*s != ' ' && *s != '\t') return 0;
    while (*s == ' ' || *s == '\t') s++;
    *rest = (char *)s;
    return *s != 0;
}

/* is this library, device or resource there already, as new as this one? */
static int present(struct ExecBase *SysBase, struct Resident *r)
{
    struct List *l;
    struct Library *b;
    int yes;

    if (r->rt_Type == NT_LIBRARY) l = &SysBase->LibList;
    else if (r->rt_Type == NT_DEVICE) l = &SysBase->DeviceList;
    else return 0;
    Forbid();
    b = (struct Library *)FindName(l, r->rt_Name);
    yes = b && b->lib_Version >= r->rt_Version;
    Permit();
    return yes;
}

static const char *module(struct ExecBase *SysBase, struct DosLibrary *DOSBase, char *file)
{
    struct Resident *tag[MAXTAGS], *r;
    BPTR seg = LoadSeg(file), s;
    int n = 0, i, k, started = 0;

    if (!seg) return "cannot load";
    for (s = seg; s; s = *(BPTR *)BADDR(s)) {
        UWORD *p = (UWORD *)((ULONG *)BADDR(s) + 1);
        UWORD *end = (UWORD *)((char *)p + ((ULONG *)BADDR(s))[-1] - 8 - sizeof(struct Resident)), *t;

        while (p <= end) {
            r = (struct Resident *)p++;
            if (r->rt_MatchWord != RTC_MATCHWORD || r->rt_MatchTag != r || n == MAXTAGS) continue;
            for (i = n++; i && tag[i - 1]->rt_Pri < r->rt_Pri; i--) tag[i] = tag[i - 1];
            tag[i] = r;
            t = (UWORD *)r->rt_EndSkip;
            if (t > p && t <= end) p = t;
        }
    }
    if (!n) {
        UnLoadSeg(seg);
        return "no ROMTag";
    }
    for (i = k = 0; i < n; i++) {
        if (present(SysBase, tag[i])) k++;
        /* the segment list only if it has one owner: an expunge gives it back to be freed */
        else if (InitResident(tag[i], n == 1 ? seg : 0)) started++;
    }
    /* a module that says it failed may still have left something behind: keep the code then */
    if (k == n) {
        UnLoadSeg(seg);
        return "already there";
    }
    return started + k == n ? "ok" : "did not start";
}

static const char *command(struct DosLibrary *DOSBase, char *line, int wait)
{
    BPTR in = Open("NIL:", MODE_OLDFILE), out = Open("NIL:", MODE_NEWFILE);
    LONG rc = SystemTags(line, SYS_Input, in, SYS_Output, out, SYS_Asynch, !wait, NP_StackSize, 32768,
                         NP_WindowPtr, -1, TAG_DONE);   /* ENV: and T: do not exist yet: no "insert volume" behind Workbench */

    if (wait || rc == -1) {                     /* otherwise they are the program's now */
        Close(in);
        Close(out);
    }
    return rc == -1 ? "cannot start" : rc ? "failed" : "ok";
}

static const char *click(struct ExecBase *SysBase)
{
    struct MsgPort *port = CreateMsgPort(); struct IOStdReq *io = CreateIORequest(port, sizeof(struct IOExtTD)); int i;

    if (io) for (i = 0; i < 4; i++) {
        if (OpenDevice("trackdisk.device", i, (struct IORequest *)io, TDF_ALLOW_NON_3_5)) continue;
        ((struct TDU_PublicUnit *)io->io_Unit)->tdu_PubFlags &= ~TDPF_NOCLICK;
        CloseDevice((struct IORequest *)io);
    }
    DeleteIORequest((struct IORequest *)io); DeleteMsgPort(port);
    return io ? "ok" : "no memory";
}

#ifdef BOOT_TRACE                                               /* docs/softkick.md, "When it stops" */
static void say(struct ExecBase *SysBase, const char *s, ULONG v)
{
    int k;
    register struct ExecBase *a6 __asm("a6") = SysBase;
#define PUT(c) { register ULONG d0 __asm("d0") = (c); __asm volatile("jsr -516(%%a6)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); }
    while (*s) PUT(*s++)
    for (k = 28; k >= 0; k -= 4) PUT("0123456789ABCDEF"[(v >> k) & 15])
    PUT(10)
}
#define SAY(s, v) say(SysBase, s, v)
#else
#define SAY(s, v)
#endif

void boot(void)
{
    struct ExecBase *SysBase = *(struct ExecBase **)4;
    struct DosLibrary *DOSBase;
    struct Process *me = (struct Process *)FindTask(NULL);
    BPTR dir, old, fh, log;
    APTR win;
    char line[LINE], *p, *arg;

    if (!(*(volatile UBYTE *)0xbfe001 & 0x40)) return;      /* left mouse button */
    if (me->pr_Task.tc_Node.ln_Type != NT_PROCESS) return;
    if (!(DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 37))) return;
    win = me->pr_WindowPtr;
    me->pr_WindowPtr = (APTR)-1;                            /* no requesters */
    dir = Lock("SYS:OpenKick", SHARED_LOCK);
    SAY("\nboot: SYS:OpenKick ", dir);
    if (!dir) SAY("error ", IoErr());
    if (dir) {
        old = CurrentDir(dir);
        if ((fh = Open("Boot", MODE_OLDFILE))) {
            log = Open("RAM:OpenKick.log", MODE_NEWFILE);
            while (FGets(fh, line, LINE - 1)) {
                const char *did;

                for (p = line; *p; p++)
                    if (*p == '\n' || *p == '\r') *p = 0;
                for (p = line; *p == ' ' || *p == '\t'; p++) ;
                if (!*p || *p == ';') continue;
                if (word(p, "MODULE", &arg)) did = module(SysBase, DOSBase, arg);
                else if (word(p, "RUN", &arg)) did = command(DOSBase, arg, 0);
                else if (word(p, "WAIT", &arg)) did = command(DOSBase, arg, 1);
                else if ((p[0] & 0xdf) == 'C' && (p[1] & 0xdf) == 'L' && (p[2] & 0xdf) == 'I' && (p[3] & 0xdf) == 'C' && (p[4] & 0xdf) == 'K' && p[5] <= ' ') did = click(SysBase);
                else did = "not understood";
                if (log) {
                    FPuts(log, p);
                    FPuts(log, ": ");
                    FPuts(log, (STRPTR)did);
                    FPuts(log, "\n");
                }
            }
            if (log) Close(log);
            Close(fh);
        }
        CurrentDir(old);
        UnLock(dir);
    }
    me->pr_WindowPtr = win;
    CloseLibrary((struct Library *)DOSBase);
}
