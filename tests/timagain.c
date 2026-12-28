/* SPDX-License-Identifier: MPL-2.0 */
/* timagain [CASE...], timagain look [N] - what does timer.device do when a request is sent again while it is still queued? pfs3aio 19.2 does that after an Inhibit(). For comparing two ROMs
 * (tests/timagain.py), in the emulator: it brings the device's list into disorder where the device does not see to it.
 * Another task has three requests under way, for 200, 400 and 600 ms. Request A is sent for 100, 300, 500 or 700 ms, and 40 ms later once more, for 100 to 700 ms. Units
 * MICROHZ, VBLANK, ECLOCK. Then: which came, how often and when, and does the device still work? Lines that begin with "~" are for reading. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Device *TimerBase;
static struct Task *me; static struct Unit *unit[3];
static struct MsgPort *volatile other;          /* the other task's port */
static volatile ULONG came[8]; static volatile int times[8]; static ULONG freq;
static ULONG us(void) { struct EClockVal e; ReadEClock(&e); return (ULONG)(((unsigned long long)e.ev_hi << 32 | e.ev_lo) * 1000000ULL / freq); }

static void beginio(APTR io)
{
    register struct IORequest *a1 __asm("a1") = io; register struct Device *a6 __asm("a6") = TimerBase;
    __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory");
}
/* the other task: notes when its requests come back, nothing else */
static void second(void)
{
    struct Message *m;
    other = CreateMsgPort(); Signal(me, SIGBREAKF_CTRL_F);
    for (;;) { WaitPort(other); while ((m = GetMsg(other))) { int i = (int)m->mn_Node.ln_Name; came[i] = us(); times[i]++; } }
}
static struct timerequest *make(struct MsgPort *p, int u, int name)
{
    struct timerequest *t = AllocMem(sizeof *t, MEMF_PUBLIC | MEMF_CLEAR);      /* never given back: a device in disorder may still have it */
    t->tr_node.io_Message.mn_ReplyPort = p; t->tr_node.io_Message.mn_Length = sizeof *t; t->tr_node.io_Message.mn_Node.ln_Name = (char *)name;
    t->tr_node.io_Device = TimerBase; t->tr_node.io_Unit = unit[u]; return t;
}
static LONG abortio(APTR io)
{
    register struct IORequest *a1 __asm("a1") = io; register struct Device *a6 __asm("a6") = TimerBase; register LONG d0 __asm("d0");
    __asm volatile("jsr a6@(-36:W)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory"); return d0;
}
static void go(struct timerequest *t, int u, ULONG ms)
{
    t->tr_node.io_Command = TR_ADDREQUEST; t->tr_node.io_Flags = 0; t->tr_time.tv_secs = 0;
    t->tr_time.tv_micro = u == 2 ? ms * (freq / 1000) : ms * 1000; beginio(t);
}
static void say(const char *n, int k, ULONG start, int due)
{
    LONG late = (LONG)(came[k] - start) / 1000 - due;
    printf(" %s %d", n, times[k]); if (times[k]) { if (!k && came[k] - start < 60000) printf(" at once"); else if (late < -3) printf(" EARLY"); else if (late > 45) printf(" LATE"); }
}

/* timagain look [N]: what the request looks like when it comes back, and by what the device knows it. A long one (10 s) of the other task is in the list as well */
static void look(int only)
{
    static const char *const how[] = { "sent again", "sent again, type 0", "sent again, type 7", "sent again, QUICK", "sent again to another unit", "sent again, time 0", "copy of a queued one", "new, type 5", "new, type 5, links not 0",
        "queued, now GETSYSTIME", "queued, now command 77", "sent again, fetched, sent", "finished, not fetched, sent" };
    struct MsgPort *port = CreateMsgPort(); struct Message *m; int u, k, n;
    for (u = 0; u < 5; u++) for (k = 0; k < 13; k++) if (only < 0 || only == u * 13 + k) {
        struct timerequest *A = make(port, 0, 0), *Z; ULONG s; struct timeval v; struct EClockVal e; int j;
        if (u == 4 || u == 3) { static struct Unit *more[5]; if (!more[u]) { OpenDevice("timer.device", u, (APTR)A, 0); more[u] = A->tr_node.io_Unit; } A->tr_node.io_Unit = more[u]; } else A->tr_node.io_Unit = unit[u];
        Z = make(other, 0, 6); Z->tr_node.io_Unit = A->tr_node.io_Unit; s = us();
#define TIME(t, ms) { (t)->tr_node.io_Command = TR_ADDREQUEST; (t)->tr_node.io_Flags = 0; if (u == 3) { GetSysTime(&v); v.tv_micro += (ms) * 1000UL; while (v.tv_micro >= 1000000) { v.tv_micro -= 1000000; v.tv_secs++; } (t)->tr_time = v; } \
        else if (u == 4) { ULONG o; ReadEClock(&e); o = e.ev_lo; e.ev_lo += (ms) * (freq / 1000); if (e.ev_lo < o) e.ev_hi++; (t)->tr_time.tv_secs = e.ev_hi; (t)->tr_time.tv_micro = e.ev_lo; } \
        else if (u == 2) { (t)->tr_time.tv_secs = 0; (t)->tr_time.tv_micro = (ms) * (freq / 1000); } else { (t)->tr_time.tv_secs = (ms) / 1000; (t)->tr_time.tv_micro = (ms) % 1000 * 1000; } }
        printf("unit %d %s:", u, how[k]); fflush(stdout);
        times[6] = 0; TIME(Z, 700) beginio(Z);
        TIME(A, 300)
        if (k == 7) A->tr_node.io_Message.mn_Node.ln_Type = 5;
        if (k == 8) { A->tr_node.io_Message.mn_Node.ln_Type = 5; A->tr_node.io_Message.mn_Node.ln_Succ = A->tr_node.io_Message.mn_Node.ln_Pred = (APTR)&A->tr_time; }
        beginio(A);
        if (k < 7 || k > 8) {
            if (k == 12) { abortio(A); TIME(A, 5) while (!GetMsg(port)) ; beginio(A); }
            while (us() - s < 40000) ;
            if (k == 6) { struct timerequest *B = make(port, 0, 0); *B = *A; A = B; }
            TIME(A, 200)
            if (k == 1) A->tr_node.io_Message.mn_Node.ln_Type = 0;
            if (k == 2) A->tr_node.io_Message.mn_Node.ln_Type = 7;
            if (k == 3) A->tr_node.io_Flags = IOF_QUICK;
            if (k == 4) A->tr_node.io_Unit = unit[u == 1 ? 0 : 1];
            if (k == 5) A->tr_time.tv_secs = A->tr_time.tv_micro = 0;
            if (k == 9) A->tr_node.io_Command = TR_GETSYSTIME;
            if (k == 10) A->tr_node.io_Command = 77;
            beginio(A); printf(" [flags %x err %d type %d]", A->tr_node.io_Flags, A->tr_node.io_Error, A->tr_node.io_Message.mn_Node.ln_Type);
            if (k == 11) { while (GetMsg(port)) ; TIME(A, 200) beginio(A); }
        }
        for (n = 0; us() - s < 1000000; ) while ((m = GetMsg(port))) { struct timerequest *q = (APTR)m; ULONG at = (us() - s) / 1000; n++;
            printf(" %s ms: err %d flags %x type %d time %s;", at < 55 ? "40" : at < 100 ? "60" : at < 275 ? "240" : at < 350 ? "300" : at < 750 ? "700" : "?", q->tr_node.io_Error, q->tr_node.io_Flags, m->mn_Node.ln_Type, k == 9 ? "-" : q->tr_time.tv_secs || q->tr_time.tv_micro ? "not 0" : "0"); }
        printf(" %d in all, the other one %d", n, times[6]);
        j = 0; if (k != 7 && k != 8) { j = abortio(A); printf(", AbortIO %d", j); while (GetMsg(port)) printf(" and a message"); }
        printf("\n");
    }
}

int main(int argc, char **argv)
{
    static const int due[4] = { 100, 300, 500, 700 }; int c, i, u, only = argc > 1;
    struct MsgPort *port = CreateMsgPort(); struct timerequest *t = (APTR)CreateIORequest(port, sizeof *t); struct Task *task; char *stack;
    setvbuf(stdout, NULL, _IOLBF, 1024);
    for (u = 0; u < 3; u++) { if (OpenDevice("timer.device", u, (APTR)t, 0)) return 20; unit[u] = t->tr_node.io_Unit; TimerBase = t->tr_node.io_Device; }
    { struct EClockVal e; freq = ReadEClock(&e); }
    me = FindTask(0); task = AllocMem(sizeof *task, MEMF_PUBLIC | MEMF_CLEAR); stack = AllocMem(8192, MEMF_PUBLIC);
    task->tc_Node.ln_Type = NT_TASK; task->tc_Node.ln_Pri = 5; task->tc_Node.ln_Name = "timagain.second"; task->tc_SPLower = stack; task->tc_SPUpper = stack + 8192; task->tc_SPReg = stack + 8192;
    task->tc_MemEntry.lh_Head = (APTR)&task->tc_MemEntry.lh_Tail; task->tc_MemEntry.lh_TailPred = (APTR)&task->tc_MemEntry.lh_Head;
    AddTask(task, second, 0); Wait(SIGBREAKF_CTRL_F);
    if (argc > 1 && !strcmp(argv[1], "look")) { look(argc > 2 ? atoi(argv[2]) : -1); goto out; }
    for (c = 0; c < 48; c++) {
        int a = c & 3, b = c >> 2 & 3; struct timerequest *A; struct Message *m; ULONG s;
        if (only) { for (i = 1; i < argc && atoi(argv[i]) != c; i++) ; if (i == argc) continue; }
        u = c >> 4;
        printf("case %d unit %d A %d again %d:", c, u, due[a], due[b]); fflush(stdout);
        Forbid(); for (i = 0; i < 8; i++) came[i] = times[i] = 0; Permit();
        A = make(port, u, 0); s = us();
        for (i = 1; i < 4; i++) go(make(other, u, i), u, 200 * i);
        go(A, u, due[a]);
        while (us() - s < 40000) ;
        go(A, u, due[b] - 40);
        while (us() - s < 1000000) while ((m = GetMsg(port))) { i = (int)m->mn_Node.ln_Name; came[i] = us(); times[i]++; }
        say("A", 0, s, due[b]); say("B", 1, s, 200); say("C", 2, s, 400); say("D", 3, s, 600);
        /* does it still work? one of each task */
        { ULONG s2 = us(); go(make(port, u, 4), u, 50); go(make(other, u, 5), u, 80);
          while (us() - s2 < 200000) while ((m = GetMsg(port))) { i = (int)m->mn_Node.ln_Name; came[i] = us(); times[i]++; }
          say("| E", 4, s2, 50); say("F", 5, s2, 80); }
        printf("\n~ at"); for (i = 0; i < 4; i++) printf(" %ld", times[i] ? (came[i] - s) / 1000 : -1); printf("\n");
    }
out:
    printf("ended\n"); Forbid(); RemTask(task); Permit();
    return 0;
}
