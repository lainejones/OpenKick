/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the beginning: what the chips are, the machine's own monitor, the display database, the list the copper starts with in every frame, the interrupts */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxnodes.h>
#include <graphics/copper.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <hardware/cia.h>
#include "graphics.h"
#include "view.h"
#define hw ((volatile struct Custom *)0xdff000)
/* ciab.resource: AddICRVector -6, RemICRVector -12, AbleICR -18 */
#define CIA(res, off, d, a) ({ register LONG _d0 __asm("d0") = (d); register APTR _a1 __asm("a1") = (a); register APTR _a6 __asm("a6") = (res); __asm volatile ("jsr %c4(%%a6)" : "+r" (_d0), "+r" (_a1) : "r" (_a6), "r" (_d0), "i" (off) : "d1", "a0", "cc", "memory"); _d0; })
#define LCMSIZE 1024
#define NTSCCHIP 0x10           /* in the high byte of vposr */
struct ExtendedNode *g_GfxNew(register ULONG type R(d0), register struct GfxBase *GfxBase R(a6));
LONG g_initmonitor(register struct MonitorSpec *m R(a0), register ULONG flags R(d0));
LONG g_VBeamPos(void); void g_frameint(void); void g_beamint(void); void g_blitint(void);
static void list(struct List *l) { l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_Tail = NULL; l->lh_TailPred = (struct Node *)&l->lh_Head; }
static struct SignalSemaphore *semaphore(void) { struct SignalSemaphore *s = AllocVec(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR); if (s) InitSemaphore(s); return s; }
static void server(struct Interrupt *i, void (*code)(void), const char *name, UWORD number, struct GfxBase *GfxBase, BYTE pri) { i->is_Node.ln_Type = NT_INTERRUPT; i->is_Node.ln_Pri = pri; i->is_Node.ln_Name = (char *)name; i->is_Data = GfxBase; i->is_Code = (void (*)())code; if (number) AddIntServer(number, i); }

/* PAL or NTSC as the chip was when the machine was switched on */
static struct MonitorSpec *own(struct GfxBase *GfxBase, BOOL pal)
{
    struct MonitorSpec *m = (struct MonitorSpec *)g_GfxNew(MONITOR_SPEC_TYPE, GfxBase); if (!m) return NULL;
    m->ms_Node.xln_Name = (char *)(pal ? "pal.monitor" : "ntsc.monitor"); g_initmonitor(m, pal ? REQUEST_PAL : REQUEST_NTSC); m->ms_OpenCount = 1;
    m->ms_LegalView.MinX = 93; m->ms_LegalView.MinY = pal ? 29 : 21; m->ms_LegalView.MaxX = pal ? 135 : 136; m->ms_LegalView.MaxY = pal ? 56 : 63; return m;
}
/* the beginning of every frame, before the view's list: no planes, all sprites, and from line 12 on the view */
static struct copinit *first(BOOL ecs)
{
    static const UWORD head[] = { 0x0e0, 0, 0x100, 0x0200, 0x106, 0x0c00, 0x180, 0, 0x1fe, 0, 0x1fe, 0, 0x1fe, 0, 0x1fc, 0, 0x08e, 0x0181, 0x090, 0x0281, 0x1e4, 0, 0x092, 0x0018, 0x094, 0x0020, 0x104, 0x0024 }; static const UWORD tail[] = { 0x0c01, 0xfffe, 0x0c01, 0xfffe, 0x08a, 0, 0x106, 0x0c00, 0xffff, 0xfffe, 0xffff, 0xfffe };
    struct copinit *c = NULL; UWORD *p, i; ULONG a, *k;
    for (k = (ULONG *)0x400; k < (ULONG *)0x2000 && sizeof(*c) <= 256; k += 2) if (k[0] == 0x4F4B4347 && k[1] == ~(ULONG)k) { c = (struct copinit *)k; for (i = 0; i < 64; i++) *k++ = 0; break; }      /* our exec has kept a low place for it, see x_init() */
    if (!c && !(c = AllocVec(sizeof(*c), MEMF_CHIP | MEMF_CLEAR))) return NULL; p = (UWORD *)c; for (i = 0; i < 28; i++) *p++ = ecs || i < 14 ? head[(ULONG)i] : i & 1 ? 0 : 0x1fe;       /* an old Denise would take this window as open from line 1 on */
    for (i = 0; i < 8; i++) { *p++ = 0x140 + 8 * i; *p++ = 0; } a = (ULONG)c->sprstop; for (i = 0; i < 8; i++) { *p++ = 0x120 + 4 * i; *p++ = a >> 16; *p++ = 0x122 + 4 * i; *p++ = a; } for (i = 0; i < 12; i++) *p++ = tail[(ULONG)i]; return c;
}
/* how much more the memory delivers in each fetch mode, as a shift: 1, 2, 2, 4 words at once. The monitor files work out from it how many planes a mode can have */
static const UBYTE shifts[] = { 0, 1, 1, 2 };
/* what the first and the last fetch of a line are rounded to, by fetch mode */
static const WORD masks[] = { -8, -16, -16, -32 }, stops[] = { 8, 8, 8, 8 };
/* an ECS or AGA chip says which it is. The first Agnus of the A1000 says nothing, and 0 is PAL: so its lines are looked at, 263 at most in an NTSC frame. Two ends of a frame, so one whole frame at least (40 ms) */
static BOOL ispal(void)
{
    UBYTE id = hw->vposr >> 8, ends = 0; LONG a, last = 0, n = 1000000; if (id & NTSCCHIP) return FALSE; if (id & 0x20) return TRUE;
    while (ends < 2 && --n) { a = g_VBeamPos(); if (a >= 270) return TRUE; if (a < last) ends++; last = a; } return FALSE;
}
/* GfxBase is empty apart from its library node. FALSE: no memory. `run` FALSE leaves chips and interrupts alone */
BOOL g_start(struct GfxBase *GfxBase, BOOL run)
{
    BOOL pal = ispal(); struct MonitorSpec *m;
    /* AGA's modes are off until SetPatch asks for them, as in 3.1: a game from a floppy finds the chips as an older one left them */
    UBYTE have = g_chips(); GfxBase->ChipRevBits0 = have & (UBYTE)~(GFXF_AA_ALICE | GFXF_AA_LISA); GfxBase->WantChips = 0xff; GfxBase->DisplayFlags = TODA_SAFE | (pal ? PAL | REALLY_PAL : NTSC); list(&GfxBase->TextFonts); list(&GfxBase->BlitWaitQ); list(&GfxBase->TOF_WaitQ); list(&GfxBase->MonitorList); GfxBase->BlitLock = GfxBase->BlitNest = -1; GfxBase->blttl = (struct bltnode *)&GfxBase->blthd; GfxBase->bsblttl = (struct bltnode *)&GfxBase->bsblthd;
    if (!(GfxBase->ActiViewCprSemaphore = semaphore()) || !(GfxBase->MonitorListSemaphore = semaphore()) || !(GfxBase->LastChanceMemory = semaphore()) || !(GfxBase->HashTableSemaphore = semaphore()) || !(GfxBase->hash_table = AllocVec(8 * 4, MEMF_PUBLIC | MEMF_CLEAR)) || !(GfxBase->SimpleSprites = AllocVec(8 * 4, MEMF_PUBLIC | MEMF_CLEAR)) || !(GfxBase->copinit = first(have & GFXF_HR_DENISE)) || !(m = own(GfxBase, pal))) return FALSE;
    AddTail(&GfxBase->MonitorList, (struct Node *)m); GfxBase->default_monitor = GfxBase->natural_monitor = m; if (!g_modes(GfxBase)) return FALSE;
    GfxBase->LOFlist = GfxBase->SHFlist = GfxBase->copinit->wait_forever; GfxBase->MaxDisplayRow = m->total_rows - 1; GfxBase->MaxDisplayColumn = m->DeniseMaxDisplayColumn; GfxBase->MinDisplayColumn = m->DeniseMinDisplayColumn; GfxBase->current_tot_rows = m->total_rows; GfxBase->current_tot_cclks = m->total_colorclocks; GfxBase->system_bplcon0 = 0x0200; GfxBase->TopLine = 0x0c00; if (have & GFXF_AA_LISA) { GfxBase->MemType = GfxBase->BoardMemType = 3; GfxBase->Bugs = 0x25; } GfxBase->bwshifts = (void *)shifts; GfxBase->StrtFetchMasks = GfxBase->StopFetchMasks = GfxBase->Overrun = (void *)masks; GfxBase->RealStops = (void *)stops;      /* these three as 3.1 has them on AGA; what the bits of Bugs mean is not known */
   
    GfxBase->NormalDisplayRows = pal ? 256 : 200; GfxBase->NormalDisplayColumns = 640; GfxBase->NormalDPMX = 1226; GfxBase->NormalDPMY = pal ? 1299 : 1095; GfxBase->MicrosPerLine = pal ? 16285 : 16270; GfxBase->SpriteWidth = GfxBase->DefaultSpriteWidth = 1; GfxBase->SoftSprites = 1; GfxBase->arraywidth = 2; GfxBase->ColorMask = have & GFXF_AA_LISA ? 0xff000000 : 0xf0000000;
    GfxBase->UtilBase = OpenLibrary("utility.library", 0); GfxBase->ExecBase = SysBase; SysBase->VBlankFrequency = pal ? 50 : 60; if (!GfxBase->UtilBase) return FALSE;
    if (!(GfxBase->LCMptr = AllocVec(LCMSIZE, MEMF_CHIP | MEMF_CLEAR))) return FALSE;     /* the monitor files put their records together there */
    if (!run) return TRUE;
    hw->cop1lc = (ULONG)GfxBase->copinit; hw->cop2lc = (ULONG)GfxBase->LOFlist; g_beam(GfxBase, m); hw->copjmp1 = 0; hw->dmacon = DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER | DMAF_SPRITE | DMAF_BLITTER;
    server(&GfxBase->vbsrv, g_frameint, "graphics.library", INTB_VERTB, GfxBase, 10); server(&GfxBase->timsrv, g_beamint, "graphics.library", 0, GfxBase, 10); if ((GfxBase->cia = OpenResource("ciab.resource"))) { Disable(); CIA(GfxBase->cia, -6, CIAICRB_ALRM, &GfxBase->timsrv); CIA(GfxBase->cia, -18, CIAICRF_ALRM, 0); Enable(); } GfxBase->bltsrv.is_Node.ln_Type = NT_INTERRUPT; GfxBase->bltsrv.is_Node.ln_Name = "graphics.library"; GfxBase->bltsrv.is_Data = GfxBase; GfxBase->bltsrv.is_Code = (void (*)())g_blitint; SetIntVector(INTB_BLIT, &GfxBase->bltsrv); return TRUE;
}
/* takes the interrupts away again; for tests */
void g_stop(struct GfxBase *GfxBase) { RemIntServer(INTB_VERTB, &GfxBase->vbsrv); if (GfxBase->cia) CIA(GfxBase->cia, -12, CIAICRB_ALRM, &GfxBase->timsrv); }
