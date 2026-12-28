/* SPDX-License-Identifier: MPL-2.0 */
/* busrig.c - 68k CPU (Musashi, from amitools) with 4 GB of sparse memory for tests/busrig.py. Pages marked special go to a callback,
   A-line opcodes too: those are the calls into a pretended exec. */
#include <stdlib.h>
#include <string.h>
#include "m68k.h"

typedef unsigned int (*bus_t)(unsigned int addr, int size, int write, unsigned int val);
typedef void (*trap_t)(unsigned int op, unsigned int pc);

static unsigned char *page[65536];
static unsigned char special[65536];
static bus_t bus;
static trap_t trap;
static int stop;

static unsigned char *p(unsigned int a)
{
    unsigned int n = a >> 16;
    if (!page[n])
        page[n] = calloc(1, 65536);
    return page[n] + (a & 0xFFFF);
}
static unsigned int r(unsigned int a, int s)
{
    unsigned int v = 0;
    if (special[a >> 16])
        return bus(a, s, 0, 0);
    while (s--)
        v = v << 8 | *p(a++);
    return v;
}
static void w(unsigned int a, int s, unsigned int v)
{
    if (special[a >> 16]) {
        bus(a, s, 1, v);
        return;
    }
    while (s--)
        *p(a++) = v >> (8 * s);
}
unsigned int m68k_read_memory_8(unsigned int a) { return r(a, 1); }
unsigned int m68k_read_memory_16(unsigned int a) { return r(a, 2); }
unsigned int m68k_read_memory_32(unsigned int a) { return r(a, 4); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return special[a >> 16] ? 0 : r(a, 2); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return special[a >> 16] ? 0 : r(a, 4); }
void m68k_write_memory_8(unsigned int a, unsigned int v) { w(a, 1, v); }
void m68k_write_memory_16(unsigned int a, unsigned int v) { w(a, 2, v); }
void m68k_write_memory_32(unsigned int a, unsigned int v) { w(a, 4, v); }

static int aline(unsigned int op, unsigned int pc)
{
    if (op == 0xAFFF) {
        stop = 1;
        m68k_end_timeslice();
    } else
        trap(op, pc);
    return M68K_ALINE_RTS;
}

/* the last instructions' addresses: where did it run away? */
unsigned int rig_pc[256];
unsigned char rig_pcn;
static int tracing, gone;
static void hook(unsigned int pc)
{
    if (!special[pc >> 16] && !r(pc, 2))
        gone = 1;
    if (!gone)
        rig_pc[rig_pcn++] = pc;
}
void rig_hook(int on) { tracing = on; }

void rig_init(int cpu, bus_t b, trap_t t)
{
    bus = b;
    trap = t;
    m68k_init();
    m68k_set_cpu_type(cpu);
    m68k_set_instr_hook_callback(tracing ? (void *)hook : 0);
    m68k_set_aline_hook_callback(aline);
    w(0, 4, 0x2000);
    w(4, 4, 0x100);
    w(0x100, 2, 0x60FE);
    m68k_pulse_reset();
    m68k_execute(1000);
}
void rig_clear(void)
{
    int i;
    for (i = 0; i < 65536; i++) {
        free(page[i]);
        page[i] = 0;
        special[i] = 1;
    }
}
/* everything that is not RAM goes to the callback */
void rig_ram(unsigned int a, unsigned int pages, int on) { for (a >>= 16; pages--; a++) special[a & 0xFFFF] = !on; }
void rig_get(unsigned int a, unsigned char *d, int n) { while (n--) *d++ = *p(a++); }
void rig_put(unsigned int a, const unsigned char *d, int n) { while (n--) *p(a++) = *d++; }
int rig_mapped(unsigned int *out, int max)
{
    int i, n = 0;
    for (i = 0; i < 65536 && n < max; i++)
        if (page[i])
            out[n++] = i;
    return n;
}
/* registers d0-d7/a0-a7; gives back 0 if it ended by itself (A-line $AFFF) */
int rig_go(unsigned int *regs, unsigned int pc, int limit)
{
    int i;
    stop = gone = 0;
    for (i = 0; i < 16; i++)
        m68k_set_reg(M68K_REG_D0 + i, regs[i]);
    m68k_set_reg(M68K_REG_PC, pc);
    for (; limit > 0 && !stop; limit -= 10000)
        m68k_execute(10000);
    for (i = 0; i < 16; i++)
        regs[i] = m68k_get_reg(0, M68K_REG_D0 + i);
    return !stop;
}
