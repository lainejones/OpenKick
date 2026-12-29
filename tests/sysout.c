/* SPDX-License-Identifier: MPL-2.0 */
/* sysout: what a command started with System() writes, with the caller's output a file, in the order it comes: buffered text and Write() of the caller around it */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dostags.h>
#include <string.h>
static void w(const char *s) { Write(Output(), (APTR)s, strlen(s)); }
int main(void)
{
    BPTR f = Output(), g; UWORD i; static const char *c[] = { "Echo one", "Type T:so", "Status", "List T:so LFORMAT %N", "Version exec.library", "NoSuchCommand" };
    if ((g = Open("T:so", MODE_NEWFILE))) { Write(g, "text of a file\n", 15); Close(g); }
    for (i = 0; i < 6; i++) { LONG e; w("-- Write, "); w(c[i]); w("\n"); e = SystemTags((STRPTR)c[i], TAG_DONE); Printf("error %ld\n", e); Flush(f); }
    for (i = 0; i < 3; i++) { Printf("-- buffered, not flushed, %s\n", (ULONG)c[i]); SystemTags((STRPTR)c[i], TAG_DONE); w("Write after it\n"); }
    for (i = 0; i < 3; i++) { w("-- Execute\n"); Execute((STRPTR)c[i], 0, 0); w("after it\n"); Execute((STRPTR)c[i], 0, f); w("after it, with the output given\n"); }
    if ((g = Open("T:so2", MODE_NEWFILE))) { for (i = 0; i < 3; i++) { SystemTags((STRPTR)c[i], SYS_Output, g, TAG_DONE); Write(g, "between\n", 8); } Close(g); w("-- into another file\n"); SystemTags("Type T:so2", TAG_DONE); }
    w("end\n"); return 0;
}
