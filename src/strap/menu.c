/* SPDX-License-Identifier: MPL-2.0 */
/* the boot menu, with both mouse buttons held at the start: one page with the drives and all the switches, a second one with the boards. Mouse or keyboard. What each switch changes is what 3.1's menu changes, docs/strap.md */
#include "screen.h"
#include <graphics/monitor.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#define INTUITION_BASE_NAME m->ib
#include <inline/intuition.h>
#define ROWS 8
#define MAX 32
#define Y0 72                           /* the first row; 10 lines each */
struct row { struct BootNode *b; BOOL on; };
struct menu { struct pic p; struct IntuitionBase *ib; struct Screen *sc; struct Window *w; struct row row[MAX]; WORD n, sel, sel0, top, chips; BOOL noseq, nocache, ntsc, ntsc0, boards; };
enum { START = 1, SEQ, CACHE, PICT, CHIPS, BOARDS, UNDO, UP, DOWN, ROW, SWITCH = ROW + ROWS };
struct zone { WORD x, y, w; UBYTE what; char key, text[18]; };          /* no pointers: they would need a data hunk */
/* the letter to press is the first one of the text */
static const struct zone zones[] = {
    { 24, 160, 200, SEQ, 's', "Startup-Sequence" }, { 232, 160, 104, CACHE, 'c', "Caches" }, { 344, 160, 112, PICT, 'p', "Picture" }, { 464, 160, 152, CHIPS, 'g', "Graphics" },
    { 24, 178, 200, START, 13, "Start" }, { 232, 178, 104, BOARDS, 'b', "Boards" }, { 344, 178, 112, UNDO, 'u', "Undo" }, { 0, 0, 0, 0, 0, "" } };

static BOOL held(void) { WORD i; if (*(volatile UBYTE *)0xbfe001 & 0x40) return FALSE; *(volatile UWORD *)0xdff034 = 0xff00; for (i = 0; i < 400; i++) (void)*(volatile UBYTE *)0xbfe001; return !(*(volatile UWORD *)0xdff016 & 0x400); }         /* the lines need time to rise */
static BOOL bootable(struct row *r) { return r->b->bn_Node.ln_Type == NT_BOOTNODE && r->b->bn_Node.ln_Pri != -128; }
static char *signedn(char *o, WORD n) { if (n < 0) { *o++ = '-'; n = -n; } return s_number(o, n); }
static char *hex(char *o, ULONG v, WORD n) { while (n--) { UBYTE d = v >> (n << 2) & 15; *o++ = d + (d > 9 ? 'a' - 10 : '0'); } *o = 0; return o; }

/* only with a chip that can do both, and with our graphics.library: 3.1's crashes, it wants more than the documents tell */
static BOOL both(struct menu *m)
{
    struct GfxBase *g = m->p.gfx; const char *t = g->LibNode.lib_IdString, *o = "OpenKick"; WORD i; if (!(g->ChipRevBits0 & GFXF_HR_AGNUS) || !t) return FALSE; for (; *t; t++) { for (i = 0; o[i] && t[i] == o[i]; i++) ; if (!o[i]) return TRUE; } return FALSE;
}
/* PAL or NTSC for everything from now on: another default monitor */
static void picture(struct menu *m, BOOL ntsc)
{
    struct pic *p = &m->p; struct GfxBase *g = p->gfx; struct MonitorSpec *s; WORD want = ntsc ? REQUEST_NTSC : REQUEST_PAL;
    for (s = (struct MonitorSpec *)g->MonitorList.lh_Head; s->ms_Node.xln_Succ; s = (struct MonitorSpec *)s->ms_Node.xln_Succ) if ((s->ms_Flags & (REQUEST_NTSC | REQUEST_PAL | REQUEST_SPECIAL)) == want) break;
    if (!s->ms_Node.xln_Succ) { if (!(s = (struct MonitorSpec *)GfxNew(MONITOR_SPEC_TYPE))) return; s->ms_Node.xln_Name = ntsc ? "ntsc.monitor" : "pal.monitor"; s_init(s->ms_Node.xln_Init, s, want); s->ms_OpenCount = 1; s->ms_LegalView.MinX = 93; s->ms_LegalView.MinY = ntsc ? 21 : 29; s->ms_LegalView.MaxX = ntsc ? 136 : 135; s->ms_LegalView.MaxY = ntsc ? 63 : 56; AddHead(&g->MonitorList, (struct Node *)s); }
    g->default_monitor = g->natural_monitor = s; g->monitor_id = ntsc ? 1 : 2; g->DisplayFlags = (g->DisplayFlags & ~(PAL | NTSC)) | (ntsc ? NTSC : PAL); g->NormalDisplayRows = ntsc ? 200 : 256; g->NormalDPMX = ntsc ? 1280 : 1226; g->NormalDPMY = ntsc ? 1098 : 1299; p->sys->VBlankFrequency = ntsc ? 60 : 50;
}
static void button(struct menu *m, const struct zone *z)
{
    struct pic *p = &m->p; char t[40], *o; WORD x; o = s_add(t, z->text); s_box(p, z->x, z->y, z->x + z->w - 1, z->y + 12, z->what == START ? RING2 : DISK2);
    if (z->what == SEQ) s_add(o, m->noseq ? ": no" : ": yes"); if (z->what == CACHE) s_add(o, m->nocache ? ": off" : ": on"); if (z->what == PICT) s_add(o, m->ntsc ? ": NTSC" : ": PAL"); if (z->what == CHIPS) s_add(o, m->chips == 0 ? ": best" : m->chips == 1 ? ": ECS" : ": original");
    if (z->what == BOARDS && m->boards) s_add(t, "Back"); x = z->x + 8; s_text(p, x, z->y + 9, z->what == START ? WHITE : z->what == PICT && !both(m) ? DRIVE2 : BRIGHT, t, 0); if (z->what == PICT && !both(m)) return; if (z->what == START) { s_text(p, x + 104, z->y + 9, WHITE, "(Return)", 0); return; } t[1] = 0; s_text(p, x, z->y + 9, RING3, t, 0);
}
static void line(struct menu *m, WORD i)
{
    struct pic *p = &m->p; struct row *r; WORD y = Y0 + i * 10, k = i + m->top, pen; char t[72], *o; struct DeviceNode *dn; UBYTE *n; WORD j;
    s_box(p, 24, y, 615, y + 9, BACK); if (k >= m->n) return; r = &m->row[k]; pen = !r->on ? DRIVE2 : bootable(r) ? BRIGHT : QUIET; if (k == m->sel) { s_box(p, 24, y, 535, y + 9, DISK2); s_text(p, 32, y + 7, RING3, ">", 0); }
    dn = r->b->bn_DeviceNode; o = t; if (dn && dn->dn_Name) { n = BADDR(dn->dn_Name); for (j = 1; j <= *n && j < 16; j++) *o++ = n[j]; } *o = 0; s_text(p, 48, y + 7, pen, t, 0);
    if (bootable(r)) signedn(t, r->b->bn_Node.ln_Pri); else s_add(t, "-"); s_text(p, 184, y + 7, pen, t, 0);
    if (dn && dn->dn_Startup > 0x100) {
        struct FileSysStartupMsg *f = BADDR(dn->dn_Startup); ULONG *e = BADDR(f->fssm_Environ); if (e && e[DE_TABLESIZE] >= DE_DOSTYPE) { ULONG d = e[DE_DOSTYPE]; o = t; for (j = 24; j > 0; j -= 8) { UBYTE c = d >> j; *o++ = c >= ' ' && c < 127 ? c : '.'; } j = d & 255; if (j < 10) { *o++ = '/'; *o++ = '0' + j; } else *o++ = j >= ' ' && j < 127 ? j : '.'; *o = 0; s_text(p, 264, y + 7, pen, t, 0); }
        if (f->fssm_Device) { n = BADDR(f->fssm_Device); o = t; for (j = 1; j <= *n && n[j] && j < 20; j++) *o++ = n[j]; o = s_add(o, " "); s_number(o, f->fssm_Unit); s_text(p, 344, y + 7, pen, t, 0); }
    }
    s_box(p, 552, y, 599, y + 8, r->on ? DISK : DRIVE); s_text(p, r->on ? 568 : 564, y + 7, r->on ? WHITE : DRIVE2, r->on ? "on" : "off", 0);
}
static void boards(struct menu *m)
{
    struct pic *p = &m->p; struct ConfigDev *c = NULL; WORD y = Y0; char t[72], *o; s_text(p, 48, 66, QUIET, "Address   Size      Maker  Product  Kind", 0);
    for (; y < 150 && (c = s_nextboard((struct Library *)p->ex, c)); y += 10) {
        ULONG k; BOOL bad; k = (ULONG)c->cd_BoardSize >> 10; bad = c->cd_Flags & (CDF_SHUTUP | CDF_BADMEMORY); hex(t, (ULONG)c->cd_BoardAddr, 8); s_text(p, 48, y + 7, BRIGHT, t, 0); o = s_number(t, k >= 1024 ? k >> 10 : k); s_add(o, k >= 1024 ? " MB" : " KB"); s_text(p, 128, y + 7, BRIGHT, t, 0);
        s_number(t, c->cd_Rom.er_Manufacturer); s_text(p, 208, y + 7, BRIGHT, t, 0); s_number(t, c->cd_Rom.er_Product); s_text(p, 264, y + 7, BRIGHT, t, 0); s_text(p, 336, y + 7, bad ? RING3 : BRIGHT, bad ? "does not work" : c->cd_Rom.er_Type & ERTF_MEMLIST ? "memory" : c->cd_Rom.er_Type & ERTF_DIAGVALID ? "with a driver in its ROM" : "board", 0);
    }
    if (y == Y0) s_text(p, 48, y + 7, BRIGHT, "There are no boards", 0);
}
static void draw(struct menu *m)
{
    struct pic *p = &m->p; WORD i; const struct zone *z; s_box(p, 0, 0, 639, 199, BACK); s_word(p, 24, 8); s_text(p, 344, 33, QUIET, m->boards ? "Boards in this machine" : "Boot menu", 0); for (z = zones; z->what; z++) if (!m->boards || z->what == BOARDS || z->what == START) button(m, z);
    if (m->boards) { boards(m); return; } s_text(p, 48, 66, QUIET, "Start from       Priority  System    Driver", 0); s_text(p, 552, 66, QUIET, "In use", 0); for (i = 0; i < ROWS; i++) line(m, i); if (m->top) s_text(p, 608, Y0 + 7, RING3, "^", 0); if (m->n > m->top + ROWS) s_text(p, 608, Y0 + 77, RING3, "v", 0);
}
static void closescreen(struct menu *m) { struct pic *p = &m->p; if (m->w) CloseWindow(m->w); if (m->sc) { Forbid(); FreeVPortCopLists(&m->sc->ViewPort); Permit(); RemakeDisplay(); CloseScreen(m->sc); } m->w = NULL; m->sc = NULL; }
static BOOL openscreen(struct menu *m)
{
    struct pic *p = &m->p; ULONG tags[24], *t; const ULONG *c;
    static const ULONG st[] = { SA_Left, 0, SA_Top, 0, SA_Width, 640, SA_Height, 256, SA_Depth, 4, SA_DisplayID, 0x8000, SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Type, CUSTOMSCREEN, TAG_DONE };
    static const ULONG wt[] = { WA_CustomScreen, 0, WA_Left, 0, WA_Top, 0, WA_Width, 640, WA_Height, 200, WA_Flags, WFLG_BORDERLESS | WFLG_BACKDROP | WFLG_ACTIVATE | WFLG_RMBTRAP | WFLG_SIMPLE_REFRESH | WFLG_NOCAREREFRESH, WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_VANILLAKEY | IDCMP_RAWKEY, TAG_DONE };
    for (c = st, t = tags; (*t++ = *c++) != TAG_DONE; ) *t++ = *c++; if (m->ntsc) tags[7] = 200;
    if (!(m->sc = OpenScreenTagList(NULL, (struct TagItem *)tags))) return FALSE; s_colours(p, &m->sc->ViewPort); m->sc->ViewPort.UCopIns = s_sky(p, m->ntsc ? 0 : 28); RethinkDisplay(); for (c = wt, t = tags; (*t++ = *c++) != TAG_DONE; ) *t++ = *c++; tags[1] = (ULONG)m->sc; if (!m->ntsc) tags[5] = 28; if (!(m->w = OpenWindowTagList(NULL, (struct TagItem *)tags))) { closescreen(m); return FALSE; } p->rp = *m->w->RPort; s_font(p); draw(m); return TRUE;
}
static void undo(struct menu *m) { WORD i; for (i = 0; i < m->n; i++) m->row[i].on = TRUE; m->sel = m->sel0; m->top = 0; m->noseq = m->nocache = FALSE; m->chips = 0; }
static void choose(struct menu *m, WORD k, WORD d)
{
    for (; k >= 0 && k < m->n; k += d) { if (bootable(&m->row[k]) && m->row[k].on) { m->sel = k; if (k < m->top) m->top = k; if (k >= m->top + ROWS) m->top = k - ROWS + 1; break; } if (!d) break; }
}
static void onoff(struct menu *m, WORD k) { if (k < 0 || k >= m->n) return; m->row[k].on = !m->row[k].on; if (!m->row[k].on && k == m->sel) { m->sel = -1; choose(m, 0, 1); } else if (m->sel < 0) choose(m, k, 0); }
/* TRUE: start */
static BOOL act(struct menu *m, WORD what)
{
    if (what == START) return TRUE; if (what == BOARDS) m->boards = !m->boards; else if (m->boards) return FALSE;
    if (what == SEQ) m->noseq = !m->noseq; if (what == CACHE) m->nocache = !m->nocache; if (what == CHIPS) m->chips = m->chips == 2 ? 0 : m->chips + 1; if (what == UP) choose(m, m->sel - 1, -1); if (what == DOWN) choose(m, m->sel + 1, 1);
    if (what >= SWITCH) onoff(m, what - SWITCH + m->top); else if (what >= ROW) choose(m, what - ROW + m->top, 0);
    if (what == UNDO) undo(m); if (what == PICT && !both(m)) return FALSE; if (what == PICT || (what == UNDO && m->ntsc != m->ntsc0)) { closescreen(m); m->ntsc = !m->ntsc; picture(m, m->ntsc); return !openscreen(m); } draw(m); return FALSE;
}
static WORD event(struct menu *m, struct IntuiMessage *i)
{
    const struct zone *z; WORD x = i->MouseX, y = i->MouseY, c = i->Code; if (i->Class == IDCMP_MOUSEBUTTONS && c == SELECTDOWN) { for (z = zones; z->what; z++) if (x >= z->x && x < z->x + z->w && y >= z->y && y < z->y + 13) return z->what; if (y >= Y0 && y < Y0 + 10 * ROWS && x >= 24) { y = (UWORD)(y - Y0) / 10; return x >= 604 ? (y < ROWS / 2 ? UP : DOWN) : x >= 544 ? SWITCH + y : ROW + y; } }
    if (i->Class == IDCMP_RAWKEY) return c == 0x4c ? UP : c == 0x4d ? DOWN : 0;
    if (i->Class == IDCMP_VANILLAKEY) { if (c >= 'A' && c <= 'Z') c += 32; if (c == 27) return m->boards ? BOARDS : UNDO; if (c == ' ') return m->sel >= 0 ? SWITCH + m->sel - m->top : 0; for (z = zones; z->what; z++) if (c == z->key) return z->what; }
    return 0;
}
void s_menu(void)
{
    struct menu *m; struct pic *p; struct { struct ExecBase *sys; } first; struct BootNode *b; WORD i, what; BOOL done; struct IntuiMessage *im; if (!held()) return; p = (struct pic *)&first; p->sys = *(struct ExecBase **)4; if (!(m = AllocMem(sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR))) return; p = &m->p; p->sys = first.sys;
    p->ex = (struct ExpansionBase *)OpenLibrary("expansion.library", 36); p->gfx = (struct GfxBase *)OpenLibrary("graphics.library", 39); m->ib = (struct IntuitionBase *)OpenLibrary("intuition.library", 39); if (!p->ex || !p->gfx || !m->ib) goto out;
    for (b = (struct BootNode *)p->ex->MountList.lh_Head; b->bn_Node.ln_Succ && m->n < MAX; b = (struct BootNode *)b->bn_Node.ln_Succ) { m->row[m->n].b = b; m->row[m->n++].on = TRUE; } m->sel = -1; choose(m, 0, 1); m->sel0 = m->sel; m->ntsc = m->ntsc0 = !(p->gfx->DisplayFlags & PAL);
    if (!openscreen(m)) goto out;
    for (done = FALSE; !done; ) { WaitPort(m->w->UserPort); while (!done && m->w && (im = (struct IntuiMessage *)GetMsg(m->w->UserPort))) { what = event(m, im); ReplyMsg((struct Message *)im); if (what) done = act(m, what); } }
    closescreen(m);
    if (m->chips) { p->gfx->WantChips = m->chips == 1 ? 3 : 1; p->gfx->ChipRevBits0 &= m->chips == 1 ? 0x13 : 0x11; }      /* SetPatch asks for no more than WantChips */ if (m->nocache) CacheControl(0, CACRF_EnableI | CACRF_IBE | CACRF_EnableD | CACRF_DBE | CACRF_EnableE | CACRF_CopyBack); if (m->noseq) p->ex->Flags |= EBF_DOSFLAG;
    Forbid(); for (i = 0; i < m->n; i++) { b = m->row[i].b; if (!m->row[i].on) Remove(&b->bn_Node); else if (i == m->sel) { Remove(&b->bn_Node); b->bn_Node.ln_Pri = 127; AddHead(&p->ex->MountList, &b->bn_Node); } } Permit();
out: if (m->ib) CloseLibrary((struct Library *)m->ib); if (p->gfx) CloseLibrary((struct Library *)p->gfx); if (p->ex) CloseLibrary((struct Library *)p->ex); { struct { struct ExecBase *sys; } l; l.sys = p->sys; p = (struct pic *)&l; FreeMem(m, sizeof(*m)); }
}
