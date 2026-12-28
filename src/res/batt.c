/* SPDX-License-Identifier: MPL-2.0 */
/* battclock.resource, or with MEM battmem.resource, for OpenKick.
 * Written from the NDK headers, the autodocs, the chips' data sheets and tests against the original (docs/resources.md). */
#include <exec/exec.h>
#include <exec/execbase.h>
#define __NOLIBBASE__
#include <proto/exec.h>

#define REG(r) __asm(#r)
#define SysBase (*(struct ExecBase **)4)
#ifdef MEM
#define NOTIME
#endif
#include "clockchip.h"

struct Batt {
    struct Library lib;
    UWORD chip;
    struct SignalSemaphore sem;
};
__asm("BATTSIZE = 82\n");
const char size_check[sizeof(struct Batt) == 82 ? 1 : -1] __attribute__((unused, section(".text")));
extern const char b_name[], b_id[];

static struct Batt *make(struct Batt *b, int chip)
{
    if (!chip) return 0;
    b->lib.lib_Node.ln_Type = NT_RESOURCE; b->lib.lib_Node.ln_Name = (char *)b_name; b->lib.lib_Flags = LIBF_CHANGED | LIBF_SUMUSED;
    b->lib.lib_Version = 40; b->lib.lib_Revision = 100; b->lib.lib_IdString = (APTR)b_id;
    b->chip = chip; InitSemaphore(&b->sem);
    return b;
}
#ifndef MEM
struct Batt *c_init(register struct Batt *b REG(d0))
{
    int chip;
    Disable(); chip = c_find(); Enable();
    return make(b, chip);
}
ULONG c_ReadBattClock(register struct Batt *b REG(a6)) { return c_read(b->chip); }
void c_WriteBattClock(register ULONG secs REG(d0), register struct Batt *b REG(a6)) { c_write(b->chip, secs); }
void c_ResetBattClock(register struct Batt *b REG(a6)) { c_write(b->chip, 0); }

#else
/* a clock without memory gets the resource, too: everything reads as 0 */
struct Batt *m_init(register struct Batt *b REG(d0))
{
    int chip;
    if (!OpenResource("battclock.resource")) return 0;
    Disable(); chip = R(MODE) & RUN && says(MODE, RUN, RUN) && ricoh() ? RICOH : OKI; Enable();
    return make(b, chip);
}
void m_ObtainBattSemaphore(register struct Batt *b REG(a6)) { ObtainSemaphore(&b->sem); }
void m_ReleaseBattSemaphore(register struct Batt *b REG(a6)) { ReleaseSemaphore(&b->sem); }

/* 12 bytes of memory and a check byte; the high digit of every byte is in the first bank. The check is a CRC with $57, four bits at a time.
 * The 7f in the table should be ef for that; but the original has it so, and every Kickstart since clears the memory when the check is not the same. */
static UBYTE check(const UBYTE *m)
{
    static const UBYTE t[16] = { 0x00, 0x57, 0xae, 0xf9, 0x0b, 0x5c, 0xa5, 0xf2, 0x16, 0x41, 0xb8, 0x7f, 0x1d, 0x4a, 0xb3, 0xe4 };
    UBYTE c = 0xff; int i, k;
    for (i = 0; i < 12; i++) for (c ^= m[i], k = 0; k < 2; k++) c = (UBYTE)(c << 4) ^ t[c >> 4];
    return c;
}
static void put(UBYTE *m)
{
    UBYTE d[26]; int i;
    m[12] = check(m);
    for (i = 0; i < 13; i++) { d[i] = m[i] >> 4; d[i + 13] = m[i] & 15; }
    c_memory(d, 1);
}
static void get(struct Batt *b, UBYTE *m)
{
    UBYTE d[26]; int i;
    for (i = 0; i < 26; i++) d[i] = 0;
    if (b->chip == RICOH) c_memory(d, 0);
    for (i = 0; i < 13; i++) m[i] = d[i] << 4 | d[i + 13];
    if (b->chip == RICOH && m[12] != check(m)) { for (i = 0; i < 12; i++) m[i] = 0; put(m); }    /* the battery was empty */
}
#define BIT(a, n) ((a)[(n) >> 3] >> (7 - ((n) & 7)) & 1)
/* bits from the left; what is left over for the last byte of the buffer stands at its right. Behind the end there are zeros */
static ULONG copy(struct Batt *b, UBYTE *buf, ULONG off, ULONG len, int write)
{
    UBYTE m[13]; ULONG i, n, o; int v, s;
    get(b, m);
    for (i = 0; i < len; i++) {
        n = off + i; o = i >> 3; s = 7 - (i & 7); if (o == len >> 3) s -= 8 - (len & 7);
        if (write) {
            if (n >= 96) break;
            v = 0x80 >> (n & 7); if (buf[o] >> s & 1) m[n >> 3] |= v; else m[n >> 3] &= ~v;
        } else {
            if (!(i & 7)) buf[o] = 0;
            if (n < 96 && BIT(m, n)) buf[o] |= 1 << s;
        }
    }
    if (write && b->chip == RICOH) put(m);
    return 0;
}
ULONG m_ReadBattMem(register UBYTE *buf REG(a0), register ULONG off REG(d0), register ULONG len REG(d1), register struct Batt *b REG(a6)) { return copy(b, buf, off, len, 0); }
ULONG m_WriteBattMem(register UBYTE *buf REG(a0), register ULONG off REG(d0), register ULONG len REG(d1), register struct Batt *b REG(a6)) { return copy(b, buf, off, len, 1); }
#endif
