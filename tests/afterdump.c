/* SPDX-License-Identifier: MPL-2.0 */
/* afterdump [FRAMES] [show]: for a machine that stands still but still has its vertical blanks (after a WHDLoad game). Waits FRAMES of them (default 1200), looks at tasks, timers, CIAs and interrupts,
 * and writes the text to a long in chip memory, two letters at a time, each for 7 ms and longer: 0x9NNNCCCC, N the number of the pair. A Pi on the accelerator's JTAG port reads that from the bus
 * (tests/busseq.py; tests/aftershow.py makes the text of it). show: print it instead */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <devices/timer.h>
#include <hardware/cia.h>
#include <hardware/custom.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define CU (*(volatile struct Custom *)0xDFF000)
#define CA (*(volatile struct CIA *)0xBFE001)
#define CB (*(volatile struct CIA *)0xBFD000)
static char T[8000]; static int n;
static void s(const char *p) { while (*p && n < 7990) T[n++] = *p++; }
static void h(ULONG v, int d) { while (d--) T[n++] = "0123456789abcdef"[v >> d * 4 & 15]; T[n++] = ' '; }
static WORD icr(struct Library *r, int off, WORD m)
{
    register struct Library *a6 __asm("a6") = r; register LONG d0 __asm("d0") = m; register LONG a0 __asm("a0") = off;
    __asm volatile("jsr 0(a6,a0.l)" : "+r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory"); return (WORD)d0;
}
static void task(struct Task *t)
{
    struct Process *p = (struct Process *)t; char b[24]; int i; const char *q = t->tc_Node.ln_Name; ULONG *sp = t->tc_SPReg;
    if (t->tc_Node.ln_Type == NT_PROCESS && p->pr_CLI) { UBYTE *c = BADDR(((struct CommandLineInterface *)BADDR(p->pr_CLI))->cli_CommandName); if (c && *c) { i = *c > 20 ? 20 : *c; memcpy(b, c + 1 + *c - i, i); b[i] = 0; q = b; } }
    for (i = 0; q && q[i] && i < 20 && n < 7990; i++) T[n++] = q[i] < 32 || q[i] > 126 ? '?' : q[i];
    s(" "); h(t->tc_State, 1); h(t->tc_SigWait, 8); h(t->tc_SigRecvd, 8); h(t->tc_IDNestCnt & 0xff, 2); for (i = 0; i < 26; i++) if (sp[i] >= 0xF80000 && sp[i] < 0x1000000) h(sp[i], 6); s("\n");
}
static struct timerequest *R[3];
int main(int c, char **v)
{
    int frames = c > 1 ? atoi(v[1]) : 1200, i, u, show = c > 2; struct List *L[2]; struct Node *k; struct Library *ra, *rb; volatile ULONG *out = AllocMem(4, MEMF_CHIP); UWORD a, b; struct MsgPort *port = CreateMsgPort();
    for (u = 0; u < 3; u++) { R[u] = (struct timerequest *)CreateIORequest(port, sizeof **R); if (OpenDevice("timer.device", u == 2 ? 0 : u, (struct IORequest *)R[u], 0)) return 20; }
    ra = OpenResource("ciaa.resource"); rb = OpenResource("ciab.resource"); SetTaskPri(FindTask(0), 30);
    while (frames--) WaitTOF();
    s("intena "); h(CU.intenar, 4); s("req "); h(CU.intreqr, 4); s("dma "); h(CU.dmaconr, 4); s("mask a "); h(icr(ra, -18, 0), 2); s("b "); h(icr(rb, -18, 0), 2);
    for (i = 0; i < 2; i++) { s(i ? "\nB cra/b " : "\nA cra/b "); h(i ? CB.ciacra : CA.ciacra, 2); h(i ? CB.ciacrb : CA.ciacrb, 2); s("ta/tb ");
        for (u = 0; u < 3; u++) { h(i ? CB.ciatahi : CA.ciatahi, 2); h(i ? CB.ciatalo : CA.ciatalo, 2); h(i ? CB.ciatbhi : CA.ciatbhi, 2); h(i ? CB.ciatblo : CA.ciatblo, 2); WaitTOF(); } }
    s("\ntimers ");
    for (u = 0; u < 2; u++) { R[u]->tr_node.io_Command = TR_ADDREQUEST; R[u]->tr_time.tv_secs = 0; R[u]->tr_time.tv_micro = 100000; SendIO((struct IORequest *)R[u]); for (i = 0; i < 100 && !CheckIO((struct IORequest *)R[u]); i++) WaitTOF(); s(i < 100 ? "ticks " : "DEAD "); }
    s("\nresA"); for (i = 0; i < 34; i++) { if (!(i & 15)) s("\n "); h(((ULONG *)ra)[i], 8); }
    s("\ntimer"); for (i = 0; i < 80; i++) { if (!(i & 15)) s("\n "); h(((ULONG *)R[0]->tr_node.io_Device)[i], 8); }
    /* the chip's own word: every cause that comes in 200 ms, bit 7 = it is switched on in the chip */
    Disable(); { UBYTE seen = 0; int k; s("\nicr "); for (k = 0; k < 3000; k++) { UBYTE q = CA.ciaicr; if (q) { h(q, 2); h(CU.intreqr, 4); seen++; if (seen > 6) break; } a = CU.vhposr >> 8; while ((UBYTE)(CU.vhposr >> 8) == a) ; } } Enable();
    icr(ra, -18, 0x82); s("\non: ");
    for (u = 0; u < 2; u++) { AbortIO((struct IORequest *)R[u]); WaitIO((struct IORequest *)R[u]); R[u]->tr_node.io_Command = TR_ADDREQUEST; R[u]->tr_time.tv_secs = 0; R[u]->tr_time.tv_micro = 100000; SendIO((struct IORequest *)R[u]); for (i = 0; i < 100 && !CheckIO((struct IORequest *)R[u]); i++) WaitTOF(); s(i < 100 ? "ticks " : "DEAD "); }
    s("libs "); h((ULONG)SysBase->TDNestCnt & 0xff, 2); h((ULONG)SysBase->Quantum, 4); s("\n");
    Disable(); L[0] = &SysBase->TaskReady; L[1] = &SysBase->TaskWait; for (u = 0; u < 2; u++) for (k = L[u]->lh_Head; k->ln_Succ; k = k->ln_Succ) task((struct Task *)k); Enable(); s("END\n");
    if (show) { Write(Output(), T, n); return 0; }
    for (;;) { SetTaskPri(FindTask(0), 30); for (i = 0; i < n / 2 + 1; i++) { ULONG w = 0x90000000UL | (ULONG)i << 16 | (ULONG)(UBYTE)T[2 * i] << 8 | (UBYTE)T[2 * i + 1]; a = CU.vhposr >> 8; do { int j; for (j = 0; j < 30; j++) *out = w; b = CU.vhposr >> 8; } while ((UBYTE)(b - a) < 110); } WaitTOF(); }
}
