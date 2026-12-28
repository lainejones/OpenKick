/* SPDX-License-Identifier: MPL-2.0 */
/* fputest switch   - do FPU registers survive task switches? (needs an FPU)
 * fputest math N    - results of the IEEE math libraries as hex, to compare between machines and with Python
 * The program itself uses no FPU except in the switch test. */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <dos/dostags.h>

typedef struct { ULONG h, l; } D;

static volatile LONG bad, done, go;
static struct Task *mainTask;

/* loads fp0-fp7 with seed + n, waits a while busy, compares */
static LONG hold(ULONG seed, ULONG loops)
{
    register ULONG s __asm("d0") = seed; register ULONG n __asm("d1") = loops; register LONG r __asm("d2");
    __asm volatile(
        ".chip 68040\n movel %0,d3\n fmovel d3,fp0\n addql #1,d3\n fmovel d3,fp1\n addql #1,d3\n fmovel d3,fp2\n addql #1,d3\n fmovel d3,fp3\n"
        " addql #1,d3\n fmovel d3,fp4\n addql #1,d3\n fmovel d3,fp5\n addql #1,d3\n fmovel d3,fp6\n addql #1,d3\n fmovel d3,fp7\n"
        "1: subql #1,%1\n bnes 1b\n moveq #0,%2\n"
        " fmovel fp0,d3\n subl %0,d3\n orl d3,%2\n fmovel fp1,d3\n subl %0,d3\n subql #1,d3\n orl d3,%2\n"
        " fmovel fp2,d3\n subl %0,d3\n subql #2,d3\n orl d3,%2\n fmovel fp3,d3\n subl %0,d3\n subql #3,d3\n orl d3,%2\n"
        " fmovel fp4,d3\n subl %0,d3\n subql #4,d3\n orl d3,%2\n fmovel fp5,d3\n subl %0,d3\n subql #5,d3\n orl d3,%2\n"
        " fmovel fp6,d3\n subl %0,d3\n subql #6,d3\n orl d3,%2\n fmovel fp7,d3\n subl %0,d3\n subql #7,d3\n orl d3,%2\n .chip 68020\n"
        : "+d"(s), "+d"(n), "=&d"(r) : : "d3", "cc");
    return r;
}

static void child(void)
{
    ULONG id = (ULONG)FindTask(0), k;
    for (k = 0; !go; k++) if (hold(id + k, 3000)) bad++;
    Forbid();
    done++;
    Signal(mainTask, SIGBREAKF_CTRL_E);
}

static int sw(void)
{
    int k, n = 0;
    ULONG own = 0;
    struct DateStamp a, b;
    if (!(SysBase->AttnFlags & (AFF_68881 | AFF_68882 | AFF_FPU40))) { printf("fputest switch: no FPU\n"); return 0; }
    mainTask = FindTask(0);
    for (k = 0; k < 3; k++) n += CreateNewProcTags(NP_Entry, (ULONG)child, NP_Name, (ULONG)"fputest child", NP_StackSize, 8192, TAG_END) != 0;
    DateStamp(&a);
    do {
        for (k = 0; k < 20; k++, own++) if (hold(own, 3000)) bad++;
        DateStamp(&b);
    } while ((b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick < 250);
    go = 1;
    while (done < n) Wait(SIGBREAKF_CTRL_E);
    printf("fputest switch: %d tasks, %ld rounds here, %ld wrong: %s\n", n + 1, own, bad, bad || n != 3 ? "FAIL" : "PASS");
    return bad ? 10 : 0;
}

/* d0-d3 in, d0/d1 out, function at -off(lib) */
extern ULONG gate(struct Library *lib, LONG off, ULONG *regs);
__asm(".text\n .globl _gate\n_gate: movem.l d2-d7/a2-a6,-(sp)\n lea _gresume(pc),a1\n move.l a1,_where\n move.l sp,_oldsp\n"
      " move.l 48(sp),a6\n move.l 52(sp),d7\n move.l 56(sp),a5\n movem.l (a5),d0-d3\n"
      " jsr (a6,d7.l)\n move.l _oldsp,a5\n move.l 56(a5),a5\n movem.l d0-d1,(a5)\n moveq #0,d0\n bra 1f\n"
      "_gresume: move.l _oldsp,sp\n move.l _vector,d0\n1: movem.l (sp)+,d2-d7/a2-a6\n rts\n");
extern void trapped();                  /* tc_TrapCode: notes vector and address, goes on at `where' */
extern ULONG vector, trappc;

/* 1.0, 0.5, ... : the same numbers in single and double, exact in both */
static const struct { ULONG s; D d; } in[] = {
    { 0x3F800000, { 0x3FF00000, 0 } }, { 0x3F000000, { 0x3FE00000, 0 } }, { 0x3E800000, { 0x3FD00000, 0 } }, { 0x40400000, { 0x40080000, 0 } },
    { 0x3DCCCCCD, { 0x3FB99999, 0xA0000000 } }, { 0x3F7FFFFE, { 0x3FEFFFFF, 0xC0000000 } }, { 0x40490FDB, { 0x400921FB, 0x60000000 } },
    { 0x42C80000, { 0x40590000, 0 } }, { 0x3A83126F, { 0x3F50624D, 0xE0000000 } }, { 0x3F3504F3, { 0x3FE6A09E, 0x60000000 } },
    { 0x41200000, { 0x40240000, 0 } }, { 0x3EAAAAAB, { 0x3FD55555, 0x60000000 } } };
#define NIN 12
static const struct { char *name; LONG off; } basic[] = { { "add", -66 }, { "sub", -72 }, { "mul", -78 }, { "div", -84 }, { 0 } },
    trans[] = { { "atan", -30 }, { "sin", -36 }, { "cos", -42 }, { "tan", -48 }, { "sinh", -60 }, { "cosh", -66 }, { "tanh", -72 },
                { "exp", -78 }, { "log", -84 }, { "pow", -90 }, { "sqrt", -96 }, { "asin", -114 }, { "acos", -120 }, { "log10", -126 }, { 0 } };

static int math(int l)
{
    FindTask(0)->tc_TrapCode = (APTR)trapped;
    static const struct { char *lib; int dbl, tr; } L[] = { { "mathieeesingbas.library", 0, 0 }, { "mathieeedoubbas.library", 1, 0 },
        { "mathieeesingtrans.library", 0, 1 }, { "mathieeedoubtrans.library", 1, 1 } };
    int f, a, b;
    ULONG r[4];
    if (l >= 0 && l < 4) {
        struct Library *lib = OpenLibrary(L[l].lib, 0);
        printf("# %s %d.%d\n", L[l].lib, lib ? lib->lib_Version : 0, lib ? lib->lib_Revision : 0);
        fflush(stdout);
        if (!lib) return 5;
        for (f = 0; (L[l].tr ? trans : basic)[f].name; f++) {
            const char *n = (L[l].tr ? trans : basic)[f].name;
            int two = !L[l].tr || !strcmp(n, "pow");
            for (a = 0; a < NIN; a++)
                for (b = 0; b < (two ? NIN : 1); b++) {
                    /* pow: d0 to the power of the second one */
                    if (L[l].dbl) { r[0] = in[a].d.h; r[1] = in[a].d.l; r[2] = in[b].d.h; r[3] = in[b].d.l; }
                    else { r[0] = in[a].s; r[1] = in[b].s; r[2] = r[3] = 0; }
                    {
                        ULONG v = gate(lib, (L[l].tr ? trans : basic)[f].off, r);
                        if (v) {
                            UWORD *q = (UWORD *)trappc;
                            printf("! %c %s exception %d at $%08lx: %04x %04x %04x\n", "sd"[L[l].dbl], n, v, trappc, q[0], q[1], q[2]);
                            goto next;
                        }
                    }
                    if (L[l].dbl) printf("d %s %d %d %08lx%08lx\n", n, a, two ? b : -1, r[0], r[1]);
                    else printf("s %s %d %d %08lx\n", n, a, two ? b : -1, r[0]);
                }
next:       fflush(stdout);
        }
        CloseLibrary(lib);
    }
    printf("# end\n");
    printf("# AttnFlags $%04x\n", SysBase->AttnFlags);
    return 0;
}

/* ---- which FPU instructions does this CPU (or a library behind it) have? */
extern ULONG tryop(UWORD *code);
__asm(".text\n .globl _tryop\n_tryop: movem.l d2-d7/a2-a6,-(sp)\n move.l 48(sp),a0\n lea _resume(pc),a1\n move.l a1,_where\n move.l sp,_oldsp\n"
      " .long 0xF23C4480,0x3F000000\n .long 0xF23C4400,0x3E800000\n"        /* fmove.s #0.5,fp1; #0.25,fp0 */
      " moveq #0,d0\n jsr (a0)\n .word 0xF280,0\n bra 1f\n"                 /* fnop: anything pending comes now */
      "_resume: move.l _oldsp,sp\n move.l _vector,d0\n"
      "1: movem.l (sp)+,d2-d7/a2-a6\n rts\n"
      " .globl _trapped\n_trapped: move.l (sp)+,_vector\n move.l 2(sp),_trappc\n move.l _where,2(sp)\n move.l a0,-(sp)\n move.l 4.w,a0\n move.b 297(a0),-(sp)\n and.b #0x70,(sp)+\n beq 1f\n clr.l -(sp)\n .word 0xF35F\n1: move.l (sp)+,a0\n rte\n"   /* frestore of an empty frame */
      " .data\n_where: .long 0\n_oldsp: .long 0\n_vector: .long 0\n .globl _vector,_trappc\n_trappc: .long 0\n .text\n");

static const struct { UBYTE op; char *name; } O[] = {
    { 0x00, "fmove" }, { 0x01, "fint" }, { 0x02, "fsinh" }, { 0x03, "fintrz" }, { 0x04, "fsqrt" }, { 0x06, "flognp1" }, { 0x08, "fetoxm1" },
    { 0x09, "ftanh" }, { 0x0A, "fatan" }, { 0x0C, "fasin" }, { 0x0D, "fatanh" }, { 0x0E, "fsin" }, { 0x0F, "ftan" }, { 0x10, "fetox" },
    { 0x11, "ftwotox" }, { 0x12, "ftentox" }, { 0x14, "flogn" }, { 0x15, "flog10" }, { 0x16, "flog2" }, { 0x18, "fabs" }, { 0x19, "fcosh" },
    { 0x1A, "fneg" }, { 0x1C, "facos" }, { 0x1D, "fcos" }, { 0x1E, "fgetexp" }, { 0x1F, "fgetman" }, { 0x20, "fdiv" }, { 0x21, "fmod" },
    { 0x22, "fadd" }, { 0x23, "fmul" }, { 0x24, "fsgldiv" }, { 0x25, "frem" }, { 0x26, "fscale" }, { 0x27, "fsglmul" }, { 0x28, "fsub" },
    { 0x32, "fsincos" }, { 0x38, "fcmp" }, { 0x3A, "ftst" }, { 0x40, "fsmove" }, { 0x63, "fsmul" } };

static int ops(void)
{
    static UWORD code[8];
    struct Task *t = FindTask(0);
    APTR old = t->tc_TrapCode;
    static ULONG got[sizeof O / sizeof O[0] + 1];
    int k, n = sizeof O / sizeof O[0], miss = 0;
    if (!(SysBase->AttnFlags & (AFF_68881 | AFF_68882 | AFF_FPU40))) { printf("fputest ops: no FPU\n"); return 0; }
    t->tc_TrapCode = (APTR)trapped;
    for (k = 0; k <= n; k++) {
        code[0] = 0xF200;
        code[1] = k < n ? 0x0400 | O[k].op : 0x5C00;    /* fp1 -> fp0; the last: fmovecr pi */
        code[2] = 0x4E75;
        CacheClearU();
        got[k] = tryop(code);
    }
    t->tc_TrapCode = old;
    printf("fputest ops: missing:");
    for (k = 0; k <= n; k++) if (got[k]) { miss++; printf(" %s", k < n ? O[k].name : "fmovecr"); }
    printf(miss ? " (%d of %d)\n" : " none (%d of %d)\n", miss, n + 1);
    return 0;
}

/* every call of mathieeesingbas on special and random numbers: the output of two libraries can be compared */
static int sing(int n, int nomul)
{
    static const ULONG sp[] = { 0, 0x80000000, 1, 0x80000001, 0x7FFFFF, 0x800000, 0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000, 0x3F800000,
        0xBF800000, 0x3F7FFFFF, 0x4B000000, 0x4B7FFFFF, 0x4F000000, 0xCF000000, 0x4EFFFFFF, 0x7FFFFFFF, 0x3F000000, 0xBF000000, 0x3FC00000, 0x40200000 };
    static const struct { char *name; LONG off; UBYTE two; } f[] = { { "fix", -30, 0 }, { "flt", -36, 0 }, { "cmp", -42, 1 }, { "tst", -48, 0 },
        { "abs", -54, 0 }, { "neg", -60, 0 }, { "add", -66, 1 }, { "sub", -72, 1 }, { "mul", -78, 1 }, { "div", -84, 1 }, { "floor", -90, 0 }, { "ceil", -96, 0 } };
    struct Library *lib = OpenLibrary("mathieeesingbas.library", 0);
    ULONG x = 4711, r[4], a, b;
    int k, j, ns = sizeof sp / 4;
    if (!lib) return 20;
    FindTask(0)->tc_TrapCode = (APTR)trapped;
    printf("# version %d.%d\n", lib->lib_Version, lib->lib_Revision);
    for (k = 0; k < ns * ns + n; k++) {
        x = x * 1103515245 + 12345; a = x; x = x * 1103515245 + 12345; b = x;
        a ^= a >> 13; b ^= b >> 13;
        if (k < ns * ns) { a = sp[k / ns]; b = sp[k % ns]; }
        else if (k & 1) b = (b & 0x807FFFFF) | (((a & 0x7F000000) >> 1) + ((b & 3) << 23)) ;
        for (j = 0; j < 12; j++) {
            ULONG v;
            if (nomul && (j == 8 || j == 9)) continue;
            if (!f[j].two && k < ns * ns && k % ns) continue;
            r[0] = a; r[1] = b; r[2] = r[3] = 0;
            v = gate(lib, f[j].off, r);
            if (v) printf("%s %08lx %08lx crash\n", f[j].name, a, f[j].two ? b : 0);
            else printf("%s %08lx %08lx %08lx\n", f[j].name, a, f[j].two ? b : 0, r[0]);
        }
    }
    CloseLibrary(lib);
    printf("# end\n");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "switch")) return sw();
    if (argc > 1 && !strcmp(argv[1], "math")) return math(argc > 2 ? argv[2][0] - '0' : 0);
    if (argc > 1 && !strcmp(argv[1], "ops")) return ops();
    if (argc > 1 && !strcmp(argv[1], "sing")) return sing(400, argc > 2);     /* any word more: without mul and div */
    return 20;
}
