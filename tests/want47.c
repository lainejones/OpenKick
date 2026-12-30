/* SPDX-License-Identifier: MPL-2.0 */
/* want47 - which calls of 3.2's libraries does a program need that 3.1 does not have? Stays resident; a program that asks for more than version 40 of a library in the ROM gets one that says 47:
 * the calls we have go to the real one, the others are written down and give 0. "want47 LOG" prints them. Only for finding out: no program is right with it.
 * want47 ALL: also for those that ask for an old version and look at the number afterwards */
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <stdio.h>
#include <string.h>
#define MAX 1500
struct F { struct Library *real, *fake; char name[24]; };
struct Shared { struct Node n; struct F f[12]; LONG nf, nl, all; struct { UWORD lib, off, n; char who[24]; } l[400]; LONG no; struct { char name[30]; UWORD v; } o[40]; };
static struct Shared *S; static APTR oldopen, oldclose;
static struct Library *(*open_)(register const char *n __asm("a1"), register ULONG v __asm("d0"), register struct ExecBase *b __asm("a6"));
static void (*close_)(register struct Library *l __asm("a1"), register struct ExecBase *b __asm("a6"));
void note(ULONG code)
{
    struct Task *t = SysBase->ThisTask; char *w = t->tc_Node.ln_Name; LONG i; struct Process *p = (void *)t; char b[24]; Forbid();
    if (t->tc_Node.ln_Type == NT_PROCESS && p->pr_CLI) { struct CommandLineInterface *c = BADDR(p->pr_CLI); UBYTE *s = BADDR(c->cli_CommandName); LONG k = s ? s[0] : 0; if (k > 23) s += k - 23, k = 23; CopyMem(s + 1, b, k); b[k] = 0; if (k) w = b; }
    for (i = 0; i < S->nl; i++) if (S->l[i].lib == code >> 16 && S->l[i].off == (UWORD)code && !strcmp(S->l[i].who, w)) { S->l[i].n++; Permit(); return; }
    if (i < 400) { S->l[i].lib = code >> 16; S->l[i].off = code; S->l[i].n = 1; strncpy(S->l[i].who, w, 23); S->nl++; } Permit();
}
/* the two that nearly every program wants first, good enough to see what comes after them */
struct Out { char *p; LONG left, n; };
static void put(register char c __asm("d0"), register struct Out *o __asm("a3")) { o->n++; if (o->left > 1) { *o->p++ = c; o->left--; } if (o->left > 0) *o->p = 0; }
LONG vsn(register char *b __asm("a0"), register ULONG n __asm("d0"), register const char *f __asm("a1"), register APTR d __asm("a2")) { struct Out o; o.p = b; o.left = b ? n : 0; o.n = 0; RawDoFmt(f, d, (void (*)())put, &o); return o.n - 1; }
char *cpy(register char *to __asm("a1"), register const char *s __asm("a0"), register ULONG n __asm("d0")) { char *t = to; if (n) { while (--n && *s) *t++ = *s++; *t = 0; } return to; }
static struct Library *fake(struct Library *r, const char *name)
{
    LONG i, k, n = r->lib_NegSize / 6; UWORD *c, *t; UBYTE *m; struct F *f; for (i = 0; i < S->nf; i++) if (S->f[i].real == r) { CopyMem((UBYTE *)r + 34, (UBYTE *)S->f[i].fake + 34, r->lib_PosSize - 34); return S->f[i].fake; }
    if (S->nf == 12 || !(m = AllocVec(MAX + r->lib_PosSize, MEMF_PUBLIC | MEMF_CLEAR)) || !(c = AllocVec(MAX / 6 * 20, MEMF_PUBLIC))) return NULL;
    f = &S->f[S->nf]; f->real = r; f->fake = (void *)(m + MAX); strncpy(f->name, name, 23); CopyMem(r, f->fake, r->lib_PosSize); f->fake->lib_Version = 47; f->fake->lib_NegSize = MAX;
    for (i = 1; i <= MAX / 6; i++) {
        t = (UWORD *)(m + MAX - i * 6); t[0] = 0x4ef9; *(ULONG *)(t + 1) = (ULONG)c;
        if (!strcmp(name, "utility.library") && (i == 312 / 6 || i == 438 / 6)) { *(ULONG *)(t + 1) = i == 312 / 6 ? (ULONG)vsn : (ULONG)cpy; continue; }
        if (i <= n) { *c++ = 0x2f0e; *c++ = 0x2c7c; *(ULONG *)c = (ULONG)r; c += 2; *c++ = 0x4eae; *c++ = -i * 6; *c++ = 0x2c5f; *c++ = 0x4e75; }
        else { *c++ = 0x2f3c; *(ULONG *)c = (ULONG)S->nf << 16 | (i * 6); c += 2; *c++ = 0x4eb9; *(ULONG *)c = (ULONG)note; c += 2; *c++ = 0x588f; *c++ = 0x7000; *c++ = 0x4e75; }
    }
    S->nf++; CacheClearU(); return f->fake;
}
static const char *const rom[] = { "intuition.library", "gadtools.library", "graphics.library", "utility.library", "dos.library", "workbench.library", "icon.library", "layers.library", "keymap.library", "expansion.library", NULL };
struct Library *myopen(register const char *n __asm("a1"), register ULONG v __asm("d0"), register struct ExecBase *b __asm("a6"))
{
    struct Library *l, *k; LONG i; ULONG u = v & 0xffff; char *t = SysBase->ThisTask->tc_Node.ln_Name;
    if (n && (u > 40 && u < 60 || S->all && ((struct Process *)SysBase->ThisTask)->pr_Task.tc_Node.ln_Type == NT_PROCESS && ((struct Process *)SysBase->ThisTask)->pr_CLI))
        for (i = 0; rom[i]; i++) if (!strcmp(n, rom[i])) { if (!(l = open_(n, 0, b))) return NULL; if (l->lib_Version > 44) return l; Forbid(); k = fake(l, n); Permit(); return k ? k : l; }
    l = open_(n, v, b); Forbid(); if (!l && n && S->no < 40) { for (i = 0; i < S->no; i++) if (!strcmp(S->o[i].name, n) && S->o[i].v == u) break; if (i == S->no) { strncpy(S->o[i].name, n, 29); S->o[i].v = u; S->no++; } } Permit(); return l;
}
void myclose(register struct Library *l __asm("a1"), register struct ExecBase *b __asm("a6")) { LONG i; for (i = 0; i < S->nf; i++) if (S->f[i].fake == l) l = S->f[i].real; close_(l, b); }
int main(int c, char **v)
{
    LONG i; Forbid(); S = (void *)FindName(&SysBase->PortList, "want47 log"); Permit();
    if (c > 1 && !strcmp(v[1], "LOG")) { if (S) { for (i = 0; i < S->nl; i++) printf("%-24s %-20s -%d  %d times\n", S->l[i].who, S->f[S->l[i].lib].name, S->l[i].off, S->l[i].n); for (i = 0; i < S->nf; i++) printf("asked for: %s\n", S->f[i].name); for (i = 0; i < S->no; i++) printf("not there: %s %d\n", S->o[i].name, S->o[i].v); } return 0; }
    if (S || !(S = AllocVec(sizeof(*S), MEMF_PUBLIC | MEMF_CLEAR))) return 5; S->all = c > 1 && !strcmp(v[1], "ALL"); S->n.ln_Name = "want47 log"; S->n.ln_Type = NT_MSGPORT;
    Forbid(); AddTail(&SysBase->PortList, &S->n); open_ = (void *)SetFunction((struct Library *)SysBase, -552, (void *)myopen); close_ = (void *)SetFunction((struct Library *)SysBase, -414, (void *)myclose); CacheClearU(); Permit();
    Wait(0); return 0;
}
