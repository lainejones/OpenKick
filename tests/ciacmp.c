/* SPDX-License-Identifier: MPL-2.0 */
/* ciacmp: what ciaa/ciab.resource, disk.resource, battclock.resource and battmem.resource look like and answer. No addresses, so that two ROMs can be compared.
 * a letter for each part (abdkm); "w" also sets the clock and the battery memory (emulators only) */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <hardware/cia.h>
#include <hardware/intbits.h>
#include <resources/disk.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
/* every piece goes out at once: after a crash the last one is there */
static void say(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); }
#define printf say
#define ciab ((volatile struct CIA *)0xbfd000)
static long call(APTR base, long off, long d0, long d1, long a1, long pa0)
{
    register long r0 __asm("d0") = d0; register long r1 __asm("d1") = d1; register long ra __asm("a1") = a1; register long rb __asm("a0") = pa0; register APTR a6 __asm("a6") = base; register APTR a2 __asm("a2") = (char *)base + off;
    __asm volatile("jsr (a2)" : "+r"(r0), "+r"(r1), "+r"(ra), "+r"(rb) : "r"(a6), "r"(a2) : "cc", "memory"); return r0;
}
static const char *s(const char *p) { static char b[4][80]; static int n; int i = 0; if (!p) return "(none)"; n = (n + 1) & 3; while (*p && i < 78) { if (*p >= ' ') b[n][i++] = *p; p++; } b[n][i] = 0; return b[n]; }
static struct Library *show(const char *name, const char *tag)
{
    struct Resident *t = FindResident((STRPTR)tag); struct Library *l = OpenResource((STRPTR)name); int i;
    printf("== %s\n", name);
    if (t) printf(" tag flags %02x version %d type %d pri %d name \"%s\" id \"%s\"\n", t->rt_Flags, t->rt_Version, t->rt_Type, t->rt_Pri, s(t->rt_Name), s(t->rt_IdString));
    if (!l) { printf(" not there\n"); return 0; }
    printf(" node type %d pri %d name \"%s\" flags %02x neg %u pos %u version %u.%u id \"%s\" open %u sum %d\n", l->lib_Node.ln_Type, l->lib_Node.ln_Pri, s(l->lib_Node.ln_Name), l->lib_Flags, l->lib_NegSize, l->lib_PosSize, l->lib_Version, l->lib_Revision, s(l->lib_IdString), l->lib_OpenCnt, l->lib_Sum != 0);
    for (i = sizeof(*l); i < l->lib_PosSize; i += 2) {
        ULONG v = *(ULONG *)((char *)l + i);
        if (i + 4 <= l->lib_PosSize && v == (ULONG)SysBase) { printf(" Exec"); i += 2; } else if (i + 4 <= l->lib_PosSize && v == (ULONG)l) { printf(" self"); i += 2; }
        else if (i + 4 <= l->lib_PosSize && v >= (ULONG)l && v < (ULONG)l + l->lib_PosSize) { printf(" self+%ld", v - (ULONG)l); i += 2; }
        else if (i + 4 <= l->lib_PosSize && v >= 0xf80000 && v < 0x1000000) { printf(" ROM"); i += 2; } else if (i + 4 <= l->lib_PosSize && v >= 0x07000000 && v < 0x08000000) { printf(" fast"); i += 2; }
        else printf(" %04lx", v >> 16);
    }
    printf("\n"); return l;
}
static void server(int n)
{
    struct IntVector *v = &SysBase->IntVects[n]; struct Interrupt *i; printf(" interrupt %d:", n);
    if (n == INTB_PORTS || n == INTB_EXTER || n == INTB_VERTB) { for (i = (APTR)((struct List *)v->iv_Data)->lh_Head; i->is_Node.ln_Succ; i = (APTR)i->is_Node.ln_Succ) printf(" [%s pri %d type %d]", s(i->is_Node.ln_Name), i->is_Node.ln_Pri, i->is_Node.ln_Type); printf("\n"); }
    else printf(" %s\n", v->iv_Node ? s(v->iv_Node->ln_Name) : "(no node)");
}
/* our interrupt code: what is in the registers */
struct Seen { ULONG n, d[2], a[7], res; } seen, seen2;
extern void hit(void);
/* and what a disk interrupt's code finds: d0-d1, a0, a5, a6, which causes are on, which have come, the processor's level */
struct Disk { ULONG n, d[2], a[3]; UWORD on, come, sr; } dk;
extern void dhit(void);
__asm("_dhit: addq.l #1,(a1)\n movem.l d0-d1/a0/a5-a6,4(a1)\n move.w 0xdff01c,24(a1)\n move.w 0xdff01e,26(a1)\n move.w sr,28(a1)\n moveq #0,d0\n rts");
static void entry(const char *what, UWORD bit, struct DiscResourceUnit *u)
{
    struct Interrupt *i = bit == 2 ? &u->dru_DiscBlock : &u->dru_DiscSync; APTR od = i->is_Data; void (*oc)() = i->is_Code; UWORD on = *(volatile UWORD *)0xdff01c & 0x1002;
    memset(&dk, 0, sizeof(dk)); i->is_Data = &dk; i->is_Code = dhit; *(volatile UWORD *)0xdff09a = 0x8000 | bit; *(volatile UWORD *)0xdff09c = 0x8000 | bit; Delay(1);
    printf(" %s enters: %ld d1 %04lx a0 %s a5 %s a6 %s on %04x come %04x sr %04x, on before %04x\n", what, dk.n, dk.d[1] & 0x1002, dk.a[0] == 0xdff000 ? "custom" : "other", dk.a[1] == (ULONG)dhit ? "code" : "other", dk.a[2] == (ULONG)SysBase ? "exec" : "other", dk.on & 0x5002, dk.come & 0x1002, dk.sr & 0x2700, on);
    i->is_Data = od; i->is_Code = oc; *(volatile UWORD *)0xdff09a = 0x1002 & ~on; *(volatile UWORD *)0xdff09c = 0x1002;
}
__asm("_hit: addq.l #1,(a1)\n movem.l d0-d1/a0-a6,4(a1)\n moveq #0,d0\n rts");
/* asks for its own interrupt again, the first two times */
struct Again { ULONG n; APTR base; UBYTE bit; } again;
extern void rehit(void);
__asm("_rehit: move.l a6,-(sp)\n addq.l #1,(a1)\n cmp.l #3,(a1)\n jcc 1f\n move.b 8(a1),d0\n move.l 4(a1),a6\n jsr -24(a6)\n1: move.l (sp)+,a6\n moveq #0,d0\n rts");
static struct Interrupt one, two;
static const char *opt = "abdkm";
static void keeps(const char *w, APTR base, long off, long d0, long a1);
static void cia(struct Library *l, int b)
{
    int i; struct Interrupt *o; long x;
    one.is_Node.ln_Type = two.is_Node.ln_Type = NT_INTERRUPT; one.is_Node.ln_Name = "one"; two.is_Node.ln_Name = "two"; one.is_Data = &seen; two.is_Data = &seen2; one.is_Code = two.is_Code = hit;
    { volatile UBYTE *h = b ? (UBYTE *)0xbfd000 : (UBYTE *)0xbfe001; printf(" chip: ddr %02x %02x port b %02x control %02x %02x\n", h[0x200], h[0x300], b ? h[0x100] : 0, h[0xe00] & (b ? 0xff : 0xfe), h[0xf00] & 0xfe); }
    printf(" able(0) %lx set(0) %lx\n", call(l, -18, 0, 0, 0, 0), call(l, -24, 0, 0, 0, 0) & 0x1b);
    if (!b && !strchr(opt, 'p')) call(l, -24, 4, 0, 0, 0);         /* the alarm waits and has no owner under our timer.device: 3.1's resource then crashes when a taken bit is asked for ("p" leaves it) */
    if (!b && strchr(opt, 'q')) {                   /* both timers of CIA-A, in the other order; does the clock go on? */
        struct DateStamp x, y; long k;
        for (i = 1; i >= 0; i--) { o = (APTR)call(l, -6, i, 0, (long)(i ? &two : &one), 0); printf(" timer %c: %s, able %lx\n", 'A' + i, o ? s(o->is_Node.ln_Name) : "free", call(l, -18, 0, 0, 0, 0)); if (o && o != &one && o != &two) {
            DateStamp(&x); Delay(25); DateStamp(&y); k = (y.ds_Minute - x.ds_Minute) * 3000 + y.ds_Tick - x.ds_Tick; printf(" Delay(25) took %s\n", k > 22 && k < 29 ? "25" : "something else"); }
            else { DateStamp(&x); Delay(25); DateStamp(&y); k = (y.ds_Minute - x.ds_Minute) * 3000 + y.ds_Tick - x.ds_Tick; printf(" ours; Delay(25) took %s, cra %02x crb %02x\n", k > 22 && k < 29 ? "25" : "something else", *(volatile UBYTE *)0xbfee01 & 1, *(volatile UBYTE *)0xbfef01 & 1); } }
        for (i = 0; i < 2; i++) { o = (APTR)call(l, -6, i, 0, (long)&one, 0); if (o == &one || o == &two || !o) call(l, -12, i, 0, (long)(o ? o : &one), 0); }
        printf(" given back: able %lx\n", call(l, -18, 0, 0, 0, 0));
    }
    for (i = 0; i < 5; i++) { o = (APTR)call(l, -6, i, 0, (long)&one, 0); printf(" bit %d: %s", i, o ? s(o->is_Node.ln_Name) : "free"); if (!o) { printf(" able %lx", call(l, -18, 0, 0, 0, 0)); o = (APTR)call(l, -6, i, 0, (long)&two, 0); printf(" again: %s", o ? s(o->is_Node.ln_Name) : "free");
        call(l, -12, i, 0, (long)&one, 0); printf(" able %lx", call(l, -18, 0, 0, 0, 0)); } printf("\n"); }
    if (!b) return;
    /* timer B of CIA-B, or A if B is not free */
    for (i = 1; i >= 0; i--) {
        volatile UBYTE *lo = i ? &ciab->ciatblo : &ciab->ciatalo, *hi = i ? &ciab->ciatbhi : &ciab->ciatahi, *cr = i ? &ciab->ciacrb : &ciab->ciacra;
        if (call(l, -6, i, 0, (long)&one, 0)) continue;
        memset(&seen, 0, sizeof(seen)); printf(" timer %c: able after add %lx,", 'A' + i, call(l, -18, 0, 0, 0, 0)); *cr = 0x08; *lo = 0; *hi = 2; Delay(2); *cr = 0x08;
        printf(" ran %ld, d0 %lx d1 %lx, a1 data %d, a5 code %d, a6: %s\n", seen.n, seen.d[0], seen.d[1] & 0xffff0000 ? 1L : seen.d[1], seen.a[1] == (ULONG)&seen, seen.a[5] == (ULONG)hit, seen.a[6] == (ULONG)l ? "resource" : seen.a[6] == (ULONG)SysBase ? "exec" : "other");
        x = call(l, -18, 1 << i, 0, 0, 0); printf(" off: %lx,", x); seen.n = 0; *lo = 0; *hi = 2; Delay(2); printf(" ran %ld, waiting %lx,", seen.n, call(l, -24, 0, 0, 0, 0) & (1 << i)); x = call(l, -18, 0x80 | 1 << i, 0, 0, 0); Delay(1); printf(" on: %lx ran %ld waiting %lx\n", x, seen.n, call(l, -24, 0, 0, 0, 0) & (1 << i));
        seen.n = 0; x = call(l, -24, 0x80 | 1 << i, 0, 0, 0); Delay(1); printf(" cause: %lx ran %ld waiting %lx\n", x & (1 << i), seen.n, call(l, -24, 0, 0, 0, 0) & (1 << i));
        call(l, -18, 1 << i, 0, 0, 0); seen.n = 0; x = call(l, -24, 0x80 | 1 << i, 0, 0, 0); printf(" cause while off: %lx waiting %lx,", x & (1 << i), call(l, -24, 0, 0, 0, 0) & (1 << i)); x = call(l, -24, 1 << i, 0, 0, 0); printf(" clear: %lx waiting %lx ran %ld\n", x & (1 << i), call(l, -24, 0, 0, 0, 0) & (1 << i), seen.n);
        printf(" upper bits: able %lx set %lx\n", call(l, -18, 0x12345600, 0, 0, 0), call(l, -24, 0x12345600, 0, 0, 0) & (1 << i)); call(l, -12, i, 0, (long)&one, 0); printf(" removed: able %lx\n", call(l, -18, 0, 0, 0, 0));
        call(l, -24, 1 << i, 0, 0, 0); seen.n = seen2.n = 0; call(l, -24, 0x80 | 1 << i, 0, 0, 0); printf(" cause without an owner: waiting %lx", call(l, -24, 0, 0, 0, 0) & (1 << i)); call(l, -6, i, 0, (long)&one, 0); printf(", then added: ran %ld waiting %lx\n", seen.n, call(l, -24, 0, 0, 0, 0) & (1 << i));
        call(l, -12, i, 0, (long)&one, 0);
        { struct Interrupt r = one; again.n = 0; again.base = l; again.bit = 0x80 | 1 << i; r.is_Data = &again; r.is_Code = (void (*)())rehit; call(l, -24, 1 << i, 0, 0, 0); call(l, -6, i, 0, (long)&r, 0); call(l, -24, 0x80 | 1 << i, 0, 0, 0); Delay(5);
          printf(" asks for itself: ran %ld waiting %lx\n", again.n, call(l, -24, 0, 0, 0, 0) & (1 << i)); call(l, -12, i, 0, (long)&r, 0); call(l, -24, 1 << i, 0, 0, 0); }
        keeps("add", l, -6, i, (long)&one); keeps("add, taken", l, -6, i, (long)&two); keeps("able", l, -18, 0, 0); keeps("set", l, -24, 0, 0); keeps("remove", l, -12, i, (long)&one); call(l, -6, i, 0, (long)&one, 0);
        call(l, -12, i, 0, (long)&two, 0); printf(" removed with another pointer: able %lx", call(l, -18, 0, 0, 0, 0)); o = (APTR)call(l, -6, i, 0, (long)&two, 0); printf(" add: %s\n", o ? s(o->is_Node.ln_Name) : "free"); call(l, -12, i, 0, (long)(o ? o : &two), 0); break;
    }
}
/* which of the registers a call may use are as before? */
ULONG kr[4];
static void keeps(const char *w, APTR base, long off, long d0, long a1)
{
    register long r0 __asm("d0") = d0; register long r1 __asm("d1") = 0x11111111; register long ra __asm("a1") = a1 ? a1 : 0x33333333; register long rb __asm("a0") = 0x22222222; register APTR a6 __asm("a6") = base; register APTR a2 __asm("a2") = (char *)base + off;
    __asm volatile("jsr (a2)\n movem.l d0-d1/a0-a1,_kr" : "+r"(r0), "+r"(r1), "+r"(ra), "+r"(rb) : "r"(a6), "r"(a2) : "cc", "memory");
    printf("  %s keeps%s%s%s\n", w, kr[1] == 0x11111111 ? " d1" : "", kr[2] == 0x22222222 ? " a0" : "", kr[3] == (a1 ? a1 : 0x33333333) ? " a1" : "");
}
static struct DiscResourceUnit u1, u2;
static struct MsgPort *mp;
static void disk(struct DiscResource *r)
{
    int i; long x; struct Library *l = &r->dr_Library;
    printf(" flags %02x init %02x current %d waiting %d ids %08lx %08lx %08lx %08lx task %d cia %s\n", r->dr_Flags, r->dr_UnitInit, r->dr_Current != 0, r->dr_Waiting.lh_Head->ln_Succ != 0, r->dr_UnitID[0], r->dr_UnitID[1], r->dr_UnitID[2], r->dr_UnitID[3], r->dr_CurrTask != 0, r->dr_CiaResource ? s(r->dr_CiaResource->lib_Node.ln_Name) : "none");
    printf(" ints \"%s\" type %d pri %d, \"%s\" type %d pri %d, \"%s\" type %d pri %d, data %d %d %d\n", s(r->dr_DiscBlock.is_Node.ln_Name), r->dr_DiscBlock.is_Node.ln_Type, r->dr_DiscBlock.is_Node.ln_Pri, s(r->dr_DiscSync.is_Node.ln_Name), r->dr_DiscSync.is_Node.ln_Type, r->dr_DiscSync.is_Node.ln_Pri, s(r->dr_Index.is_Node.ln_Name), r->dr_Index.is_Node.ln_Type, r->dr_Index.is_Node.ln_Pri, r->dr_DiscBlock.is_Data == r, r->dr_DiscSync.is_Data == r, r->dr_Index.is_Data == r);
    for (i = 0; i < 4; i++) printf(" unit %d: id %08lx", i, call(l, -30, i, 0, 0, 0)); printf("\n");
    for (i = 0; i < 4; i++) { x = call(l, -6, i, 0, 0, 0); printf(" alloc %d: %lx flags %02x", i, x, r->dr_Flags); if (x) { x = call(l, -6, i, 0, 0, 0); printf(" again %lx", x); call(l, -12, i, 0, 0, 0); printf(" free flags %02x", r->dr_Flags); } printf("\n"); }
    printf(" dmacon %04x adkcon %04x\n", *(volatile UWORD *)0xdff002 & 0x0210, *(volatile UWORD *)0xdff010 & 0x7f00);
    if (!(mp = CreateMsgPort())) return;
    u1.dru_Message.mn_ReplyPort = u2.dru_Message.mn_ReplyPort = mp; u1.dru_Message.mn_Node.ln_Name = "u1"; u2.dru_Message.mn_Node.ln_Name = "u2";
    u1.dru_DiscBlock.is_Code = u1.dru_DiscSync.is_Code = u1.dru_Index.is_Code = u2.dru_DiscBlock.is_Code = u2.dru_DiscSync.is_Code = u2.dru_Index.is_Code = hit;
    u1.dru_DiscBlock.is_Data = u1.dru_DiscSync.is_Data = u1.dru_Index.is_Data = &seen; u2.dru_DiscBlock.is_Data = u2.dru_DiscSync.is_Data = u2.dru_Index.is_Data = &seen2;
    for (i = 0; i < 50 && r->dr_Current; i++) Delay(5);
    x = call(l, -18, 0, 0, (long)&u1, 0); printf(" get u1: %s flags %02x current %s able %lx task %s\n", x == (long)&u1 ? "u1" : x ? "other" : "0", r->dr_Flags, r->dr_Current == &u1 ? "u1" : "other", call(r->dr_CiaResource, -18, 0, 0, 0, 0), r->dr_CurrTask == FindTask(0) ? "me" : r->dr_CurrTask ? "other" : "none");
    server(INTB_DSKBLK); server(INTB_DSKSYNC);
    printf(" intena %04x\n", *(UWORD *)0xdff01c & 0x1002); entry("block", 2, &u1); entry("sync", 0x1000, &u1);
    printf(" ready %d ports %02x %02x\n", (*(volatile UBYTE *)0xbfe001 >> 5) & 1, *(volatile UBYTE *)0xbfd100, *(volatile UBYTE *)0xbfe001 & 0x3c);
    memset(&seen, 0, sizeof(seen)); *(volatile UWORD *)0xdff09a = 0x8002; *(volatile UWORD *)0xdff09c = 0x8002; Delay(1); printf(" block: ran %ld a1 data %d a5 code %d a6: %s d1 %lx\n", seen.n, seen.a[1] == (ULONG)&seen, seen.a[5] == (ULONG)hit, seen.a[6] == (ULONG)SysBase ? "exec" : seen.a[6] == (ULONG)r ? "resource" : "other", seen.d[1]); *(volatile UWORD *)0xdff09c = 2;
    memset(&seen, 0, sizeof(seen)); *(volatile UWORD *)0xdff09a = 0x9000; *(volatile UWORD *)0xdff09c = 0x9000; Delay(1); printf(" sync: ran %ld a1 data %d a5 code %d a6: %s\n", seen.n, seen.a[1] == (ULONG)&seen, seen.a[5] == (ULONG)hit, seen.a[6] == (ULONG)SysBase ? "exec" : seen.a[6] == (ULONG)r ? "resource" : "other"); *(volatile UWORD *)0xdff09c = 0x1000;
    memset(&seen, 0, sizeof(seen)); call(r->dr_CiaResource, -18, 0x90, 0, 0, 0); call(r->dr_CiaResource, -24, 0x90, 0, 0, 0); Delay(1); printf(" index: ran %s a1 data %d a5 code %d a6: %s able %lx\n", seen.n ? "yes" : "no", seen.a[1] == (ULONG)&seen, seen.a[5] == (ULONG)hit, seen.a[6] == (ULONG)SysBase ? "exec" : seen.a[6] == (ULONG)r ? "resource" : seen.a[6] == (ULONG)r->dr_CiaResource ? "ciab" : "other", call(r->dr_CiaResource, -18, 0, 0, 0, 0));
    x = call(l, -18, 0, 0, (long)&u1, 0); printf(" get u1 again: %s flags %02x\n", x == (long)&u1 ? "u1" : x ? "other" : "0", r->dr_Flags);
    x = call(l, -18, 0, 0, (long)&u2, 0); printf(" get u2: %s waiting %d type %d\n", x ? "other" : "0", r->dr_Waiting.lh_Head->ln_Succ != 0, u2.dru_Message.mn_Node.ln_Type);
    
    *(volatile UWORD *)0xdff024 = 0x5555; call(l, -24, 0, 0, 0, 0); { struct Message *m = GetMsg(mp); printf(" give: message %s current %s flags %02x able %lx\n", m ? s(m->mn_Node.ln_Name) : "none", r->dr_Current == &u2 ? "u2" : r->dr_Current ? "other" : "none", r->dr_Flags, call(r->dr_CiaResource, -18, 0, 0, 0, 0)); }
    printf(" intena %04x\n", *(UWORD *)0xdff01c & 0x1002);
    x = call(l, -18, 0, 0, (long)&u2, 0); printf(" get u2 now: %s current %s flags %02x\n", x == (long)&u2 ? "u2" : x ? "other" : "0", r->dr_Current == &u2 ? "u2" : "other", r->dr_Flags);
    call(l, -24, 0, 0, 0, 0); printf(" give: current %d flags %02x intena %04x able %lx\n", r->dr_Current != 0, r->dr_Flags, *(UWORD *)0xdff01c & 0x1002, call(r->dr_CiaResource, -18, 0, 0, 0, 0)); server(INTB_DSKBLK); server(INTB_DSKSYNC);
    for (i = 0; i < 4; i++) { x = call(l, -36, i, 0, 0, 0); printf(" read %d: %08lx now %08lx", i, x, r->dr_UnitID[i]); } printf(" flags %02x init %02x\n", r->dr_Flags, r->dr_UnitInit);
    /* what do they do to the registers? u1 has the disk before, then u1 again, then u2 */
    {
        volatile UBYTE *p = (UBYTE *)0xbfd100; volatile UWORD *adk = (UWORD *)0xdff09e, *adkr = (UWORD *)0xdff010; UWORD old = *adkr;
#define LOOK(w) printf("  %s: port %02x adkcon %04x intena %04x come %04x\n", w, *p, *adkr & 0x7f00, *(UWORD *)0xdff01c & 0x1002, *(UWORD *)0xdff01e & 0x1002)
#define SETUP *p = 0x75; *adk = 0x7f00; *adk = 0x9500; *(volatile UWORD *)0xdff09c = 0x9002
        SETUP; LOOK("before"); call(l, -18, 0, 0, (long)&u1, 0); LOOK("get u1"); SETUP; call(l, -24, 0, 0, 0, 0); LOOK("give"); SETUP; call(l, -18, 0, 0, (long)&u1, 0); LOOK("get u1 again"); SETUP; call(l, -24, 0, 0, 0, 0); LOOK("give");
        SETUP; call(l, -18, 0, 0, (long)&u2, 0); LOOK("get u2"); SETUP; call(l, -18, 0, 0, (long)&u1, 0); LOOK("get u1, busy"); SETUP; call(l, -24, 0, 0, 0, 0); LOOK("give, one waits"); GetMsg(mp);
        SETUP; call(l, -6, 3, 0, 0, 0); LOOK("alloc"); call(l, -12, 3, 0, 0, 0); LOOK("free"); call(l, -36, 0, 0, 0, 0); LOOK("read id");
        keeps("get", l, -18, 0, (long)&u1); keeps("get, busy", l, -18, 0, (long)&u2); keeps("give, one waits", l, -24, 0, 0); GetMsg(mp); keeps("get the other", l, -18, 0, (long)&u2); keeps("give", l, -24, 0, 0);
        keeps("alloc", l, -6, 3, 0); keeps("free", l, -12, 3, 0); keeps("id", l, -30, 0, 0); keeps("read id", l, -36, 0, 0);
        *p = 0xff; *adk = 0x7f00; *adk = 0x8000 | (old & 0x7f00); *(volatile UWORD *)0xdff09c = 0x1002;
    }
    DeleteMsgPort(mp);
}
static UBYTE mem[40];
static void dump(int n) { int i; for (i = 0; i < n; i++) printf("%02x", mem[i]); }
int main(int c, char **v)
{
    struct Library *l; int i; const char *o = opt = c > 1 ? v[1] : opt; int w = strchr(o, 'w') != 0; long x, t; static const ULONG when[] = { 0, 59, 86399, 5097599, 5097600, 68169600 + 86399, 694224000, 536457599, 536457600, 946684799, 0x3fffffff, 0x7fffffff, 0x80000000, 0xf0000000 };
        server(INTB_PORTS); server(INTB_EXTER);
    if (strchr(o, 'a') && (l = show("ciaa.resource", "cia.resource"))) cia(l, 0);
    if (strchr(o, 'b') && (l = show("ciab.resource", "cia.resource"))) cia(l, 1);
    if (strchr(o, 'd') && (l = show("disk.resource", "disk.resource"))) disk((APTR)l);
    if (strchr(o, 'k') && (l = show("battclock.resource", "battclock.resource"))) {
        t = call(l, -12, 0, 0, 0, 0); { struct DateStamp d; DateStamp(&d); x = t - (d.ds_Days * 86400 + d.ds_Minute * 60 + d.ds_Tick / 50); } printf(" against DOS: %s\n", x > -5 && x < 5 ? "same" : "not the same"); if (!(x > -5 && x < 5)) printf(" off by %ld\n", x);
        if (w) { for (i = 0; i < sizeof(when) / 4; i++) { call(l, -18, when[i], 0, 0, 0); x = call(l, -12, 0, 0, 0, 0); printf(" set %lu: read %lu\n", when[i], x); } call(l, -6, 0, 0, 0, 0); printf(" reset: %ld\n", call(l, -12, 0, 0, 0, 0)); call(l, -18, t, 0, 0, 0); }
    }
    if ((l = OpenResource("battclock.resource")) && strchr(o, 'k')) keeps("read clock", l, -12, 0, 0);
    if ((l = OpenResource("battmem.resource")) && strchr(o, 'm')) { keeps("obtain", l, -6, 0, 0); keeps("release", l, -12, 0, 0); }
    if (l && (strchr(o, 'y') || strchr(o, 'z'))) {      /* all the battery memory: a pattern, or empty again */
        for (i = 0; i < 12; i++) mem[i] = strchr(o, 'z') ? 0 : 0x13 * (i + 1); call(l, -24, 0, 96, 0, (long)mem); printf(" written "); dump(12); printf("\n");
    }
    if (strchr(o, 'm') && (l = show("battmem.resource", "battmem.resource"))) {
        call(l, -6, 0, 0, 0, 0); call(l, -6, 0, 0, 0, 0); printf(" obtained twice\n"); call(l, -12, 0, 0, 0, 0); call(l, -12, 0, 0, 0, 0);
        static const short at[][2] = { { 0, 1 }, { 0, 8 }, { 0, 32 }, { 1, 1 }, { 1, 9 }, { 3, 3 }, { 7, 2 }, { 64, 8 }, { 65, 3 }, { 0, 104 }, { 0, 96 }, { 95, 1 }, { 96, 1 }, { 90, 20 }, { 103, 1 }, { 104, 1 }, { 200, 8 }, { 0, 0 }, { 5, 0 } };
        for (i = 0; i < sizeof(at) / 4; i++) { memset(mem, 0xa5, sizeof(mem)); x = call(l, -18, at[i][0], at[i][1], 0, (long)mem); printf(" read %d,%d: %ld ", at[i][0], at[i][1], x); dump(16); printf("\n"); }
        if (w) for (i = 0; i < sizeof(at) / 4; i++) { memset(mem, 0x5b, sizeof(mem)); if (at[i][0] + at[i][1] > 96) continue; memset(mem, 0x5b, sizeof(mem)); x = call(l, -24, at[i][0], at[i][1], 0, (long)mem); printf(" write %d,%d: %ld ", at[i][0], at[i][1], x); memset(mem, 0, sizeof(mem)); call(l, -18, 0, 96, 0, (long)mem); dump(16); printf("\n"); }
    }
    printf("ended\n"); return 0;
}
