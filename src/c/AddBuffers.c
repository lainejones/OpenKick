/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("addbuffers", "DRIVE/A,BUFFERS/N")
static LONG start(struct Cmd *b)
{
    LONG n = c_len(STR(0)), r;
    if (!n || STR(0)[n - 1] != ':') { say("Invalid device or volume name '%s'\n", STR(0)); return FAIL; }
    r = AddBuffers(STR(0), b->a[1] ? NUM(1) : 0);
    if (r == DOSTRUE) r = IoErr();               /* file systems since 2.0 give the number there */
    if (r) say("%s has %ld buffers\n", STR(0), r); else { fault(b, NULL); b->err = 0; }
    return 0;
}
