/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: the start of the module, and the way in from input.device */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "input.h"
#include <exec/interrupts.h>
#include <exec/libraries.h>
#include <exec/resident.h>
#include <devices/input.h>

extern void i_handler(void); typedef char enough[sizeof(struct IntBase) <= 800 ? 1 : -1];         /* BASESIZE in vectors.c */
struct InputEvent *i_input(register struct InputEvent *list R(a0), IB);

void i_OpenIntuition(IB) { }
void i_Intuition(register struct InputEvent *e R(a0), IB) { i_input(e, ib); }

/* 0: without one of these there is nothing to be done */
APTR i_start(IB)
{
    struct MsgPort *p; struct IOStdReq *r; struct Interrupt *h;
    if (!(ib->gfx = (struct GfxBase *)OpenLibrary("graphics.library", 39)) || !(ib->utility = OpenLibrary("utility.library", 39)) || !(ib->layers = OpenLibrary("layers.library", 39)) || !(ib->keymap = OpenLibrary("keymap.library", 39))) return NULL;
    i_classes(ib); i_screens(ib); ib->pub.LibNode.lib_Revision = 100; i_topaz(ib, ib->prefs.FontHeight); ib->in = AllocMem(sizeof(struct inp), MEMF_PUBLIC | MEMF_CLEAR); h = AllocMem(sizeof(*h), MEMF_PUBLIC | MEMF_CLEAR); if (!ib->in || !h) return NULL;
    i_pinit(ib); h->is_Node.ln_Type = NT_INTERRUPT; h->is_Node.ln_Pri = 50; h->is_Node.ln_Name = "intuition"; h->is_Data = ib; h->is_Code = i_handler;
    if ((p = CreateMsgPort())) { if ((r = CreateIORequest(p, sizeof(*r)))) { if (!OpenDevice("input.device", 0, (struct IORequest *)r, 0)) { r->io_Command = IND_ADDHANDLER; r->io_Data = h; r->io_Length = sizeof(*h); DoIO((struct IORequest *)r); ib->running = TRUE; } /* it stays open */ } } i_repeat(ib); return ib;
}
