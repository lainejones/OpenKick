/* SPDX-License-Identifier: MPL-2.0 */
/* modespy COMMAND...: runs the commands (monitor files) and shows the calls of graphics.library they make from outside the ROM, with what their pointers point to */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dostags.h>
#include <graphics/gfxbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#define MAX 600
typedef struct { UWORD off; ULONG r[15], ret, res; UBYTE m[3][160]; } Entry;
static Entry *e; static int n; static ULONG old[180]; static struct Task *busy[40]; static int idx[40], depth;
static BOOL readable(ULONG p) { return p >= 0x1000 && !(p & 1) && (TypeOfMem((APTR)p) || p >= 0xf80000 && p < 0x1000000); }
void enter(LONG off, ULONG *r)
{
    int k; Entry *x; Forbid(); if (r[15] >= 0xf80000 && r[15] < 0x1000000 || n >= MAX || depth >= 40) { if (depth < 40) busy[depth] = FindTask(0), idx[depth++] = -1; Permit(); return; }
    x = e + n; x->off = off; CopyMem(r, x->r, 64); for (k = 0; k < 3; k++) { ULONG p = r[8 + k]; if (readable(p)) CopyMem((APTR)p, x->m[k], 160); else memset(x->m[k], 0xee, 160); }
    busy[depth] = FindTask(0); idx[depth++] = n++; Permit();
}
void leave(LONG off, ULONG res) { int k; Forbid(); for (k = depth - 1; k >= 0; k--) if (busy[k] == FindTask(0)) { if (idx[k] >= 0) e[idx[k]].res = res; for (; k < depth - 1; k++) busy[k] = busy[k + 1], idx[k] = idx[k + 1]; depth--; break; } Permit(); }
static struct { ULONG a, b, c, d; } dummy;
static UWORD *stub(LONG off, ULONG orig)
{
    UWORD *s = AllocMem(80, MEMF_PUBLIC), *p = s; if (!s) return 0;
    *p++ = 0x48e7; *p++ = 0xfffe; *p++ = 0x4857; *p++ = 0x2f3c; *(ULONG *)p = off; p += 2; *p++ = 0x4eb9; *(APTR *)p = enter; p += 2; *p++ = 0x508f; *p++ = 0x4cdf; *p++ = 0x7fff;
    *p++ = 0x4eb9; *(ULONG *)p = orig; p += 2; *p++ = 0x48e7; *p++ = 0xc0c0; *p++ = 0x2f00; *p++ = 0x2f3c; *(ULONG *)p = off; p += 2; *p++ = 0x4eb9; *(APTR *)p = leave; p += 2; *p++ = 0x508f; *p++ = 0x4cdf; *p++ = 0x0303; *p++ = 0x4e75; return s;
}
int main(int argc, char **argv)
{
    struct Library *g = OpenLibrary("graphics.library", 39); int i, k, j; e = AllocVec(sizeof(Entry) * MAX, MEMF_CLEAR); if (!g || !e) return 20;
    Forbid(); for (i = 0x1e; i <= 0x420; i += 6) if (i != 0x1c8 && i != 0x1ce) { UBYTE *v = (UBYTE *)g - i; if (*(UWORD *)v != 0x4ef9) continue; old[i / 6] = *(ULONG *)(v + 2); { UWORD *s = stub(i, old[i / 6]); if (s) SetFunction(g, -i, (APTR)s); else old[i / 6] = 0; } } CacheClearU(); Permit();
    for (i = 1; i < argc; i++) printf("%s: %ld\n", argv[i], SystemTagList(argv[i], NULL)); Delay(20);
    Forbid(); for (i = 0x1e; i <= 0x420; i += 6) if (old[i / 6]) SetFunction(g, -i, (APTR)old[i / 6]); Permit();
    for (i = 0; i < n; i++) { Entry *x = e + i; printf("%03x d0-3 %08lx %08lx %08lx %08lx a0-2 %08lx %08lx %08lx = %08lx\n", x->off, x->r[0], x->r[1], x->r[2], x->r[3], x->r[8], x->r[9], x->r[10], x->res); for (k = 0; k < 3; k++) if (*(ULONG *)x->m[k] != 0xeeeeeeee) { printf("   a%d:", k); for (j = 0; j < 160; j += 4) printf(" %08lx", *(ULONG *)(x->m[k] + j)); printf("\n"); } }
    printf("%d calls\n\nended\n", n); return 0;
}
