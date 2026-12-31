/* SPDX-License-Identifier: MPL-2.0 */
/* libspy LIBRARY FIRST LAST OUT [TASK] - all calls between two offsets (30 978) with registers, strings, result and IoErr(), until Ctrl-C; then the patches go and OUT is written. TASK: only a process or command whose name has this in it.
 * For two ROMs side by side: what does a program see that is different? */
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MAX 6000
#define N 170
struct rec { UWORD at; UWORD deep; ULONG r[15], ret; LONG err; struct Task *who; char s[3][44]; } *l_; LONG count; APTR old[N]; static LONG deep; static const char *only;
static UWORD stub[] = { 0x48e7, 0xfffe, 0x2f0f, 0x2f3c, 0, 0, 0x4eb9, 0, 0, 0x508f, 0x2f00, 0x4cef, 0x7fff, 0x0004, 0x487a, 0x000a, 0x2f39, 0, 0, 0x4e75, /* 1: */ 0x48e7, 0xc0c0, 0x2f00, 0x2f2f, 20, 0x4eb9, 0, 0, 0x508f, 0x4cdf, 0x0303, 0x4fef, 64, 0x4e75 };
static UWORD code[N][40];
static BOOL text(ULONG a, char *to) { UBYTE *p = (UBYTE *)a; int i; if (a < 0x1000 || !TypeOfMem(p) && !(a >= 0xf80000 && a < 0x1000000)) return FALSE; for (i = 0; i < 43 && p[i]; i++) { if (p[i] < 9 || p[i] > 126 && p[i] < 160) return FALSE; to[i] = p[i]; } to[i] = 0; return i > 0; }
struct rec *before(ULONG n, ULONG *r)
{
    struct rec *l; struct Task *t = SysBase->ThisTask; const char *nm = t->tc_Node.ln_Name; char b[60]; if (!l_ || count >= MAX) return NULL;
    if (only) { if (t->tc_Node.ln_Type == NT_PROCESS && ((struct Process *)t)->pr_CLI) { struct CommandLineInterface *c = BADDR(((struct Process *)t)->pr_CLI); UBYTE *q = BADDR(c->cli_CommandName); int k = q ? q[0] : 0; if (k > 59) k = 59; if (q) CopyMem(q + 1, b, k); b[k] = 0; nm = b; } if (!nm || !strstr(nm, only)) return NULL; }
    Forbid(); l = l_ + count++; Permit(); l->at = n; l->who = t; l->deep = deep++; CopyMem(r, l->r, 60); text(r[1], l->s[0]); text(r[8], l->s[1]); text(r[9], l->s[2]); return l;
}
void after(struct rec *l, ULONG d) { if (l) { l->ret = d; deep--; if (l->who->tc_Node.ln_Type == NT_PROCESS) l->err = ((struct Process *)l->who)->pr_Result2; } }
int main(int c, char **v)
{
    struct Library *b; int a, z, i, j, k; FILE *f; if (c < 5 || !(b = OpenLibrary(v[1], 0))) return 20; a = atoi(v[2]) / 6; z = atoi(v[3]) / 6; only = c > 5 ? v[5] : NULL; if (z - a >= N) return 20; l_ = AllocVec(sizeof(*l_) * MAX, MEMF_CLEAR); if (!l_) return 20;
    for (i = a; i <= z; i++) { UWORD *s = code[i - a]; CopyMem(stub, s, sizeof(stub)); *(ULONG *)(s + 4) = i * 6; *(ULONG *)(s + 7) = (ULONG)before; *(ULONG *)(s + 17) = (ULONG)&old[i - a]; *(ULONG *)(s + 26) = (ULONG)after; } CacheClearU();
    Forbid(); for (i = a; i <= z; i++) old[i - a] = SetFunction(b, -6 * i, (APTR)code[i - a]); CacheClearU(); Permit(); Wait(SIGBREAKF_CTRL_C); j = count; Forbid(); for (i = a; i <= z; i++) SetFunction(b, -6 * i, old[i - a]); only = "\1none"; Permit(); Delay(20);
    f = fopen(v[4], "w"); for (i = 0; i < j; i++) { struct rec *l = l_ + i; fprintf(f, "%*s-%d d0 %lx d1 %lx d2 %lx d3 %lx a0 %lx a1 %lx a2 %lx -> %lx err %ld", l->deep, "", l->at, l->r[0], l->r[1], l->r[2], l->r[3], l->r[8], l->r[9], l->r[10], l->ret, l->err); for (k = 0; k < 3; k++) if (l->s[k][0]) fprintf(f, " %s\"%s\"", k ? k == 1 ? "a0 " : "a1 " : "d1 ", l->s[k]); fprintf(f, "\n"); }
    if (j >= MAX) fprintf(f, "full\n"); fclose(f); return 0;
}
