/* SPDX-License-Identifier: MPL-2.0 */
/* lastalert - the guru exec remembered across the last restart (ExecBase->LastAlert), and what is patched in intuition/layers */
#include <exec/execbase.h>
#include <exec/tasks.h>
#include <proto/exec.h>
#include <stdio.h>

int main(void)
{
    struct ExecBase *e = *(struct ExecBase **)4;

    printf("last alert %08lx task/address %08lx %08lx %08lx\n", e->LastAlert[0], e->LastAlert[1], e->LastAlert[2], e->LastAlert[3]);
    return 0;
}
