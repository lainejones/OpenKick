/* SPDX-License-Identifier: MPL-2.0 */
/* appck NAME SECONDS COMMAND... - runs a program as a user would: waits for its window, lists it, saves the screen (RAM:ap/NAME.pic, tests/appck.py makes a picture of it), closes it with the mouse
 * (Cancel, Quit or the close gadget, else Ctrl-C) and says whether it ended and what memory is missing. Its output: RAM:ap/NAME.out */
#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <graphics/gfxbase.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase; static struct IOStdReq *io; static char end[120], b[600], hit[40];
static struct Window *was[128], *now[128]; static int nwas; static struct Screen *top;
static int windows(struct Window **a) { struct Screen *s; struct Window *w; int n = 0; ULONG k = LockIBase(0); for (s = IntuitionBase->FirstScreen; s; s = s->NextScreen) for (w = s->FirstWindow; w && n < 128; w = w->NextWindow) a[n++] = w; top = IntuitionBase->FirstScreen; UnlockIBase(k); return n; }
static int fresh(struct Window **a) { int n = windows(a), i, k, m = 0; for (i = 0; i < n; i++) { for (k = 0; k < nwas && was[k] != a[i]; k++) ; if (k == nwas) a[m++] = a[i]; } return m; }
static BOOL ended(void) { BPTR l = Lock(end, SHARED_LOCK); if (l) UnLock(l); return l != 0; }
static void event(struct InputEvent *e) { io->io_Command = IND_WRITEEVENT; io->io_Data = e; io->io_Length = sizeof(*e); DoIO((struct IORequest *)io); Delay(3); }
static void click(struct Screen *s, int x, int y)
{
    struct InputEvent e; struct IEPointerPixel p; memset(&e, 0, sizeof(e)); p.iepp_Screen = s; p.iepp_Position.X = x; p.iepp_Position.Y = y; e.ie_Class = IECLASS_NEWPOINTERPOS; e.ie_SubClass = IESUBCLASS_PIXEL; e.ie_EventAddress = &p; event(&e);
    memset(&e, 0, sizeof(e)); e.ie_Class = IECLASS_RAWMOUSE; e.ie_Code = IECODE_LBUTTON; e.ie_Qualifier = IEQUALIFIER_RELATIVEMOUSE; event(&e); Delay(4);
    memset(&e, 0, sizeof(e)); e.ie_Class = IECLASS_RAWMOUSE; e.ie_Code = IECODE_LBUTTON | IECODE_UP_PREFIX; e.ie_Qualifier = IEQUALIFIER_RELATIVEMOUSE; event(&e);      /* a new one: 3.1 empties what it has used */
}
static void quitkey(struct Window *w) { struct InputEvent e; int i; ScreenToFront(w->WScreen); WindowToFront(w); ActivateWindow(w); Delay(10); for (i = 0; i < 2; i++) { memset(&e, 0, sizeof(e)); e.ie_Class = IECLASS_RAWKEY; e.ie_Code = 0x10 | (i ? IECODE_UP_PREFIX : 0); e.ie_Qualifier = IEQUALIFIER_RCOMMAND; event(&e); } }      /* Amiga-Q */
static const char *label(struct Gadget *g) { if ((g->GadgetType & GTYP_SYSTYPEMASK) || !g->GadgetText || (g->Flags & (GFLG_LABELSTRING | GFLG_LABELIMAGE)) || !g->GadgetText->IText) return ""; return (char *)g->GadgetText->IText; }
static void list(struct Window *w)
{
    struct Gadget *g; int n = 0; printf("  window \"%s\" %d,%d %dx%d on %dx%d gadgets", w->Title ? (char *)w->Title : "", w->LeftEdge, w->TopEdge, w->Width, w->Height, w->WScreen->Width, w->WScreen->Height);
    for (g = w->FirstGadget; g; g = g->NextGadget) { n++; if (*label(g)) printf(" [%.30s]", label(g)); } printf(" (%d)%s\n", n, w->MenuStrip ? " menus" : "");
}
static BOOL shut(struct Window *w)
{
    static const char *t[] = { "Cancel", "_Cancel", "Quit", "Exit", "Close", "Abort", "Done", "No", 0 }; struct Gadget *g; int i, x, y;
    for (i = 0; t[i]; i++) for (g = w->FirstGadget; g; g = g->NextGadget) if (!strcmp(label(g), t[i]) && !(g->Flags & GFLG_DISABLED)) {
        x = g->LeftEdge + (g->Flags & GFLG_RELRIGHT ? w->Width - 1 : 0) + g->Width / 2; y = g->TopEdge + (g->Flags & GFLG_RELBOTTOM ? w->Height - 1 : 0) + g->Height / 2;
        strcpy(hit, t[i]); goto at; }
    for (g = w->FirstGadget; g; g = g->NextGadget) if ((g->GadgetType & GTYP_SYSTYPEMASK) == GTYP_CLOSE) { x = g->LeftEdge + g->Width / 2; y = g->TopEdge + g->Height / 2; strcpy(hit, "close gadget"); goto at; }
    return FALSE;
at: ScreenToFront(w->WScreen); WindowToFront(w); ActivateWindow(w); Delay(10); click(w->WScreen, w->LeftEdge + x, w->TopEdge + y); return TRUE;
}
static void grab(char *name)
{
    struct Screen *s; struct BitMap *m; UWORD h[4]; LONG i, y, d; BPTR f; struct RastPort rp; UBYTE *c; windows(now); s = top; if (!s) return; m = s->RastPort.BitMap; d = GetBitMapAttr(m, BMA_DEPTH);
    sprintf(b, "RAM:ap/%s.pic", name); if (!(f = Open(b, MODE_NEWFILE))) return; h[0] = s->Width; h[1] = s->Height; h[2] = d; h[3] = GetBitMapAttr(m, BMA_FLAGS) & BMF_STANDARD ? 1 : 0; Write(f, h, 8);
    for (i = 0; i < 1 << (d > 8 ? 8 : d); i++) { ULONG r[3]; UBYTE q[3]; GetRGB32(s->ViewPort.ColorMap, i, 1, r); q[0] = r[0] >> 24; q[1] = r[1] >> 24; q[2] = r[2] >> 24; Write(f, q, 3); }
    if (d <= 8) for (i = 0; i < d; i++) for (y = 0; y < s->Height; y++) { CopyMem(m->Planes[i] + y * m->BytesPerRow, b, (s->Width + 15) / 16 * 2); Write(f, b, (s->Width + 15) / 16 * 2); }
    Close(f);
}
int main(int n, char **v)
{
    struct MsgPort *p = CreateMsgPort(); int secs, i, k, t; ULONG c0, f0; BPTR f; char *name; LONG got = 0; BOOL done;
    if (n < 4) return 20; IntuitionBase = (void *)OpenLibrary("intuition.library", 39); GfxBase = (void *)OpenLibrary("graphics.library", 39); io = (void *)CreateIORequest(p, sizeof(*io)); if (OpenDevice("input.device", 0, (struct IORequest *)io, 0)) return 20;
    name = v[1]; secs = atoi(v[2]); if ((f = CreateDir("RAM:ap"))) UnLock(f); sprintf(end, "RAM:ap/%s.end", name); DeleteFile(end);
    sprintf(b, "RAM:ap/%s.s", name); f = Open(b, MODE_NEWFILE); FPuts(f, "FailAt 30\nStack 16000\n"); for (i = 3; i < n; i++) FPrintf(f, "%s ", (LONG)v[i]); FPrintf(f, "\nEcho >%s \"$RC\"\n", (LONG)end); Close(f);
    nwas = windows(was); AllocMem(0x7ffffff0, MEMF_ANY); c0 = AvailMem(MEMF_CHIP); f0 = AvailMem(MEMF_FAST);
    { char cmd[120], out[60]; BPTR in = Open("NIL:", MODE_OLDFILE), o; sprintf(out, "RAM:ap/%s.out", name); o = Open(out, MODE_NEWFILE); sprintf(cmd, "Execute RAM:ap/%s.s", name); SystemTags(cmd, SYS_Input, in, SYS_Output, o, SYS_Asynch, TRUE, SYS_UserShell, TRUE, TAG_DONE); }
    for (t = 0; t < secs * 5 && !ended() && !(k = fresh(now)); t++) Delay(10);
    if (!ended()) Delay(100);
    printf("%s:\n", name); k = fresh(now); got = k; Forbid(); Permit(); for (i = 0; i < k; i++) list(now[i]); grab(name);
    for (t = 0; t < 6 && !ended(); t++) {
        k = fresh(now); if (k && (t & 1) == 0 && shut(now[0])) ; else if (k && now[0]->MenuStrip && t < 4) { quitkey(now[0]); strcpy(hit, "Amiga-Q"); } else { struct Task *task = NULL; int z; for (z = 1; z < 40; z++) { struct Process *q; Forbid(); q = FindCliProc(z); if (q && q != (void *)FindTask(0) && q->pr_CLI) { char *c = BADDR(((struct CommandLineInterface *)BADDR(q->pr_CLI))->cli_CommandFile); if (c && c[0] && !strncmp(c + 1, "RAM:ap/", 7)) { Signal((struct Task *)q, SIGBREAKF_CTRL_C); task = (void *)q; } } Permit(); } strcpy(hit, "Ctrl-C"); }
        for (i = 0; i < 15 && !ended() && fresh(now); i++) Delay(10); if (!ended()) Delay(50);
    }
    done = ended(); Delay(50); k = fresh(now); AllocMem(0x7ffffff0, MEMF_ANY);
    printf("  %s%s%s, windows %ld%s, memory chip %ld fast %ld\n", done ? "ended" : "STILL RUNNING", *hit ? " by " : "", hit, got, k ? " STILL OPEN" : "", (long)(c0 - AvailMem(MEMF_CHIP)), (long)(f0 - AvailMem(MEMF_FAST)));
    if (done && (f = Open(end, MODE_OLDFILE))) { memset(b, 0, 20); FGets(f, b, 19); Close(f); printf("  rc %s", b); }
    CloseDevice((struct IORequest *)io); return done ? 0 : 5;
}
