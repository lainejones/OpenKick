/* SPDX-License-Identifier: MPL-2.0 */
/* chipstate [seconds] - chip RAM (the free part) written and read back, and the beam: lines a frame, frames a second. After a restart that
 * went wrong on the A2000. */
#include <stdio.h>
#include <stdlib.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
struct GfxBase *GfxBase;
#define V (*(volatile ULONG *)0xDFF004)
static ULONG line(void) { return (V >> 8) & 0x7FF; }
static LONG now(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
int main(int c, char **v)
{
    LONG secs = c > 1 ? atoi(v[1]) : 8, end; ULONG n = AvailMem(MEMF_CHIP | MEMF_LARGEST) & ~7UL, i, k, s, bad = 0, pass = 0, l, max = 0, fr = 0, min = 9999, top = 0, last;
    ULONG *m; LONG t;
    if (n > 0x40000) n -= 0x20000;
    m = AllocMem(n, MEMF_CHIP);
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 0);
    printf("VPOSR %04x, DENISEID %04x, ChipRevBits %02x, DisplayFlags %04x, VBlankFrequency %d, PowerSupply %d\n", *(volatile UWORD *)0xDFF004, *(volatile UWORD *)0xDFF07C,
           GfxBase->ChipRevBits0, GfxBase->DisplayFlags, SysBase->VBlankFrequency, SysBase->PowerSupplyFrequency);
    t = now(); while (now() == t) ; t = now(); last = line();
    while (now() < t + 100) { l = line(); if (l < last) { fr++; if (last < min) min = last; if (last > top) top = last; } last = l; if (l > max) max = l; }
    printf("2 seconds: %lu frames, last line %lu to %lu\n", fr, min, top);
    if (!m) return 20;
    end = now() + secs * 50;
    while (now() < end) {
        s = 0x9E3779B9 * (pass + 1);
        for (i = 0, k = s; i < n / 4; i++, k = k * 1664525 + 1013904223) m[i] = k;
        CacheClearU();
        for (i = 0, k = s; i < n / 4; i++, k = k * 1664525 + 1013904223) if (m[i] != k) { if (bad++ < 6) printf("$%lx: %08lx, not %08lx, again %08lx\n", (ULONG)(m + i), m[i], k, m[i]); }
        pass++;
    }
    printf("chip RAM $%lx, %lu KB, %lu passes: %lu wrong\n", (ULONG)m, n >> 10, pass, bad);
    FreeMem(m, n); CloseLibrary((struct Library *)GfxBase);
    return bad ? 10 : 0;
}
