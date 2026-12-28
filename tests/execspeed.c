/* SPDX-License-Identifier: MPL-2.0 */
/* execspeed - how long exec.library's most used calls take, in 1/100 microseconds each; with an argument: Alert(argument), for a picture */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <devices/timer.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Device *TimerBase; struct IntuitionBase *IntuitionBase;
static struct Task *me, *other; static struct SignalSemaphore sem; static UBYTE *src, *dst; static struct MsgPort *port; static struct Message msg; static char out[100]; static struct List l; static struct Node nd[20]; static APTR pool;
static void put(void) { __asm volatile("move.b d0,(a3)+"); }
static void partner(void) { for (;;) { ULONG s = Wait(SIGBREAKF_CTRL_E | SIGBREAKF_CTRL_C); if (s & SIGBREAKF_CTRL_C) break; Signal(me, SIGBREAKF_CTRL_E); } Forbid(); Signal(me, SIGBREAKF_CTRL_F); }
static void nothing(void) { }
static void forbid(void) { Forbid(); Permit(); }
static void disable(void) { Disable(); Enable(); }
static void alloc(void) { FreeMem(AllocMem(100, MEMF_PUBLIC), 100); }
static void allocclear(void) { FreeMem(AllocMem(4096, MEMF_PUBLIC | MEMF_CLEAR), 4096); }
static void allocvec(void) { FreeVec(AllocVec(300, 0)); }
static void pooled(void) { FreePooled(pool, AllocPooled(pool, 40), 40); }
static void t_signal(void) { Signal(me, SIGBREAKF_CTRL_D); SetSignal(0, SIGBREAKF_CTRL_D); }
static void switches(void) { Signal(other, SIGBREAKF_CTRL_E); Wait(SIGBREAKF_CTRL_E); }
static void semaphore(void) { ObtainSemaphore(&sem); ReleaseSemaphore(&sem); }
static void t_message(void) { PutMsg(port, &msg); GetMsg(port); }
static void t_open(void) { CloseLibrary(OpenLibrary("utility.library", 0)); }
static void t_format(void) { static LONG d[] = { 12345, 0xABCDEF, (LONG)"text" }; RawDoFmt("%ld %lx %s", d, (VOID (*)())put, out); }
static void t_name(void) { FindName(&l, "node 19"); }
static void t_queue(void) { Remove(&nd[10]); Enqueue(&l, &nd[10]); }
static void c10(void) { CopyMem(src, dst, 10); }
static void c100(void) { CopyMem(src, dst, 100); }
static void c4000(void) { CopyMem(src, dst, 4000); }
static void c4000o(void) { CopyMem(src + 1, dst, 4000); }
static void c4000w(void) { CopyMem(src + 2, dst, 4000); }
static void c64k(void) { CopyMem(src, dst, 65536); }
static void quick(void) { CopyMemQuick(src, dst, 1000); }
static void cache(void) { CacheClearU(); }
static const struct { char *n; void (*f)(void); } T[] = { {"loop", nothing}, {"Forbid+Permit", forbid}, {"Disable+Enable", disable}, {"AllocMem 100+FreeMem", alloc}, {"AllocMem 4096 CLEAR+FreeMem", allocclear}, {"AllocVec 300+FreeVec", allocvec}, {"AllocPooled+FreePooled", pooled}, {"Signal+SetSignal", t_signal}, {"two task switches", switches}, {"Obtain+ReleaseSemaphore", semaphore}, {"PutMsg+GetMsg", t_message}, {"Open+CloseLibrary", t_open}, {"RawDoFmt", t_format}, {"FindName, 20th", t_name}, {"Remove+Enqueue", t_queue}, {"CopyMem 10", c10}, {"CopyMem 100", c100}, {"CopyMem 4000", c4000}, {"CopyMem 4000 odd", c4000o}, {"CopyMem 4000 word", c4000w}, {"CopyMem 65536", c64k}, {"CopyMemQuick 1000", quick}, {"CacheClearU", cache} };
int main(int argc, char **argv)
{
	struct timerequest tr; struct EClockVal a, b; ULONG e, i, k, n; static char nn[20][10]; memset(&tr, 0, sizeof tr);
	if (argc > 4) {				/* x of the four pieces of text: DisplayAlert() */
		static UBYTE t[200]; static char *w[] = { "Recoverable Alert.", "Press left mouse button to continue.", "Error:  0100 0005", "Task:  00000000" }; UBYTE *q = t; IntuitionBase = (APTR)OpenLibrary("intuition.library", 0);
		for (i = 0; i < 4; i++) { n = atoi(argv[1 + i]); *q++ = n >> 8; *q++ = n; *q++ = i < 2 ? 15 : 30; strcpy((char *)q, w[i]); q += strlen(w[i]) + 1; *q++ = i < 3; }
		OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)&tr, 0); TimerBase = tr.tr_node.io_Device; ReadEClock(&a); if (argc > 5) TimedDisplayAlert(0, t, 40, atoi(argv[5])); else DisplayAlert(0, t, 40); e = ReadEClock(&b); printf("%lu ms\n", (b.ev_lo - a.ev_lo) / (e / 1000)); return 0;
	}
	if (argc > 1) { OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)&tr, 0); TimerBase = tr.tr_node.io_Device; ReadEClock(&a); Alert(strtoul(argv[1], 0, 16)); e = ReadEClock(&b); printf("back after %lu ms\n", (b.ev_lo - a.ev_lo) / (e / 1000)); return 0; }
	OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)&tr, 0); TimerBase = tr.tr_node.io_Device; me = FindTask(0); src = AllocMem(66000, 0); dst = AllocMem(66000, 0); port = CreateMsgPort(); InitSemaphore(&sem); pool = CreatePool(0, 4096, 1024);
	l.lh_Head = (APTR)&l.lh_Tail; l.lh_TailPred = (APTR)&l.lh_Head; for (i = 0; i < 20; i++) { sprintf(nn[i], "node %lu", i); nd[i].ln_Name = nn[i]; AddTail(&l, &nd[i]); }
	other = (struct Task *)CreateNewProcTags(NP_Entry, (ULONG)partner, NP_Priority, 1, TAG_END);
	for (i = 0; i < sizeof T / sizeof *T; i++) {
		for (n = 4; ; n *= 4) { e = ReadEClock(&a); for (k = 0; k < n; k++) T[i].f(); ReadEClock(&b); if (b.ev_lo - a.ev_lo > e / 40) break; }
		printf("%-28s %8lu\n", T[i].n, (b.ev_lo - a.ev_lo) * (1000000000UL / (e / 10)) / n / 100);
	}
	Signal(other, SIGBREAKF_CTRL_C); Wait(SIGBREAKF_CTRL_F); FreeMem(src, 66000); FreeMem(dst, 66000); DeleteMsgPort(port); DeletePool(pool); CloseDevice((struct IORequest *)&tr);
	return 0;
}
