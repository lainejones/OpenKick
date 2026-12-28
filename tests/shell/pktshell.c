/* SPDX-License-Identifier: MPL-2.0 */
/* pktshell - put in as the user shell (Resident shell Test:pktshell PURE SYSTEM), writes down what the system hands to a new shell: its process, the
 * start packet, and what CliInitRun() or CliInitNewcli() make of it. Then it waits for ever. Emulator only. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
extern struct ExecBase *SysBase; extern struct DosLibrary *DOSBase;
#define P(...) FPrintf(f, __VA_ARGS__)
static void val(BPTR f, const char *n, LONG v)
{
    char b[200]; ULONG a = (ULONG)v << 2;
    P("  %s %08lx", (LONG)n, v);
    if (v && v != -1 && !(v & 0xc0000000) && TypeOfMem((APTR)a)) {
        ULONG *q = (ULONG *)a; UBYTE *s = (UBYTE *)a;
        if (s[0] && s[0] < 120 && s[1] >= 32 && s[1] < 127 && (s[0] < 2 || (s[2] >= 32 && s[2] < 127))) { CopyMem(s + 1, b, s[0]); b[s[0]] = 0; P(" BSTR? '%s'", (LONG)b); }
        else { P(" -> %08lx %08lx %08lx %08lx %08lx", q[0], q[1], q[2], q[3], q[4]);
            if (q[2] && TypeOfMem((APTR)q[2]) && !(q[2] & 1) && ((struct Node *)(q[2]))->ln_Type == NT_MSGPORT && NameFromLock(v, b, 190)) P(" lock? '%s'", (LONG)b); }
    } else if (v && TypeOfMem((APTR)v) && !(v & 1)) { ULONG *q = (ULONG *)v; P(" ptr -> %08lx %08lx %08lx %08lx", q[0], q[1], q[2], q[3]); }
    P("\n");
}
static void proc(BPTR f, struct Process *p)
{
    struct CommandLineInterface *c = BADDR(p->pr_CLI); LONG *s = BADDR(p->pr_SegList); static const char *const cn[] = { "Result2", "SetName", "CommandDir", "ReturnCode", "CommandName", "FailLevel", "Prompt", "StandardInput", "CurrentInput", "CommandFile",
        "Interactive", "Background", "CurrentOutput", "DefaultStack", "StandardOutput", "Module" }; LONG i;
    P(" process %08lx '%s' type %ld pri %ld num %ld stack %ld window %08lx flags %lx\n", (LONG)p, (LONG)p->pr_Task.tc_Node.ln_Name, (LONG)p->pr_Task.tc_Node.ln_Type, (LONG)p->pr_Task.tc_Node.ln_Pri, p->pr_TaskNum, p->pr_StackSize, (LONG)p->pr_WindowPtr, p->pr_Flags);
    val(f, "CurrentDir", p->pr_CurrentDir); val(f, "CIS", p->pr_CIS); val(f, "COS", p->pr_COS); val(f, "ConsoleTask", (LONG)p->pr_ConsoleTask); val(f, "FileSystemTask", (LONG)p->pr_FileSystemTask);
    val(f, "HomeDir", p->pr_HomeDir); val(f, "ExitCode", (LONG)p->pr_ExitCode); val(f, "ExitData", p->pr_ExitData); val(f, "Arguments", (LONG)p->pr_Arguments); val(f, "CES", p->pr_CES); val(f, "SegList", p->pr_SegList);
    if (s) for (i = 0; i <= s[0] + 2 && i < 8; i++) P("   seg[%ld] %08lx\n", i, s[i]);
    if (c) for (i = 0; i < 16; i++) val(f, cn[i], ((LONG *)c)[i]); else P("  no CLI\n");
}
LONG probe(LONG n, char *a)
{
    struct Process *me = (struct Process *)FindTask(NULL); struct DosPacket *p; BPTR f; LONG fn, type, i, r2; char name[20]; LONG regs = n;
    LONG cis = me->pr_CIS;
    p = WaitPkt(); (void)cis;
    name[0] = 'T'; name[1] = 'e'; name[2] = 's'; name[3] = 't'; name[4] = ':'; name[5] = 'p'; name[6] = 'k'; name[7] = '0' + (me->pr_TaskNum & 7); name[8] = 0;
    me->pr_WindowPtr = (APTR)-1;
    if (!(f = Open(name, MODE_READWRITE))) return 20;
    Seek(f, 0, OFFSET_END);
    P("======== a new shell, d0 %08lx a0 %08lx\npacket %08lx type %ld res1 %08lx res2 %08lx port %08lx task '%s'\n", regs, (LONG)a, (LONG)p, p->dp_Type, p->dp_Res1, p->dp_Res2, (LONG)p->dp_Port,
        (LONG)(p->dp_Port && (p->dp_Port->mp_Flags & 3) == 0 && p->dp_Port->mp_SigTask ? ((struct Task *)p->dp_Port->mp_SigTask)->tc_Node.ln_Name : "-"));
    for (i = 0; i < 7; i++) { char w[6]; w[0] = 'A'; w[1] = 'r'; w[2] = 'g'; w[3] = '1' + i; w[4] = 0; val(f, w, (&p->dp_Arg1)[i]); }
    if (p->dp_Res1) { LONG *q = BADDR(p->dp_Arg2); for (i = 0; i < 2; i++) val(f, " Arg2[]", q[i]); }
    if (!p->dp_Res1 && p->dp_Arg7) { ULONG *q = (ULONG *)p->dp_Arg7; for (i = 0; i < 12; i += 2) { P("  tag %08lx %08lx\n", q[i], q[i + 1]); if (!q[i]) break; } }
    if (!p->dp_Res1 && p->dp_Arg2) { LONG *q = BADDR(p->dp_Arg2); UBYTE *s = BADDR(q[3]); P("  input handle:"); for (i = 0; i < 11; i++) P(" %08lx", q[i]); P("\n  text '"); if (s) for (i = q[4]; i < q[5] && i < 100; i++) P("%02lx ", s[i]); P("'\n"); }
    P("before\n"); proc(f, me); Flush(f);
    { LONG *s = BADDR(me->pr_SegList); if (!s[4]) { s[4] = s[3]; s[3] = 0; } }
    type = (p->dp_Res1 ? 2 : 0) | (p->dp_Res2 ? 1 : 0);
    fn = type == 0 ? CliInitRun(p) : CliInitNewcli(p); r2 = IoErr();
    P("type %ld: returns %08lx, IoErr %08lx (%s)\npacket res1 %08lx res2 %08lx\nafter\n", type, fn, r2, (LONG)(r2 == (LONG)me ? "this process" : "-"), p->dp_Res1, p->dp_Res2); proc(f, me);
    for (i = 0; i < 7; i++) P(" Arg%ld %08lx", i + 1, (&p->dp_Arg1)[i]);
    P("\n");
    Close(f);
    ReplyPkt(p, p->dp_Res1, p->dp_Res2);
    for (;;) Wait(0);
    return 0;
}
