/* SPDX-License-Identifier: MPL-2.0 */
/* monhook: the functions in a MonitorSpec and in its SpecialMonitor, which Picasso96 and others bring themselves: which system call uses which, and with what in the registers */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <graphics/monitor.h>
#include <graphics/videocontrol.h>
#include <intuition/screens.h>
#include <stdio.h>
#include <string.h>
#define N 9
struct MonitorSpec *mon; struct View *seen;
static const char *name[N] = { "transform", "translate", "scale", "maxoscan", "videoscan", "MrgCop", "LoadView", "KillView", "do_monitor" };
static char order[200]; static WORD on;
static char vw(struct View *x) { return !x ? '0' : x == seen ? 'v' : '?'; }
static char mn(struct MonitorSpec *x) { return !x ? '0' : x == mon ? 'm' : '?'; }
struct Got { UWORD n, gfx, a0, arg, dis, forb, sem, d0; } got[N]; ULONG old[N];
void note(ULONG id, ULONG *r)          /* r: d0 d1 a0 a1 a2 a6, return address, arguments */
{
    struct Got *g = &got[id]; g->n++; if (r[5] == (ULONG)GfxBase) g->gfx++; if (r[2] == (ULONG)mon) g->a0++; if (r[7] == (ULONG)mon || r[7] == (ULONG)seen) g->arg++; if (SysBase->IDNestCnt >= 0) g->dis++; if (SysBase->TDNestCnt >= 0) g->forb++; if (GfxBase->ActiViewCprSemaphore->ss_Owner == FindTask(NULL)) g->sem++; g->d0 = r[0]; if (on < 180) on += sprintf(order + on, " %s(active %c monitor %c LOF%c)", name[id], vw(GfxBase->ActiView), mn(GfxBase->current_monitor), GfxBase->LOFlist == GfxBase->copinit->wait_forever ? '-' : '+');
}
#define STUB(i) "_s" #i ": movem.l d0-d1/a0-a2/a6,-(sp); move.l sp,-(sp); pea " #i "; jsr _note; addq.l #8,sp; movem.l (sp)+,d0-d1/a0-a2/a6; move.l _old+4*" #i ",-(sp); rts\n"
__asm("	.text\n	.even\n" STUB(0) STUB(1) STUB(2) STUB(3) STUB(4) STUB(5) STUB(6) STUB(7) STUB(8) "_zero: moveq #0,d0; rts\n");
extern void s0(), s1(), s2(), s3(), s4(), s5(), s6(), s7(), s8(), zero();
static void (*stub[N])() = { s0, s1, s2, s3, s4, s5, s6, s7, s8 };
static WORD cnt; static char out[16000]; static LONG at;
static void tell(const char *what)
{
    WORD i, k = 0; at += sprintf(out + at, "%s:", what); for (i = 0; i < N; i++) if (got[i].n) { struct Got *g = &got[i]; k = 1; at += sprintf(out + at, "\n   %-10s %3d times, a6 graphics %d, a0 monitor %d, stack %d, interrupts off %d, Forbid %d, semaphore %d", name[i], g->n, g->gfx, g->a0, g->arg, g->dis, g->forb, g->sem); }
    at += sprintf(out + at, k ? "\n  " : " nothing"); if (on) at += sprintf(out + at, "%s", order); at += sprintf(out + at, " -> active %c monitor %c LOF%c spec %d\n", vw(GfxBase->ActiView), mn(GfxBase->current_monitor), GfxBase->LOFlist == GfxBase->copinit->wait_forever ? '-' : '+', GfxBase->SpecialCounter - cnt); on = 0; order[0] = 0; cnt = GfxBase->SpecialCounter; memset(got, 0, sizeof(got));
}
int main(void)
{
    static struct SpecialMonitor sp; struct Screen *s, *t; struct View *v; struct ViewPort *vp; struct DimensionInfo d; struct Rectangle r; ULONG *f[N]; WORD i; struct SpecialMonitor *was; ULONG org5, org6;
    if (!(s = OpenScreenTags(NULL, SA_DisplayID, 0x29000, SA_Depth, 2, TAG_END))) return 20; WaitTOF(); v = seen = ViewAddress(); vp = &s->ViewPort; mon = OpenMonitor(NULL, 0x29000); if (!mon) { printf("no monitor\n"); return 20; }
    f[0] = (ULONG *)&mon->ms_transform; f[1] = (ULONG *)&mon->ms_translate; f[2] = (ULONG *)&mon->ms_scale; f[3] = (ULONG *)&mon->ms_maxoscan; f[4] = (ULONG *)&mon->ms_videoscan; f[5] = (ULONG *)&mon->ms_MrgCop; f[6] = (ULONG *)&mon->ms_LoadView; f[7] = (ULONG *)&mon->ms_KillView; f[8] = (ULONG *)&sp.do_monitor;
    printf("KillView %s, Special %s\n", mon->ms_KillView ? "set" : "empty", mon->ms_Special ? "set" : "empty"); was = mon->ms_Special; if (was) sp = *was; else { sp.hblank.asi_Start = 1; sp.hblank.asi_Stop = 48; sp.vblank.asi_Start = 0; sp.vblank.asi_Stop = 227 * 28; sp.hsync.asi_Start = 18; sp.hsync.asi_Stop = 35; sp.vsync.asi_Start = 227 * 2; sp.vsync.asi_Stop = 227 * 5; sp.do_monitor = (void *)zero; }
    WaitTOF(); Disable(); for (i = 0; i < N; i++) { old[i] = *f[i] ? *f[i] : (ULONG)zero; *f[i] = (ULONG)stub[i]; } mon->ms_Special = &sp; Enable(); memset(got, 0, sizeof(got));
    org5 = old[5]; org6 = old[6]; cnt = GfxBase->SpecialCounter; LoadView(v); tell("LoadView"); LoadView(NULL); tell("LoadView NULL"); LoadView(NULL); tell("NULL again"); LoadView(v); tell("LoadView after NULL");
    { struct Screen *u = OpenScreenTags(NULL, SA_DisplayID, 0x19000, SA_Depth, 1, TAG_END); tell("NTSC screen in front"); if (u) { ScreenToBack(u); tell("PAL to the front"); ScreenToFront(u); tell("NTSC to the front"); LoadView(ViewAddress()); tell("NTSC again"); CloseScreen(u); tell("NTSC closed"); } LoadView(v); tell("PAL again"); mon->ms_Flags |= MSF_REQUEST_SPECIAL; LoadView(v); tell("marked special"); LoadView(NULL); tell("NULL, special"); LoadView(v); tell("PAL, special"); mon->ms_Flags &= ~MSF_REQUEST_SPECIAL;
      old[6] = (ULONG)zero; LoadView(v); tell("replaced: LoadView"); LoadView(NULL); tell("replaced: NULL"); LoadView(v); tell("replaced: after NULL"); if ((u = OpenScreenTags(NULL, SA_DisplayID, 0x19000, SA_Depth, 1, TAG_END))) { tell("replaced: NTSC"); ScreenToBack(u); tell("replaced: PAL again"); WaitTOF(); ScreenToFront(u); tell("replaced: NTSC again"); CloseScreen(u); tell("replaced: NTSC closed"); } old[6] = org6; old[5] = (ULONG)zero; tell("-"); printf("MrgCop %ld\n", MrgCop(v)); tell("replaced: MrgCop"); old[5] = org5; LoadView(NULL); LoadView(v); tell("as before");
      { struct MonitorSpec *b = OpenMonitor(NULL, 0x19000); if (b) { ULONG l = (ULONG)b->ms_LoadView, k = (ULONG)b->ms_KillView; b->ms_LoadView = (void *)zero; if ((u = OpenScreenTags(NULL, SA_DisplayID, 0x19000, SA_Depth, 1, TAG_END))) { tell("other replaced: NTSC"); LoadView(ViewAddress()); tell("other replaced: again"); b->ms_LoadView = (void *)l; LoadView(ViewAddress()); tell("other put back"); b->ms_KillView = 0; CloseScreen(u); tell("other closed"); } b->ms_KillView = (void *)k; CloseMonitor(b); } LoadView(v); tell("last"); } } MakeVPort(v, vp); tell("MakeVPort"); MrgCop(v); tell("MrgCop"); MakeScreen(s); tell("MakeScreen"); RethinkDisplay(); tell("RethinkDisplay"); RemakeDisplay(); tell("RemakeDisplay"); seen = ViewAddress();
    ScrollVPort(vp); tell("ScrollVPort"); MoveScreen(s, 0, 10); tell("MoveScreen"); MoveScreen(s, 0, -10); memset(got, 0, sizeof(got)); WaitBOVP(vp); tell("WaitBOVP"); GetDisplayInfoData(NULL, (UBYTE *)&d, sizeof(d), DTAG_DIMS, 0x29000); tell("DTAG_DIMS"); { struct DisplayInfo x; GetDisplayInfoData(NULL, (UBYTE *)&x, sizeof(x), DTAG_DISP, 0x29000); } tell("DTAG_DISP"); { struct MonitorInfo x; GetDisplayInfoData(NULL, (UBYTE *)&x, sizeof(x), DTAG_MNTR, 0x29000); } tell("DTAG_MNTR"); QueryOverscan(0x29000, &r, OSCAN_MAX); tell("QueryOverscan max"); QueryOverscan(0x29000, &r, OSCAN_VIDEO); tell("QueryOverscan video");
    CalcIVG(v, vp); tell("CalcIVG"); GetVPModeID(vp); tell("GetVPModeID"); BestModeID(BIDTAG_NominalWidth, 640, BIDTAG_NominalHeight, 256, TAG_END); tell("BestModeID"); CoerceMode(vp, 0x20000, 0); tell("CoerceMode"); { struct ScreenBuffer *b = AllocScreenBuffer(s, NULL, 0); if (b) { ChangeScreenBuffer(s, b); WaitTOF(); WaitTOF(); tell("ChangeScreenBuffer"); FreeScreenBuffer(s, b); } }
    { struct SimpleSprite q; static UWORD __chip pic[8]; if (GetSprite(&q, 3) >= 0) { q.x = q.y = 0; q.height = 1; ChangeSprite(vp, &q, pic); MoveSprite(vp, &q, 20, 20); FreeSprite(3); } } tell("sprite"); { struct Window *w = OpenWindowTags(NULL, WA_CustomScreen, s, WA_Width, 90, WA_Height, 40, WA_Flags, WFLG_ACTIVATE, TAG_END); if (w) { WaitTOF(); CloseWindow(w); } } tell("window");
    t = OpenScreenTags(NULL, SA_DisplayID, 0x29000, SA_Depth, 1, TAG_END); tell("OpenScreen"); ScreenToBack(t); tell("ScreenToBack"); if (t) CloseScreen(t); tell("CloseScreen"); SetRGB4(vp, 1, 1, 2, 3); tell("SetRGB4"); { static struct TagItem c[] = { { VTAG_BORDERBLANK_SET, 0 }, { VTAG_END_CM, 0 } }; VideoControl(vp->ColorMap, c); MakeVPort(v, vp); } tell("VideoControl"); FreeVPortCopLists(vp); tell("FreeVPortCopLists"); RemakeDisplay();
    WaitTOF(); Disable(); for (i = 0; i < N - 1; i++) *f[i] = i == 7 && old[i] == (ULONG)zero ? 0 : old[i]; mon->ms_Special = was; Enable(); LoadView(v); CloseMonitor(mon); CloseScreen(s); fputs(out, stdout); printf("done\n"); return 0;
}
