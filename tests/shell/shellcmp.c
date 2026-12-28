/* SPDX-License-Identifier: MPL-2.0 */
/* shellcmp CASES OUT [NOTES] - plays a console (device FEED:) to the running system's Shell and writes down what it answers.
 * tests/shelltest.py runs it on two ROMs and compares OUT. Format of CASES: see the cases.
 *
 * FEED: is a handler in this program: a read gives the next line of the case (shown as «line» in the output), a write goes to the output,
 * every file on it is interactive. A line ^C ^D ^E ^F sends that signal to the reader and goes on, ^\ is an end of file. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct MsgPort *port; static volatile LONG up, opens, ends, quiet; static struct DosList *node;
static char *lines[400]; static volatile int nl, at; static int off;
static char *log; static volatile LONG len; static LONG lines_open;
#define ROOM 200000
static void add(const char *s, LONG n)
{
    static const char hex[] = "0123456789abcdef";
    while (n-- > 0 && len < ROOM - 8) {
        UBYTE c = *s++;
        if (c == '\n' || (c >= 32 && c < 127)) log[len++] = c;
        else { log[len++] = '\\'; log[len++] = hex[c >> 4]; log[len++] = hex[c & 15]; }
    }
    quiet = 0;
}
static void raw(const char *s) { while (*s && len < ROOM - 8) log[len++] = *s++; quiet = 0; }

static void handler(void)
{
    struct Process *me = (struct Process *)FindTask(NULL); int go = 1;
    port = &me->pr_MsgPort; up = 1;
    while (go) {
        struct Message *m; struct DosPacket *p; LONG r1 = DOSFALSE, r2 = 0;
        WaitPort(port); m = GetMsg(port); if (!m) continue;
        p = (struct DosPacket *)m->mn_Node.ln_Name;
        switch (p->dp_Type) {
        case ACTION_FINDINPUT: case ACTION_FINDOUTPUT: case ACTION_FINDUPDATE: {
            struct FileHandle *fh = BADDR(p->dp_Arg1); fh->fh_Arg1 = 1; fh->fh_Port = (APTR)DOSTRUE; opens++; quiet = 0; r1 = DOSTRUE; break; }
        case ACTION_END: opens--; ends++; quiet = 0; r1 = DOSTRUE; break;
        case ACTION_READ: {
            LONG n = 0; char *l;
            while (at < nl && lines[at][0] == '^' && lines[at][1] >= 'C' && lines[at][1] <= 'F' && !lines[at][2]) {
                raw("\xab"); raw(lines[at]); raw("\xbb\n"); Signal(p->dp_Port->mp_SigTask, 1L << (12 + lines[at][1] - 'C')); at++; }
            if (at >= nl) raw("\xab" "EOF\xbb\n");
            else if (!strcmp(lines[at], "^\\")) { raw("\xab^\\\xbb\n"); at++; }
            else {
                l = lines[at] + off; n = strlen(l) + 1;
                if (n > p->dp_Arg3) { n = p->dp_Arg3; CopyMem(l, (APTR)p->dp_Arg2, n); off += n; raw("\xab"); add(l, n); raw("...\xbb"); }
                else { CopyMem(l, (APTR)p->dp_Arg2, n - 1); ((char *)p->dp_Arg2)[n - 1] = '\n'; raw("\xab"); add(l, n - 1); raw("\xbb\n"); at++; off = 0; }
            }
            r1 = n; break; }
        case ACTION_WRITE: add((char *)p->dp_Arg2, p->dp_Arg3); r1 = p->dp_Arg3; break;
        case ACTION_WAIT_CHAR: r1 = at < nl ? DOSTRUE : DOSFALSE; break;
        case ACTION_CHANGE_SIGNAL: case ACTION_SCREEN_MODE: r1 = DOSTRUE; break;
        case ACTION_IS_FILESYSTEM: r1 = DOSFALSE; break;
        case ACTION_DIE: go = 0; r1 = DOSTRUE; break;
        default: { char b[40]; if (p->dp_Type != ACTION_DISK_INFO && p->dp_Type != ACTION_SEEK && p->dp_Type != ACTION_EXAMINE_FH && p->dp_Type != ACTION_LOCATE_OBJECT)
                       { sprintf(b, "<packet %ld>", p->dp_Type); raw(b); } r2 = ERROR_ACTION_NOT_KNOWN; }
        }
        ReplyPkt(p, r1, r2);
    }
    Forbid(); up = 0;
}

/* "Please insert volume": nobody is there to answer. Cancel, and write it down. */
static LONG __saveds easy(struct Window *w __asm("a0"), struct EasyStruct *es __asm("a1"), ULONG *id __asm("a2"), APTR args __asm("a3"))
{
    static const char *a[2]; (void)w; (void)id; raw("<requester: "); a[0] = es->es_TextFormat; { const char *t = a[0]; int k = 0; char b[60]; while (*t && k < 58) { b[k++] = *t == '\n' ? ' ' : *t; t++; } b[k] = 0; raw(b); }
    raw(">\n"); (void)args; return 0;
}

static LONG settle(LONG ticks)          /* until every file on FEED: is closed and nothing happened for a while */
{
    LONG t = 0;
    while (t < ticks) {
        Delay(2); t += 2; quiet += 2;
        if (opens <= lines_open && quiet >= 6) return 1;
    }
    raw("\n### TIMEOUT\n"); return 0;
}

static char *text; static LONG size; struct IntuitionBase *IntuitionBase; static APTR oldeasy;
int main(int argc, char **argv)
{
    char *p, *next, name[80] = ""; BPTR f, notes = 0; int bad = 0; LONG mem0 = 0;
    if (argc < 3) return 20;
    if (!(f = Open(argv[1], MODE_OLDFILE))) return 20;
    Seek(f, 0, OFFSET_END); size = Seek(f, 0, OFFSET_BEGINNING);
    text = malloc(size + 2); log = malloc(ROOM); Read(f, text, size); text[size] = '\n'; text[size + 1] = 0; Close(f);
    if (argc > 3) notes = Open(argv[3], MODE_NEWFILE);
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;
    IntuitionBase = (APTR)OpenLibrary("intuition.library", 37); oldeasy = SetFunction((APTR)IntuitionBase, -588, (APTR)easy);
    CreateNewProcTags(NP_Entry, (ULONG)handler, NP_Name, (ULONG)"FEED", NP_StackSize, 8000, NP_Priority, 1, TAG_END);
    while (!up) Delay(1);
    node = MakeDosEntry("FEED", DLT_DEVICE); node->dol_Task = port; AddDosEntry(node);
    remove(argv[2]);
    for (p = text; *p && !bad; p = next) {
        char *q = strchr(p, '\n'), *cmd = p; LONG rc; struct Process *me = (struct Process *)FindTask(NULL);
        *q = 0; next = q + 1;
        if (*p != '@') continue;                                /* comments between the cases */
        nl = at = off = 0;
        while (*next && *next != '@') { char *e = strchr(next, '\n'); *e = 0; if (nl < 400) lines[nl++] = next[0] == '\\' && next[1] == '@' ? next + 1 : next; next = e + 1; }
        while (nl && !lines[nl - 1][0]) nl--;                 /* empty lines before the next @ are for the eye */
        if (!strncmp(cmd, "@case ", 6)) {
            strcpy(name, cmd + 6); raw("\n==== "); raw(name); raw("\n");
        } else if (!strncmp(cmd, "@file ", 6)) {
            int i; if ((f = Open(cmd + 6, MODE_NEWFILE))) { for (i = 0; i < nl; i++) { Write(f, lines[i], strlen(lines[i])); Write(f, "\n", 1); } Close(f); } else raw("### cannot write the file\n");
        } else if (!strncmp(cmd, "@type ", 6)) {
            char b[256]; LONG n; if ((f = Open(cmd + 6, MODE_OLDFILE))) { raw("---- "); raw(cmd + 6); raw("\n"); while ((n = Read(f, b, 256)) > 0) add(b, n); Close(f); raw("----\n"); } else raw("---- (no file)\n");
        } else {
            BPTR in = 0, out = 0; char b[300]; char *arg = strchr(cmd, ' '); arg = arg ? arg + 1 : "";
            mem0 = AvailMem(MEMF_ANY);
            opens = 0; lines_open = 0; SetSignal(0, 0xf000); me->pr_Result2 = 0;
            if (!strncmp(cmd, "@con", 4)) {
                sprintf(b, "NewShell FEED: %s", arg);
                in = Open("NIL:", MODE_OLDFILE); out = Open("NIL:", MODE_NEWFILE);
                rc = SystemTags(b, SYS_Input, in, SYS_Output, out, SYS_UserShell, TRUE, TAG_END); Close(in); Close(out);
                bad = !settle(1000);
            } else if (!strncmp(cmd, "@execstr", 8)) {
                out = Open("FEED:", MODE_NEWFILE); lines_open = 1; rc = Execute(arg, 0, out); sprintf(b, "[Execute %ld]\n", rc); bad = !settle(1000); raw(b); Close(out);
            } else if (!strncmp(cmd, "@exec", 5)) {
                in = Open("FEED:", MODE_OLDFILE); out = Open("FEED:", MODE_NEWFILE); lines_open = 2; rc = Execute(arg, in, out);
                sprintf(b, "[Execute %ld]\n", rc); bad = !settle(1000); raw(b); Close(in); Close(out);
            } else if (!strncmp(cmd, "@sys", 4) || !strncmp(cmd, "@boot", 5)) {
                in = Open("FEED:", MODE_OLDFILE); out = Open("FEED:", MODE_NEWFILE); lines_open = 2;
                rc = SystemTags(arg, SYS_Input, in, SYS_Output, out, SYS_UserShell, cmd[1] == 's', TAG_END);
                sprintf(b, "[System %ld, IoErr %ld]\n", rc, IoErr()); bad = !settle(1000); raw(b); Close(in); Close(out);
            } else if (!strncmp(cmd, "@asys", 5)) {
                in = Open("FEED:", MODE_OLDFILE); out = Open("FEED:", MODE_NEWFILE);
                rc = SystemTags(arg, SYS_Input, in, SYS_Output, out, SYS_UserShell, TRUE, SYS_Asynch, TRUE, TAG_END);
                sprintf(b, "[asynchronous System %ld]\n", rc); bad = !settle(1000); raw(b);
            } else { raw("### "); raw(cmd); raw("?\n"); }
            if (notes) { Delay(3); sprintf(b, "%-30s memory %ld, files left open %ld\n", name, mem0 - (LONG)AvailMem(MEMF_ANY), opens - 0); Write(notes, b, strlen(b)); }
        }
        if ((f = Open(argv[2], MODE_OLDFILE))) Seek(f, 0, OFFSET_END); else f = Open(argv[2], MODE_NEWFILE);
        if (f) { Write(f, log, len); Close(f); }
        len = 0;
    }
    if (notes) Close(notes);
    if (bad) { Delay(20); f = Open(argv[2], MODE_OLDFILE); Seek(f, 0, OFFSET_END); Write(f, "### gave up\n", 12); Close(f); while (1) Delay(1000); }    /* something still hangs on FEED: */
    SetFunction((APTR)IntuitionBase, -588, oldeasy);
    LockDosList(LDF_DEVICES | LDF_WRITE); RemDosEntry(node); UnLockDosList(LDF_DEVICES | LDF_WRITE); FreeDosEntry(node);
    DoPkt(port, ACTION_DIE, 0, 0, 0, 0, 0); while (up) Delay(1);
    return 0;
}
