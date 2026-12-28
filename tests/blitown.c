/* SPDX-License-Identifier: MPL-2.0 */
/* blitown: what is in GfxBase while the blitter is free, owned, waited for, and used by queued blits. blitown ours: with our calls. blitown speed */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <hardware/blit.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <exec/interrupts.h>
#include <dos/dostags.h>
#include <stdio.h>
#include <string.h>
#define R(r) __asm(#r)
#define custom (*(volatile struct Custom *)0xdff000)
struct GfxBase *GfxBase; struct IntuitionBase *IntuitionBase; static struct Task *me; static volatile ULONG pos[8], tods[8], stats[8];
#define VP ((*(volatile ULONG *)0xdff004 >> 8) & 0x1ff)
static ULONG tod(void) { volatile UBYTE *c = (UBYTE *)0xbfd000; ULONG h = c[0xa00], m = c[0x900], l = c[0x800]; return h << 16 | m << 8 | l; }
struct snap { WORD lock, nest; struct Task *owner; UWORD flags; WORD waiters; struct bltnode *h, *t, *bh, *bt; ULONG blitter; UWORD ena; };
static void take(struct snap *s) { struct Node *n; Disable(); s->lock = GfxBase->BlitLock; s->nest = GfxBase->BlitNest; s->owner = GfxBase->BlitOwner; s->flags = GfxBase->Flags; s->waiters = 0; for (n = GfxBase->BlitWaitQ.lh_Head; n->ln_Succ; n = n->ln_Succ) s->waiters++;
    s->h = GfxBase->blthd; s->t = GfxBase->blttl; s->bh = GfxBase->bsblthd; s->bt = GfxBase->bsblttl; s->blitter = (ULONG)GfxBase->blitter; s->ena = custom.intenar; Enable(); }
static struct { struct bltnode b; WORD id; } q[8];
static const char *nn(struct bltnode *b) { static char t[4][12]; static int k; int i; k = (k + 1) & 3; if (!b) return "0"; for (i = 0; i < 8; i++) if (b == &q[i].b) { sprintf(t[k], "q%d", i); return t[k]; } sprintf(t[k], "other"); return t[k]; }
static const char *tn(struct Task *t) { return !t ? "0" : t == (struct Task *)-1 ? "-1" : t == me ? "me" : (ULONG)t < 0x1000 ? "small" : t->tc_Node.ln_Name; }
static void show(const char *w, struct snap *s) { printf("%-26s lock %d nest %d owner %s flags %x waiting %d queue %s %s beam %s %s blitter %lx ena blit %d vb %d\n", w, s->lock, s->nest, tn(s->owner), s->flags, s->waiters, nn(s->h), nn(s->t), nn(s->bh), nn(s->bt), s->blitter, (s->ena >> 6) & 1, (s->ena >> 5) & 1); }
static void now(const char *w) { struct snap s; take(&s); show(w, &s); }
static volatile WORD order[40], n, got; static struct snap in[8]; static UWORD chipmem[1]; static UWORD *ram;
static volatile ULONG d0s[8], a0s[8], a1s[8], a6s[8], srs[8]; static volatile WORD again[8];
static int blitter(register volatile struct Custom *c R(a0), register struct bltnode *b R(a1)) {
    int i = ((UBYTE *)b - (UBYTE *)q) / sizeof(q[0]); register ULONG a6 R(a6); ULONG k; __asm("move.l %%a6,%0" : "=g"(k)); a6s[i] = k; (void)a6; a0s[i] = (ULONG)c; a1s[i] = (ULONG)b; pos[i] = VP; tods[i] = tod(); order[n++] = i; take(&in[i]);
    c->bltcon0 = 0x100; c->bltcon1 = 0; c->bltdmod = 0; c->bltdpt = ram; c->bltsize = (64 << 6) | 32; return again[i] > 0 ? again[i]-- : 0; }
static int clean(register struct bltnode *b R(a1)) { int i = ((UBYTE *)b - (UBYTE *)q) / sizeof(q[0]); order[n++] = 100 + i; got++; Signal(me, SIGBREAKF_CTRL_E); return 0; }
static volatile WORD kid; static WORD beam;
static void child(void) { struct snap s; kid = 1; OwnBlitter(); kid = 2; take(&s); in[7] = s; DisownBlitter(); kid = 3; }
static void start(void) { kid = 0; CreateNewProcTags(NP_Entry, (ULONG)child, NP_Name, (ULONG)"child", NP_Priority, 1, TAG_DONE); Delay(5); }
static void log_(void) { int i; printf("  order"); for (i = 0; i < n; i++) printf(" %d", order[i]); printf("\n"); n = got = 0; }
static void put(int i, int stat, int bs) { memset(&q[i], 0, sizeof(q[0])); q[i].b.function = (APTR)blitter; q[i].b.cleanup = (APTR)clean; q[i].b.stat = stat; q[i].b.beamsync = beam; if (bs) QBSBlit(&q[i].b); else QBlit(&q[i].b); }
static ULONG secs(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
/* crowd: tasks of the same priority take turns, others wake up in the middle; each checks that it is alone. A lost handover shows as a count that stands still */
static volatile ULONG turns[4], twice, inside, stop, gone;
static void one(void) { char *nm = FindTask(NULL)->tc_Node.ln_Name; int me_ = nm[5] - '0', k; while (!stop) { OwnBlitter(); if (inside++) twice++; for (k = turns[me_] & 31; k; k--) (void)custom.vhposr; WaitBlit(); if (--inside) twice++; DisownBlitter(); turns[me_]++; if (me_ == 3 && !(turns[3] & 15)) Delay(1); } Forbid(); gone++; }
static void crowd(void) { static char *nm[] = { "crowd0", "crowd1", "crowd2", "crowd3" }; int i, z, lost = 0; ULONG done = 0, was[4]; for (i = 0; i < 4; i++) CreateNewProcTags(NP_Entry, (ULONG)one, NP_Name, (ULONG)nm[i], NP_CopyVars, FALSE, NP_Priority, i == 3 ? 1 : 0, TAG_DONE);
    for (z = 0; z < 20; z++) { for (i = 0; i < 4; i++) was[i] = turns[i]; for (i = 0; i < 25; i++) { got = n = 0; put(0, CLEANUP, 0); Delay(1); if (got) done++; } for (i = 0; i < 4; i++) if (turns[i] == was[i]) lost++; }
    stop = 1; for (i = 0; i < 100 && gone < 4; i++) Delay(2); printf("crowd: %ld %ld %ld %ld turns, %ld of 500 queued blits done, two at once %ld, stood still %d, ended %ld\n", turns[0], turns[1], turns[2], turns[3], done, twice, lost, gone); now("afterwards"); }
int main(int ac, char **av)
{
    int i; (void)chipmem; setvbuf(stdout, NULL, _IOLBF, 0); me = FindTask(NULL); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); ram = AllocMem(8192, MEMF_CHIP | MEMF_CLEAR);
    if (ac > 1 && !strcmp(av[1], "speed")) { ULONG t; Delay(1); t = secs(); for (i = 0; i < 50000; i++) { OwnBlitter(); WaitBlit(); DisownBlitter(); } printf("50000 times own, wait, disown: %ld\n", secs() - t);
        n = 0; t = secs(); for (i = 0; i < 1000; i++) { n = 0; put(0, CLEANUP, 0); while (!got) Wait(SIGBREAKF_CTRL_E); got = 0; } printf("1000 queued blits: %ld\nended\n", secs() - t); return 0; }
    if (ac > 1 && !strcmp(av[1], "crowd")) { crowd(); printf("ended\n"); return 0; }
    now("free"); OwnBlitter(); now("owned"); DisownBlitter(); now("free again");
    OwnBlitter(); start(); now("owned, child waits"); printf("  child at %d\n", kid); DisownBlitter(); Delay(2); show("in the child", &in[7]); printf("  child at %d\n", kid); now("afterwards");
    put(0, CLEANUP, 0); Delay(2); show("in a queued blit", &in[0]); printf("  a0 %lx a1 %s a6 %s\n", a0s[0], nn((APTR)a1s[0]), a6s[0] == (ULONG)GfxBase ? "GfxBase" : "other"); log_(); now("afterwards");
    put(0, 0, 0); Delay(2); printf("without CLEANUP\n"); log_();
    OwnBlitter(); put(0, CLEANUP, 0); now("owned, one queued"); put(1, CLEANUP, 0); put(2, 0, 0); now("owned, three queued"); start(); now("and a child"); printf("  child at %d\n", kid); log_(); DisownBlitter(); Delay(3); show("in the first", &in[0]); show("in the second", &in[1]); show("in the third", &in[2]); show("in the child", &in[7]); log_(); now("afterwards");
    beam = 100; put(3, CLEANUP, 1); now("beam blit queued"); Delay(3); show("in the beam blit", &in[3]); log_(); now("afterwards");
    OwnBlitter(); beam = 200; put(3, CLEANUP, 1); beam = 50; put(4, CLEANUP, 1); put(5, CLEANUP, 0); now("owned, beam 200, 50, plain"); DisownBlitter(); Delay(4); show("in 200", &in[3]); show("in 50", &in[4]); show("in plain", &in[5]); log_(); now("afterwards");
    again[6] = 0; put(6, CLEANUP, 0); Delay(2); log_(); memset(&q[6], 0, sizeof(q[6])); again[6] = 2; q[6].b.function = (APTR)blitter; q[6].b.cleanup = (APTR)clean; q[6].b.stat = CLEANUP; QBlit(&q[6].b); Delay(3); printf("answers 2, 1, 0\n"); log_(); now("afterwards");
    { APTR c = custom.intenar & 64 ? (APTR)1 : 0; struct Interrupt *b = &GfxBase->bltsrv; printf("bltsrv type %d pri %d name %s code %d, vector the same: %d, ena %d\n", b->is_Node.ln_Type, b->is_Node.ln_Pri, b->is_Node.ln_Name ? b->is_Node.ln_Name : "-", b->is_Code != 0, SysBase->IntVects[INTB_BLIT].iv_Code == b->is_Code, c != 0); b = &GfxBase->timsrv; printf("timsrv type %d name %s code %d\n", b->is_Node.ln_Type, b->is_Node.ln_Name ? b->is_Node.ln_Name : "-", b->is_Code != 0); }
    if (ac > 1 && !strcmp(av[1], "beam")) { struct { struct bltnode b; } c; static WORD at[] = { 0, 5, 30, 44, 60, 100, 200, 250, 260, 300, 311, 400, -10 }; int j; IntuitionBase = (APTR)OpenLibrary("intuition.library", 39); OpenWorkBench(); Delay(20); (void)c; printf("view dy %d dx %d beamsync %d cia %lx\n", GfxBase->ActiView->DyOffset, GfxBase->ActiView->DxOffset, GfxBase->BeamSync, GfxBase->cia); for (i = 0; i < 8; i++) { ULONG v = VP, t = tod(); printf("beam %ld tod %ld\n", v, t); }
        for (j = 0; j < 13; j++) { int k; printf("sync %d:", at[j]); for (k = 0; k < 3; k++) { ULONG p0; UWORD fl; WORD sync; WaitTOF(); while (VP != 20 + k * 100) ; p0 = VP; beam = at[j]; Disable(); put(0, CLEANUP, 1); stats[0] = q[0].b.stat; sync = q[0].b.beamsync; fl = GfxBase->Flags; Enable(); while (!got) Wait(SIGBREAKF_CTRL_E); printf("  asked at %ld, ran at %ld (flags %x sync %d);", p0, pos[0], fl, sync); n = got = 0; } printf("\n"); }
        printf("stat after QBSBlit %lx beamsync %d", stats[0], q[0].b.beamsync); Disable(); put(0, CLEANUP, 0); stats[0] = q[0].b.stat; Enable(); Delay(2); printf(", after QBlit %lx beamsync %d, bltnode %d bytes\n", stats[0], q[0].b.beamsync, sizeof(struct bltnode)); }
    printf("ended\n"); return 0;
}
