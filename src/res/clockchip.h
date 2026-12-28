/* SPDX-License-Identifier: MPL-2.0 */
/* The two clock chips of the Amigas at $DC0000, a digit (4 bits) every 4 bytes: Oki MSM6242B (A500+, A2000, clock cards) and Ricoh RP5C01 (A3000, A4000), which has
 * 26 digits of battery memory as well. From the makers' data sheets. Used by battclock.resource and tests/clocktest.c, which is why it is a header. */
#define R(n) (((volatile UBYTE *)0xdc0003)[(n) * 4])
#define MODE 13                         /* Ricoh: bits 0-1 bank (0 time, 1 alarm and 12/24 hours, 2 and 3 memory), 2 alarm, 3 the clock runs. Oki: 0 hold, 1 busy, 3 round to a minute */
#define RUN 8
enum { NOCHIP, OKI, RICOH };

/* what comes back must be the chip's answer, not what is left on the lines */
static int says(int reg, int value, int mask)
{
    (void)*(volatile UWORD *)0xdff006; (void)*(volatile UBYTE *)0xbfe001; (void)*(volatile UWORD *)0xf80002;
    return (R(reg) & mask) == value;
}
static int is(int reg, int value, int mask) { R(reg) = value; return says(reg, value, mask); }
static int ricoh(void) { return is(MODE, RUN | 2, 15) && is(MODE, RUN | 1, 15) && is(MODE, RUN | 2, 15) && is(MODE, RUN | 1, 15); }
#ifndef NOTIME
/* call with interrupts off. RUN written to an Oki would round the time to a minute: it is written only to a chip that says RUN already, or is no Oki */
static int c_find(void)
{
    if (R(MODE) & RUN && says(MODE, RUN, RUN) && ricoh()) return RICOH;
    if (is(15, 4, 15) && is(MODE, 1, 1) && is(MODE, 0, 1) && is(MODE, 1, 1) && is(MODE, 0, 1) && says(15, 4, 15)) return OKI;     /* 24 hours */
    return ricoh() ? RICOH : NOCHIP;
}
#endif

#ifndef NOTIME
static ULONG MUL(UWORD a, UWORD b) { ULONG v = a; __asm("mulu.w %1,%0" : "+d"(v) : "d"(b) : "cc"); return v; }
/* 32 by 16 bits, for a result of 16: *a is divided, the rest comes back */
static ULONG c_div(ULONG *a, UWORD by) { ULONG v = *a; __asm("divu.w %1,%0" : "+d"(v) : "d"(by) : "cc"); *a = (UWORD)v; return v >> 16; }

static const UBYTE c_days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
/* seconds since 1978, 0 when the chip has no time */
static ULONG c_read(int chip)
{
    UBYTE a[2][13]; int i, k, same, y, m, d, h, pm; ULONG n; const UBYTE *t;
    Disable();
    if (chip == RICOH) R(MODE) = RUN | 1;
    h = chip == RICOH ? R(10) & 1 : R(15) & 4;          /* 24 hours? */
    if (chip == RICOH) R(MODE) = RUN;
    for (k = 0, same = 0; k < 20 && !same; k++) {       /* twice the same: no digit changed meanwhile */
        for (i = 0; i < 13; i++) a[k & 1][i] = R(i) & 15;
        if (k) for (i = 0, same = 1; i < 13; i++) if (a[0][i] != a[1][i]) same = 0;
    }
    if (chip == RICOH) R(MODE) = RUN | 1;
    Enable();
    t = a[0];
    if (!same) return 0;
    k = chip == RICOH ? 7 : 6;                          /* the Ricoh has the day of the week first */
    pm = t[5] & (chip == RICOH ? 2 : 4); i = MUL(t[5] & (h ? 3 : 1), 10) + t[4];
    if (!h) { if (i == 12) i = 0; if (pm) i += 12; }
    h = i; d = MUL(t[k + 1] & 3, 10) + t[k]; m = MUL(t[k + 3] & 1, 10) + t[k + 2]; y = MUL(t[k + 5], 10) + t[k + 4];
    if (h > 23 || (t[3] & 7) > 5 || (t[1] & 7) > 5 || t[0] > 9 || t[2] > 9 || t[k] > 9 || t[k + 2] > 9 || t[k + 4] > 9 || y > 99 || m < 1 || m > 12 || d < 1) return 0;
    if (y < 78) y += 100;
    if (d > c_days[m - 1] + (m == 2 && !(y & 3))) return 0;
    n = MUL(y - 78, 365) + ((y - 77) >> 2) + d - 1;        /* 1980 is the first leap year, 2000 is one */
    for (i = 0; i < m - 1; i++) n += c_days[i] + (i == 1 && !(y & 3));
    return (MUL(n, 1350) << 6) + MUL(h, 3600) + MUL(MUL(t[3] & 7, 10) + t[2], 60) + MUL(t[1] & 7, 10) + t[0];
}
static void c_write(int chip, ULONG secs)
{
    ULONG v = secs >> 7; UWORD n, wd, x; UBYTE t[13]; int i, k, y; UWORD m;
    c_div(&v, 675); n = v; secs -= MUL(n, 1350) << 6; wd = n % 7;              /* the first of January 1978 was a Sunday */
    for (y = 78; n >= (x = y & 3 || y == 200 ? 365 : 366); y++) n -= x;         /* a year of the calendar, up to 2114 */
    for (m = 0; n >= (x = c_days[m] + (m == 1 && !(y & 3) && y != 200)); m++) n -= x;
    n++; m++;
    v = secs; secs = c_div(&v, 3600); t[5] = (UWORD)v / 10; t[4] = (UWORD)v % 10;
    v = secs; secs = c_div(&v, 60); t[3] = (UWORD)v / 10; t[2] = (UWORD)v % 10; t[1] = (UWORD)secs / 10; t[0] = (UWORD)secs % 10;
    k = chip == RICOH ? 7 : 6; t[chip == RICOH ? 6 : 12] = wd;
    t[k] = n % 10; t[k + 1] = n / 10; t[k + 2] = m % 10; t[k + 3] = m / 10; x = (UWORD)y % 100; t[k + 4] = x % 10; t[k + 5] = x / 10;
    Disable();
    if (chip == RICOH) { R(MODE) = 1; R(10) = 1; R(11) = y & 3; R(MODE) = 0; R(15) = 2; }       /* stopped, 24 hours, years since a leap year, the parts of a second */
    else {
        for (i = 0; i < 2000; i++) { R(MODE) = 1; if (!(R(MODE) & 2)) break; R(MODE) = 0; }     /* hold, but not in the middle of a second's change */
        R(15) = 4;
    }
    for (i = 0; i < 13; i++) R(i) = t[i];
    R(MODE) = chip == RICOH ? RUN | 1 : 0;
    Enable();
}
#endif
/* the battery memory: 13 digits in each of two banks */
static __attribute__((unused)) void c_memory(UBYTE *digit, int write)
{
    int b, i;
    Disable();
    for (b = 0; b < 2; b++) { R(MODE) = RUN | 2 | b; for (i = 0; i < 13; i++, digit++) if (write) R(i) = *digit; else *digit = R(i) & 15; }
    R(MODE) = RUN | 1;
    Enable();
}
