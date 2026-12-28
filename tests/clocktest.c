/* SPDX-License-Identifier: MPL-2.0 */
/* clocktest: the clock code of battclock.resource as a program, on any Kickstart, also on machines without OpenKick. Nothing: find the chip, read it, compare with the
 * ROM's resource. "set": also set a few times, read them back both ways, and put the time back (a second or two late). */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include "../src/res/clockchip.h"
static ULONG rom(APTR b) { register ULONG d0 __asm("d0"); register APTR a6 __asm("a6") = b; __asm volatile("jsr a6@(-12:W)" : "=r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return d0; }
int main(int c, char **v)
{
    static const ULONG when[] = { 0, 59, 86399, 5097599, 5097600, 68169600, 68255999, 694223999, 694224000, 699408000, 1545643624, 1545696000, 2147483647, 0x80000000, 3155759999UL };
    APTR b = OpenResource("battclock.resource"); int chip, i, wrong = 0; ULONG t, x, y, s; struct DateStamp d;
    Disable(); chip = c_find(); Enable();
    printf("chip: %s, the ROM has %s\n", chip == OKI ? "MSM6242" : chip == RICOH ? "RP5C01" : "none", b ? "battclock.resource" : "no battclock.resource");
    if (!chip) return 0;
    x = c_read(chip); y = b ? rom(b) : 0; DateStamp(&d); s = d.ds_Days * 86400 + d.ds_Minute * 60 + d.ds_Tick / 50;
    printf("ours %lu, ROM's %lu, DOS %lu\n", x, y, s);
    if (c < 2) return x == y || x + 1 == y ? 0 : 5;
    t = c_read(chip);
    for (i = 0; i < sizeof(when) / 4; i++) {
        c_write(chip, when[i]); x = c_read(chip); y = b ? rom(b) : x; if (x != when[i] || y != x) wrong++;
        printf("set %lu: ours %lu, ROM's %lu%s\n", when[i], x, y, x != when[i] ? "  <- ours" : y != x ? "  <- ROM's" : "");
    }
    c_write(chip, 5097598); Delay(110); x = c_read(chip); printf("two seconds on: %lu %s\n", x, x >= 5097599 && x <= 5097601 ? "runs" : "<- DOES NOT RUN"); 
    c_write(chip, t + 3); x = c_read(chip); y = b ? rom(b) : x; printf("put back: ours %lu, ROM's %lu\n%d not the same\n", x, y, wrong);
    return 0;
}
