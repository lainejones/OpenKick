/* SPDX-License-Identifier: MPL-2.0 */
/* shleak - runs lines through System() many times and says how much memory each run costs. Run it with 3.1's Shell for comparison: tests/shelltest.py leak ROM ROM */
#include <proto/dos.h>
#include <proto/exec.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <exec/memory.h>
#include <stdio.h>
#include <string.h>
static const char *const PLAIN[] = {
    "Echo a", "Echo `Echo x` b", "nosuch", "Echo >RAM:lk a", "Echo <NIL: >>RAM:nodir/x a", "Echo <NIL: a", "RAM:", "CD RAM:nothere", "CD RAM:l#?", "CD",
    "Set a b", "Set", "SetEnv lkv 1", "GetEnv lkv", "Unset a", "Alias x Echo []", "Unalias x", "Path", "Path RAM: ADD", "Path RESET", "Path C: REMOVE", "Path RAM:nothere ADD",
    "Resident", "Resident lk C:Wait PURE", "Resident lk REMOVE", "Resident lk nothere", "Prompt \"x\"", "Stack", "Why", "Fault 205", "Execute RAM:lks", "RAM:lks2", "Ask x", "Run >NIL: Echo a",
    "Run >NIL: C:Wait 0", "Run >NIL: nosuch", "NewShell >NIL: NIL:", "NewShell CON:0/0/300/60/x RAM:lks4", "C:Wait 0", "Echo $lkv $process", "Echo \"", "Echo a +\nb", "`nosuch`", "S:Startup-Sequence/x", "Execute RAM:lks3",
    "Echo >>RAM:grow 01234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789", 0 };
/* shleak extras: only our Shell knows them */
static const char *const EXTRAS[] = {
    "Echo a && Echo b", "nosuch && Echo b", "nosuch || Echo b", "Echo a ;; nosuch ;; Echo b", "Echo a | Type []", "Type RAM:lks | Sort [] NIL: | Echo x", "nosuch | Echo a", "Echo a | nosuch",
    "Echo a && Execute RAM:lks", "Echo a | Execute RAM:lks", "Execute RAM:lks | Type []", "Echo a >NIL: | Type []", "Echo `Echo x | Type []`", "Echo a && EndCLI && Echo b", "Echo a | EndCLI",
    "Run >NIL: Echo a && Echo b", "Run >NIL: Echo a | Type []", "Ehco", "RAM:nothere/x", "Echo >RAM:nodir/x a", "Execute RAM:lks5", "Execute RAM:lks3", 0 };
static void line(const char *t, BPTR nil)
{
    BPTR in = Open("NIL:", MODE_OLDFILE);
    SystemTags(t, SYS_Input, in, SYS_Output, nil, SYS_UserShell, TRUE, TAG_END);
    Close(in);
}
int main(int argc, char **argv)
{
    const char *const *LINES = argc > 1 ? EXTRAS : PLAIN;
    int i, k; LONG a, m; BPTR nil = Open("NIL:", MODE_NEWFILE), f; const char *s = "Echo >NIL: a\nIf EXISTS RAM:\nSet q 1\nEndIf\nSkip b\nLab b\nFailAt 30\nnosuch >NIL:\nQuit 5\n";
    if ((f = Open("RAM:lks", MODE_NEWFILE))) { Write(f, (APTR)s, strlen(s)); Close(f); }
    if (argc > 1) SetVar("shell", "chain pipe errors", -1, LV_VAR | GVF_LOCAL_ONLY);
    if ((f = Open("RAM:lks5", MODE_NEWFILE))) { FPuts(f, "Echo x && nosuch\nEcho y\n"); Close(f); }
    if ((f = Open("RAM:lks4", MODE_NEWFILE))) { FPuts(f, "Echo x\nEndCLI\n"); Close(f); }
    { BPTR l = CreateDir("RAM:lkd"); if (l) UnLock(l); l = Lock("RAM:lkd", SHARED_LOCK); CurrentDir(l); }       /* so that a lost lock counts */
    if ((f = Open("RAM:lks3", MODE_NEWFILE))) {        /* the same lines in one Shell that goes on */
        FPuts(f, "FailAt 30\n");
        for (i = 0; LINES[i]; i++) if (strcmp(LINES[i], "Echo \"") && strncmp(LINES[i], "Execute", 7) && strcmp(LINES[i], "RAM:lks2") && strncmp(LINES[i], "Echo >>", 7) && strncmp(LINES[i], "Run", 3)) FPrintf(f, "%s\n", (LONG)LINES[i]);
        Close(f);
    }
    if ((f = Open("RAM:lks2", MODE_NEWFILE))) { Write(f, (APTR)s, strlen(s)); Close(f); }
    SetProtection("RAM:lks2", FIBF_SCRIPT);
    setvbuf(stdout, NULL, _IONBF, 0);
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;
    for (i = 0; LINES[i]; i++) {
        for (k = 0; k < 3; k++) line(LINES[i], nil);
        Delay(5); m = AvailMem(MEMF_ANY);
        for (k = 0; k < 10; k++) { line(LINES[i], nil); if (LINES[i][0] == 'R' && LINES[i][1] == 'u') Delay(3); if (!strncmp(LINES[i], "NewShell CON", 12)) Delay(30); }
        Delay(10); a = AvailMem(MEMF_ANY);
        printf("%6ld  %s\n", (m - a) / 10, LINES[i]);
    }
    printf("end\n");
    return 0;
}
