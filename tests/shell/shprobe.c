/* SPDX-License-Identifier: MPL-2.0 */
/* shprobe [WHAT...] - what a program sees when the Shell starts it. RC n and ERR n: how it ends. WHAT:
 * args (d0, a0, the rest of the input line), io, cli, proc, vars, aliases, sig, all; read = read a line from the input; stk = check the stack; ask = ReadArgs;
 * sendC ... sendF = a signal to itself; text, lines = prints that */
#include <exec/types.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/var.h>
#include <dos/rdargs.h>
#include <dos/stdio.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>
extern struct ExecBase *SysBase; extern struct DosLibrary *DOSBase;
static void show(const char *s, LONG n)
{
    while (n-- > 0) { UBYTE c = *s++; if (c >= 32 && c < 127) FPutC(Output(), c); else Printf("\\%02lx", (LONG)c); }
}
static void bstr(const char *what, BSTR b) { UBYTE *p = BADDR(b); if (p) { Printf("%s '", what); show(p + 1, p[0]); Printf("' (%ld)\n", (LONG)p[p[0] + 1]); } else Printf("%s none\n", what); }
static LONG has(const char *a, const char *w) { LONG i; for (; *a; a++) { for (i = 0; w[i] && a[i] == w[i]; i++) ; if (!w[i] && (a[i] <= 32)) return 1; } return 0; }
static LONG num(const char *a, const char *w) { LONG i, v = 0; for (; *a; a++) { for (i = 0; w[i] && a[i] == w[i]; i++) ; if (!w[i] && a[i] == ' ') { StrToLong((STRPTR)a + i, &v); return v; } } return 0; }
static const char *lockname(BPTR l, char *b) { if (!l) return "none"; if (!NameFromLock(l, b, 200)) return "?"; return b; }
LONG probe(LONG n, char *a)
{
    struct Process *me = (struct Process *)FindTask(NULL); struct CommandLineInterface *c = Cli(); char b[256]; LONG all = has(a, "all"), rc, err;
    LONG err0 = me->pr_Result2;
    if (all || has(a, "args")) {
        Printf("d0 %ld a0 '", n); show(a, n); Printf("' then %ld", (LONG)a[n]); Printf(" pr_Arguments %s\n", (LONG)(me->pr_Arguments == (STRPTR)a ? "same" : me->pr_Arguments ? "other" : "none"));
        { struct FileHandle *f = BADDR(Input()); LONG i; char *q = BADDR(f->fh_Buf); Printf("input buffer pos %ld end %ld '", f->fh_Pos, f->fh_End); if (f->fh_Buf && f->fh_Pos >= 0) { i = f->fh_End - f->fh_Pos; show(q + f->fh_Pos, i > 250 ? 250 : i); } Printf("'\n"); }
    }
    if (all || has(a, "io")) {
        Printf("Input is %s, Output is %s, CurrentInput %s StandardInput, CurrentOutput %s StandardOutput, CES %s\n", (LONG)(Input() == c->cli_StandardInput ? "StandardInput" : Input() == c->cli_CurrentInput ? "CurrentInput" : "another"),
            (LONG)(Output() == c->cli_StandardOutput ? "StandardOutput" : Output() == c->cli_CurrentOutput ? "CurrentOutput" : "another"), (LONG)(c->cli_CurrentInput == c->cli_StandardInput ? "=" : "<>"), (LONG)(c->cli_CurrentOutput == c->cli_StandardOutput ? "=" : "<>"), (LONG)(me->pr_CES ? "set" : "none"));
        Printf("interactive: in %ld out %ld\n", IsInteractive(Input()), IsInteractive(Output()));
    }
    if (all || has(a, "cli")) {
        bstr("SetName", c->cli_SetName); bstr("CommandName", c->cli_CommandName); bstr("Prompt", c->cli_Prompt);
        { UBYTE *p = BADDR(c->cli_CommandFile); Printf("CommandFile %s\n", (LONG)(p && p[0] ? "set" : "empty")); }
        Printf("ReturnCode %ld Result2 %ld FailLevel %ld Interactive %ld Background %ld DefaultStack %ld Module %s\n", c->cli_ReturnCode, c->cli_Result2, c->cli_FailLevel, c->cli_Interactive, c->cli_Background, c->cli_DefaultStack, (LONG)(c->cli_Module ? "set" : "none"));
        { BPTR *p = BADDR(c->cli_CommandDir); LONG k = 0; while (p) { k++; Printf("path %s\n", (LONG)lockname(p[1], b)); p = BADDR(p[0]); } }
    }
    if (all || has(a, "proc")) {
        LONG *sg = BADDR(me->pr_SegList);
        Printf("task '%s' pri %ld number %s Result2 %ld pr_StackSize %ld stack from ReturnAddr %ld WindowPtr %ld flags %lx\n", (LONG)me->pr_Task.tc_Node.ln_Name, (LONG)me->pr_Task.tc_Node.ln_Pri, (LONG)(me->pr_TaskNum ? "set" : "none"), err0, me->pr_StackSize, me->pr_ReturnAddr ? *(LONG *)me->pr_ReturnAddr : -1, (LONG)me->pr_WindowPtr, me->pr_Flags);
        Printf("home %s\n", (LONG)lockname(me->pr_HomeDir, b)); Printf("dir %s\n", (LONG)lockname(me->pr_CurrentDir, b));
        Printf("SegArray [0] %ld [3] %s [4] %s, ExitCode %ld, ShellPrivate %s\n", sg[0], (LONG)(sg[3] == c->cli_Module ? "= Module" : sg[3] ? "other" : "none"), (LONG)(sg[4] ? "set" : "none"), (LONG)me->pr_ExitCode, (LONG)(me->pr_ShellPrivate ? "set" : "0"));
    }
    if (all || has(a, "vars") || has(a, "aliases")) {
        struct LocalVar *v;
        for (v = (APTR)me->pr_LocalVars.mlh_Head; v->lv_Node.ln_Succ; v = (APTR)v->lv_Node.ln_Succ)
            { LONG k = 0; while (k < (LONG)v->lv_Len && v->lv_Value[k]) k++;      /* 3.1 leaves junk behind the NUL of RC, Result2 and process */
              Printf("var type %02lx flags %lx '%s' = '", (LONG)v->lv_Node.ln_Type, (LONG)v->lv_Flags, (LONG)v->lv_Node.ln_Name); show(v->lv_Value, k); Printf("' (%ld)\n", v->lv_Len); }
    }
    if (all || has(a, "sig")) Printf("signals waiting %lx\n", SetSignal(0, 0) & 0xf000);
    if (has(a, "read")) { LONG k; for (k = 0; k < num(a, "read"); k++) { STRPTR s = FGets(Input(), b, 250); Printf("read '"); if (s) show(s, strlen(s)); else Printf("%ld", IoErr()); Printf("'\n"); } }
    if (has(a, "ask")) { LONG v[4] = { 0, 0, 0, 0 }; struct RDArgs *r = ReadArgs("A/M,K/K", v, NULL); if (r) { char **m = (char **)v[0]; while (m && *m) Printf("arg '%s'\n", (LONG)*m++); if (v[1]) Printf("key '%s'\n", v[1]); FreeArgs(r); } else PrintFault(IoErr(), "ReadArgs"); }
    { static const char w[4][6] = { "sendC", "sendD", "sendE", "sendF" }; LONG k; for (k = 0; k < 4; k++) if (has(a, w[k])) Signal(FindTask(NULL), 0x1000L << k); }
    if (has(a, "text")) Printf("some text");
    if (has(a, "lines")) Printf("l1\nl2  \n\nl3\n");
    rc = num(a, "RC"); err = num(a, "ERR"); SetIoErr(err);
    return rc;
}
