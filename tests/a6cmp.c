/* SPDX-License-Identifier: MPL-2.0 */
/* a6cmp: interrupt code may use a5 and a6 for itself, and dos.library works for programs that have something else in a6. The same output from 3.1 and from ours (tests/a6test.py) */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/interrupts.h>
#include <exec/execbase.h>
#include <hardware/intbits.h>
#include <dos/dosextens.h>
#include <dos/rdargs.h>
#include <dos/datetime.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
extern struct ExecBase *SysBase; extern struct DosLibrary *DOSBase;
volatile ULONG n1, n2, n3, n4, seen;
extern void bad(void), good(void), last(void), hand(void);
asm("_bad: addq.l #1,_n1\n lea 0xdff000,a6\n move.l a6,a5\n move.l a6,a0\n move.l a6,a1\n moveq #-1,d1\n moveq #0,d0\n rts\n"
    "_good: move.l a1,_seen\n addq.l #1,_n2\n suba.l a6,a6\n suba.l a5,a5\n moveq #0,d0\n rts\n"
    "_last: addq.l #1,_n3\n lea 0x123456,a6\n moveq #1,d0\n rts\n"
    "_hand: addq.l #1,_n4\n move.w #0x800,0xdff09c\n suba.l a6,a6\n suba.l a5,a5\n rts\n");
/* call(offset, a6, d1..d5): d0; a6 and the kept registers have to come back */
LONG call(LONG off, ULONG a6, LONG d1, LONG d2, LONG d3, LONG d4, LONG d5); LONG kept = 1;
asm("_call: movem.l d2-d7/a2-a6,-(sp)\n move.l _DOSBase,a2\n add.l 48(sp),a2\n move.l 52(sp),a6\n movem.l 56(sp),d1-d5\n move.l #0x1234567,d7\n move.l a6,a3\n jsr (a2)\n cmp.l a3,a6\n bne.s 1f\n cmp.l #0x1234567,d7\n beq.s 2f\n1: clr.l _kept\n2: movem.l (sp)+,d2-d7/a2-a6\n rts\n");
static void run(ULONG a6, const char *what)
{
    static UBYTE b[256], buf[80]; LONG h, l, k, v[3]; struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); struct DateStamp s; struct RDArgs *r; ULONG x; printf("%s\n", what); fflush(stdout);
#define C(o, a, b, c, d, e) call(o, a6, (LONG)(a), (LONG)(b), (LONG)(c), (LONG)(d), (LONG)(e))
    h = C(-30, "RAM:a6 file", MODE_NEWFILE, 0, 0, 0); printf(" open %d", h != 0); k = C(-48, h, "one\ntwo\nthree\n", 14, 0, 0); printf(" write %ld", k); k = C(-342, h, "four\n", 0, 0, 0); printf(" fputs %ld", k); k = C(-312, h, 'x', 0, 0, 0); printf(" fputc %ld", k); x = 5; v[0] = 7; k = C(-354, h, "%ld\n", v, 0, 0); printf(" vfprintf %ld", k); k = C(-360, h, 0, 0, 0, 0); printf(" flush %d", k != 0); k = C(-66, h, 0, OFFSET_BEGINNING, 0, 0); printf(" seek %ld", k);
    memset(b, 0, 80); k = C(-42, h, b, 4, 0, 0); printf(" read %ld %.3s", k, b); k = C(-336, h, b, 80, 0, 0); printf(" fgets %d %.3s", k != 0, b); k = C(-306, h, 0, 0, 0, 0); printf(" fgetc %ld", k); k = C(-318, h, -1, 0, 0, 0); printf(" ungetc %d", k != 0); k = C(-324, h, b, 1, 5, 0); printf(" fread %ld", k); k = C(-390, h, f, 0, 0, 0); printf(" examinefh %d %ld", k != 0, k ? f->fib_Size : -1); k = C(-408, h, b, 80, 0, 0); printf(" name %d %s", k != 0, b); l = C(-372, h, 0, 0, 0, 0); printf(" dup %d", l != 0); C(-90, l, 0, 0, 0, 0); k = C(-36, h, 0, 0, 0, 0); printf(" close %d\n", k != 0);
    l = C(-84, "RAM:a6 file", SHARED_LOCK, 0, 0, 0); printf(" lock %d", l != 0); k = C(-102, l, f, 0, 0, 0); printf(" examine %d %s", k != 0, f->fib_FileName); h = C(-96, l, 0, 0, 0, 0); printf(" duplock %d", h != 0); C(-90, h, 0, 0, 0, 0); h = C(-210, l, 0, 0, 0, 0); printf(" parent %d", h != 0); k = C(-126, h, 0, 0, 0, 0); { LONG z = C(-84, "a6 file", SHARED_LOCK, 0, 0, 0); printf(" there %d", z != 0); C(-90, z, 0, 0, 0, 0); } C(-126, k, 0, 0, 0, 0); C(-90, h, 0, 0, 0, 0); k = C(-402, l, b, 80, 0, 0); printf(" name %d %s", k != 0, b); C(-90, l, 0, 0, 0, 0);
    k = C(-180, "RAM:a6 file", "hm", 0, 0, 0); printf(" comment %d", k != 0); k = C(-186, "RAM:a6 file", 2, 0, 0, 0); printf(" bits %d", k != 0); k = C(-78, "RAM:a6 file", "RAM:a6 other", 0, 0, 0); printf(" rename %d", k != 0); k = C(-72, "RAM:a6 other", 0, 0, 0, 0); printf(" delete %d", k != 0); k = C(-30, "RAM:a6 none", MODE_OLDFILE, 0, 0, 0); printf(" none %ld %ld", k, IoErr()); k = C(-120, "RAM:a6 dir", 0, 0, 0, 0); printf(" dir %d", k != 0); C(-90, k, 0, 0, 0, 0); k = C(-72, "RAM:a6 dir", 0, 0, 0, 0); printf(" delete %d\n", k != 0);
    k = C(-192, &s, 0, 0, 0, 0); printf(" date %d", k == (LONG)&s); C(-198, 2, 0, 0, 0, 0); k = C(-468, 205, "hm", b, 80, 0); printf(" fault %ld %s", k, b); k = C(-840, "a#?b", b, 80, 0, 0); printf(" pattern %ld", k); k = C(-846, "a#?b", b, 0, 0, 0); printf(" match?"); k = C(-150, "C:List", 0, 0, 0, 0); printf(" loadseg %d", k != 0); C(-156, k, 0, 0, 0, 0); k = C(-150, "SYS:nothing", 0, 0, 0, 0); printf(" loadseg %ld", k); k = C(-174, "RAM:", 0, 0, 0, 0); printf(" deviceproc %d", k != 0); k = C(-642, "RAM:x", 0, 0, 0, 0); printf(" getdevproc %d", k != 0); C(-648, k, 0, 0, 0, 0); k = C(-222, "Echo >RAM:a6x hello", 0, 0, 0, 0); printf(" execute %ld", k); k = C(-606, "Delete RAM:a6x QUIET", 0, 0, 0, 0); printf(" system %ld", k); k = C(-906, "RAM", 0, 0, 0, 0); (void)k;
    k = C(-900, "a6var", "yes", -1, 0x100, 0); printf(" setvar %d", k != 0); k = C(-906, "a6var", buf, 80, 0x100, 0); printf(" getvar %ld %s", k, buf); C(-912, "a6var", 0x100, 0, 0, 0); k = C(-228, DOS_RDARGS, 0, 0, 0, 0); printf(" object %d", k != 0); C(-234, DOS_RDARGS, k, 0, 0, 0); k = C(-552, "RAM", 0, 0, 0, 0); (void)r; printf(" cli %d\n", C(-492, 0, 0, 0, 0, 0) != 0); k = C(-948, "a line\n", 0, 0, 0, 0); printf(" putstr %ld\n", k); C(-474, 205, "hm", 0, 0, 0); C(-954, "vprintf %ld\n", v, 0, 0, 0); FreeDosObject(DOS_FIB, f); printf(" kept %ld\n", kept); fflush(stdout);
}
int main(void)
{
    static struct Interrupt a, b, c, d; struct Interrupt *old; ULONG t; UWORD en;
    a.is_Node.ln_Type = b.is_Node.ln_Type = c.is_Node.ln_Type = d.is_Node.ln_Type = NT_INTERRUPT; a.is_Node.ln_Pri = 127; b.is_Node.ln_Pri = 126; c.is_Node.ln_Pri = -128; a.is_Code = bad; b.is_Code = good; b.is_Data = (APTR)0x4321; c.is_Code = last; d.is_Code = hand;
    AddIntServer(INTB_VERTB, &a); AddIntServer(INTB_VERTB, &b); AddIntServer(INTB_VERTB, &c); for (t = 0; t < 200000 * 5; t++) n1 += 0; Delay(50); RemIntServer(INTB_VERTB, &a); RemIntServer(INTB_VERTB, &b); RemIntServer(INTB_VERTB, &c); printf("servers: %d %d %d data %lx\n", n1 > 20, n2 > 20, n3 > 20, seen); fflush(stdout);
    d.is_Node.ln_Name = "a6cmp"; Disable(); old = SetIntVector(INTB_RBF, &d); Enable(); en = *(volatile UWORD *)0xdff01c; *(volatile UWORD *)0xdff09a = 0x8800; for (t = 0; t < 50; t++) { *(volatile UWORD *)0xdff09c = 0x8800; Delay(1); } if (!(en & 0x800)) *(volatile UWORD *)0xdff09a = 0x800; Disable(); SetIntVector(INTB_RBF, old); Enable(); printf("handler: %ld\n", n4); fflush(stdout);
    run((ULONG)DOSBase, "a6 right"); run((ULONG)SysBase, "a6 exec"); run(0xdff000, "a6 custom"); run(0x12345, "a6 odd"); run(0, "a6 zero"); printf("end\n"); return 0;
}
