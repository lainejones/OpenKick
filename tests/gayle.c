/* SPDX-License-Identifier: MPL-2.0 */
/* gayle - what answers as Gayle: the ID by hand, ReadGayle(), the card slot's registers, and which bits of the configuration register keep what is written (put back at once) */
#include <exec/execbase.h>
#include <proto/exec.h>
#include <stdio.h>
#define B(a) (*(volatile UBYTE *)(a))
static UBYTE id(void) { UBYTE r = 0, i; B(0xDE1000) = 0; for (i = 8; i; i--) r = (r << 1) | (B(0xDE1000) >> 7); return r; }
int main(void)
{
    UBYTE a, b, s, c, e, cfg, k[4]; int i; ULONG r;
    Disable(); a = id(); b = id(); s = B(0xDA8000); c = B(0xDA9000); e = B(0xDAA000); cfg = B(0xDAB000);
    for (i = 0; i < 4; i++) { B(0xDAB000) = i * 5; B(0xDFF180) = i & 1 ? 0xff : 0; k[i] = B(0xDAB000); }	/* the write between the two: nothing left floating on the bus */
    B(0xDAB000) = cfg & 15; Enable();
    { register ULONG d __asm("d0"); register struct ExecBase *a6 __asm("a6") = SysBase; __asm volatile("jsr -816(%%a6)" : "=d"(d) : "a"(a6) : "d1", "a0", "a1", "cc", "memory"); r = d; }
    printf("id %02x %02x ReadGayle %02lx; status %02x change %02x enable %02x config %02x; written 0 5 a f, read %02x %02x %02x %02x\n", a, b, (long)r, s, c, e, cfg, k[0], k[1], k[2], k[3]);
    return 0;
}
