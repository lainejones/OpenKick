/* conspeed: how long console.device takes to write, in a window of its own on the Workbench screen. conspeed [simple] */
#include <exec/exec.h>
#include <intuition/intuition.h>
#include <devices/conunit.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/dos.h>
#include <clib/alib_protos.h>
#include <stdio.h>
#include <string.h>
static struct IOStdReq *io;
static void w(const char *s, long n) { io->io_Command = CMD_WRITE; io->io_Data = (APTR)s; io->io_Length = n; DoIO((APTR)io); }
static long ticks(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static char line[90], page[4000];
int main(int argc, char **argv)
{
    struct Window *win; struct MsgPort *p = CreateMsgPort(); long i, t, n; int simple = argc > 1;
    win = OpenWindowTags(0, WA_Width, 620, WA_Height, 180, WA_Title, (ULONG)"conspeed", simple ? WA_SimpleRefresh : WA_SmartRefresh, TRUE, WA_Activate, TRUE, TAG_DONE);
    if (!win) return 20;
    io = CreateIORequest(p, sizeof(*io)); io->io_Data = win; io->io_Length = sizeof(*win);
    if (OpenDevice("console.device", simple ? 3 : 0, (APTR)io, 0)) return 20;
    for (i = 0; i < 70; i++) line[i] = 'a' + i % 26; line[70] = '\n';
    for (n = i = 0; i < 50; i++) { memcpy(page + n, line, 71); n += 71; }
#define T(name, count, what) t = ticks(); for (i = 0; i < count; i++) { what; } t = ticks() - t; printf("%-34s %5ld in %4ld ticks = %ld per second\n", name, (long)count, t, t ? count * 50 / t : 0); fflush(stdout)
    T("lines of 70, one per write", 400, w(line, 71));
    T("lines of 70, 50 per write", 400 / 50, w(page, n));
    w("\x9bH\x9bJ", 4);
    T("lines without scrolling", 2000, w("\x9bH", 2); w(line, 70));
    T("single characters", 6000, w("x", 1); if (i % 70 == 69) w("\x9bH", 2));
    T("clear the page", 200, w("\x0c", 1));
    T("line feeds in one write", 40, w("\n\n\n\n\n\n\n\n\n\n", 10));
    CloseDevice((APTR)io); CloseWindow(win); return 0;
}
