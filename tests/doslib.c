/* SPDX-License-Identifier: MPL-2.0 */
/* doslib - what dos.library's start leaves: the library, the time request, a new file handle, the port of tests/bootdos.S */
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
int main(void)
{
    struct Library *l = (struct Library *)DOSBase; struct DosLibrary *d = (struct DosLibrary *)DOSBase; struct MsgPort *p; LONG i, *q; BPTR h; struct Task *t;
    printf("%s %d.%d neg %d pos %d flags %x pri %d type %d open %d id %s", l->lib_Node.ln_Name, l->lib_Version, l->lib_Revision, l->lib_NegSize, l->lib_PosSize, l->lib_Flags, l->lib_Node.ln_Pri, l->lib_Node.ln_Type, l->lib_OpenCnt, (char *)l->lib_IdString);
    printf("\ntime: device %s unit %ld port %lx length %d err %d\n", d->dl_TimeReq->tr_node.io_Device->dd_Library.lib_Node.ln_Name, *(ULONG *)&d->dl_TimeReq->tr_node.io_Unit, (ULONG)d->dl_TimeReq->tr_node.io_Message.mn_ReplyPort, d->dl_TimeReq->tr_node.io_Message.mn_Length, d->dl_TimeReq->tr_node.io_Error);
    if (d->dl_Errors) { printf("errors:"); for (i = 0, q = (LONG *)d->dl_Errors; i < 6; i++) printf(" %lx", q[i]); printf("\n"); }
    q = AllocDosObject(DOS_FILEHANDLE, 0); printf("handle:"); for (i = 0; i < 13; i++) printf(" %lx", q[i]); printf("\n"); FreeDosObject(DOS_FILEHANDLE, q);
    h = Open("RAM:x", MODE_NEWFILE); FPutC(h, 'a'); q = BADDR(h); printf("written:"); for (i = 0; i < 13; i++) printf(" %lx", q[i]); printf("\n"); Close(h);
    printf("global vector:"); for (i = -2, q = d->dl_GV; i < 4; i++) printf(" %lx", q[i]); printf("\n");
    Forbid(); p = FindPort("dosinit"); Permit(); if (p) printf("rt_Init came back: %d with %lx, task '%s'\n", p->mp_Node.ln_Pri, ((ULONG *)p)[14], FindTask("exec.library") ? "still there" : "gone");
    Forbid(); for (t = (struct Task *)SysBase->TaskWait.lh_Head; t->tc_Node.ln_Succ; t = (struct Task *)t->tc_Node.ln_Succ) { char *n = t->tc_Node.ln_Name; Permit(); printf("task '%s'\n", n ? n : "-"); Forbid(); } Permit();
    return 0;
}
