/* SPDX-License-Identifier: MPL-2.0 */
/* bcpltrace [-q] COMMAND [ARGS...]: runs an old command written in BCPL and writes down every function of the kernel's global vector that it calls, with the first four
 * arguments and the result. Works from outside: a copy of the global vector whose entries note the call and go on to the real one. The log is printed at the end. */
#include <dos/dosextens.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define LOW 40
#define HIGH 151
#define MAX 1500
struct rec { WORD num, depth; ULONG a[10], res, frame; char s[4][34]; char rs[34]; };
struct rec *rec; LONG nrec; ULONG side[200][3]; LONG nside; ULONG real[LOW + HIGH], gv[LOW + HIGH]; ULONG start[4];
extern void stubs(void), hook(void), hookret(void), entry(void); ULONG retto; void *code;
__asm__("	.text\n	.globl _stubs,_hook,_hookret,_entry\n"
"_stubs:\n	.rept 191\n	bsr.w _hook\n	.endr\n"
"_hook:	movem.l d0-d7/a0-a6,-(sp)\n	move.l 60(sp),d0\n	sub.l #_stubs+4,d0\n	lsr.l #2,d0\n	move.l a1,-(sp)\n	move.l d0,-(sp)\n	jsr _called\n	addq.l #8,sp\n	move.l d0,60(sp)\n	movem.l (sp)+,d0-d7/a0-a6\n	move.l (sp)+,a4\n	move.l -8(a1),a3\n	move.l a4,-4(a1)\n	jmp (a4)\n"
"_hookret:	movem.l d0-d7/a0-a6,-(sp)\n	move.l a2,-(sp)\n	move.l a1,-(sp)\n	move.l d1,-(sp)\n	jsr _returned\n	lea 12(sp),sp\n	move.l d0,_retto\n	movem.l (sp)+,d0-d7/a0-a6\n	move.l _retto,a3\n	jmp (a3)\n"
"_entry:	move.l a1,_start\n	move.l sp,_start+4\n	move.l d0,_start+8\n	move.l a0,_start+12\n	move.l _code,a4\n	jmp (a4)\n");
static void text(char *o, ULONG v)
{
	UBYTE *p = (UBYTE *)(v << 2); int i, n; o[0] = 0;
	if (v < 0x100 || v > 0x3000000 || !TypeOfMem(p) && (ULONG)p < 0xf80000) return;
	n = *p; if (!n || n > 80) return; for (i = 0; i < n; i++) if ((p[i + 1] < 32 && p[i + 1] != 10) || p[i + 1] > 126) return;
	if (n > 33) n = 33; memcpy(o, p + 1, n); o[n] = 0; for (i = 0; i < n; i++) if (o[i] == 10) o[i] = '~';
}
ULONG called(LONG i, ULONG *f)
{
	struct rec *r; int k;
	if (nrec < MAX && nside < 200) {
		r = &rec[nrec]; r->num = i - LOW; r->depth = nside; for (k = 0; k < 10; k++) r->a[k] = f[k]; r->frame = f[-3]; r->res = 0xdeadbeef;
		for (k = 0; k < 4; k++) text(r->s[k], f[k]);
		side[nside][0] = f[-3]; side[nside][1] = f[-2]; side[nside][2] = nrec; nside++; nrec++; f[-2] = (ULONG)hookret;
	}
	return real[i];
}
ULONG returned(ULONG d1, ULONG a1, ULONG *a2)
{
	int i;
	if (a2 != &gv[LOW]) for (i = 0; i < LOW + HIGH - 1; i++) { ULONG v = a2[i - LOW]; if (i - LOW > -34 && v >= 0xf80000 && v < 0x1000000) { real[i] = v; a2[i - LOW] = (ULONG)stubs + 4 * i; } }	/* the program makes a vector of its own */
	while (nside) { nside--; if (side[nside][0] == a1) { struct rec *r = &rec[side[nside][2]]; r->res = d1; text(r->rs, d1); return side[nside][1]; } }
	Alert(0x12345678); return 0;
}
int main(int argc, char **argv)
{
	BPTR seg, old; static char line[300]; int i, quiet = 0, plain = 0; LONG rc, e; ULONG *g; struct Process *me = (struct Process *)FindTask(0); ULONG oa2, ogv, opg;
	if (argc > 1 && !strcmp(argv[1], "-q")) quiet = 1, argc--, argv++;
	if (argc > 1 && !strcmp(argv[1], "-p")) plain = 1, argc--, argv++;
	if (argc < 2 || !(seg = LoadSeg(argv[1]))) { printf("cannot load\n"); return 20; }
	for (i = 2; i < argc; i++) { int q = strchr(argv[i], ' ') != 0; if (i > 2) strcat(line, " "); if (q) strcat(line, "\""); strcat(line, argv[i]); if (q) strcat(line, "\""); }
	strcat(line, "\n"); rec = calloc(MAX, sizeof(*rec)); g = (ULONG *)DOSBase->dl_GV;
	printf("dl_A2 %s dl_GV, pr_GlobVec %s; ", DOSBase->dl_A2 == (LONG)g ? "=" : "is not", me->pr_GlobVec == (APTR)g ? "=" : "is not"); printf("size %d\n", (int)g[0]);
	for (i = 0; i < LOW + HIGH; i++) { real[i] = gv[i] = g[i - LOW]; if ((gv[i] >= 0xf80000 && gv[i] < 0x1000000)) gv[i] = (ULONG)stubs + 4 * i; else if (gv[i] && !quiet) printf("data %d: %x\n", i - LOW, (unsigned)gv[i]); }
	((ULONG *)0x100)[0] = (ULONG)rec; ((ULONG *)0x100)[1] = (ULONG)&nrec; ((ULONG *)0x100)[2] = (ULONG)real;
	fflush(stdout); code = (char *)BADDR(seg) + 4; { static ULONG fake[4]; }
	{ ULONG *s = AllocMem(24, MEMF_PUBLIC | MEMF_CLEAR); s[0] = 24; s[1] = seg; *(UWORD *)&s[2] = 0x4ef9; *(ULONG *)((char *)s + 10) = (ULONG)entry; CacheClearU();
		if (plain) memcpy(gv, real, sizeof gv); oa2 = DOSBase->dl_A2; ogv = DOSBase->dl_GV; opg = (ULONG)me->pr_GlobVec; DOSBase->dl_A2 = DOSBase->dl_GV = (LONG)&gv[LOW]; me->pr_GlobVec = &gv[LOW];
		rc = RunCommand(MKBADDR(&s[1]), 8000, line, strlen(line)); e = IoErr(); DOSBase->dl_A2 = oa2; DOSBase->dl_GV = ogv; me->pr_GlobVec = (APTR)opg; }
	Flush(Output()); printf("\nresult %d, IoErr %d; a1 is %d below sp\n", (int)rc, (int)e, (int)(start[1] - start[0]));
	for (i = 0; i < nrec; i++) { struct rec *r = &rec[i]; int k; printf("%*s%d(", r->depth, "", r->num);
		for (k = 0; k < 4; k++) { if (r->s[k][0]) printf("%s'%s'", k ? "," : "", r->s[k]); else printf("%s%x", k ? "," : "", (unsigned)r->a[k]); } if (r->num == 48 || r->num == 114 || r->num == 6 || r->num == 33 || r->num == 127 || r->num == 103) printf(" ; %x %x %x %x %x %x", (unsigned)r->a[4], (unsigned)r->a[5], (unsigned)r->a[6], (unsigned)r->a[7], (unsigned)r->a[8], (unsigned)r->a[9]); printf(") = %x %s\n", (unsigned)r->res, r->rs); }
	return 0;
}
