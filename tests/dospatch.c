/* SPDX-License-Identifier: MPL-2.0 */
/* dospatch [NAME...]: puts the calls of src/dos that are done into the running dos.library, all or the ones named, and stays. For tests/dostest.py: 3.1 with ours in it */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <stdio.h>
#include <string.h>
#include "../src/dos/dos.h"

const char libname[] = "dos.library";	/* glue.S compares with its address; main() gives it to 3.1's library */
#define CALLS X(FilePart, 0x366) X(PathPart, 0x36c) X(AddPart, 0x372) X(SplitName, 0x19e) X(StrToLong, 0x330) X(ReadItem, 0x32a) X(FindArg, 0x324) \
    X(ReadArgs, 0x31e) X(FreeArgs, 0x35a) X(ParsePattern, 0x348) X(ParsePatternNoCase, 0x3c6) X(MatchPattern, 0x34e) X(MatchPatternNoCase, 0x3cc) \
    X(CompareDates, 0x2e2) X(DateToStr, 0x2e8) X(StrToDate, 0x2ee) X(Fault, 0x1d4) \
    X(IoErr, 0x84) X(SetIoErr, 0x1ce) X(CurrentDir, 0x7e) X(Input, 0x36) X(SelectInput, 0x126) X(Output, 0x3c) X(SelectOutput, 0x12c) \
    X(GetConsoleTask, 0x1fe) X(SetConsoleTask, 0x204) X(GetFileSysTask, 0x20a) X(SetFileSysTask, 0x210) X(GetProgramDir, 0x258) \
    X(SetProgramDir, 0x252) X(GetArgStr, 0x216) X(SetArgStr, 0x21c) X(Cli, 0x1ec) X(CheckSignal, 0x318) X(SetCurrentDirName, 0x22e) \
    X(GetCurrentDirName, 0x234) X(SetProgramName, 0x23a) X(GetProgramName, 0x240) X(SetPrompt, 0x246) X(GetPrompt, 0x24c) X(FindCliProc, 0x222) \
    X(MaxCli, 0x228) X(AllocDosObject, 0xe4) X(FreeDosObject, 0xea) X(AddSegment, 0x306) X(FindSegment, 0x30c) X(RemSegment, 0x312) \
    X(LockDosList, 0x28e) X(AttemptLockDosList, 0x29a) X(UnLockDosList, 0x294) X(NextDosEntry, 0x2b2) X(FindDosEntry, 0x2ac) X(MakeDosEntry, 0x2b8) \
    X(FreeDosEntry, 0x2be) X(AddDosEntry, 0x2a6) X(RemDosEntry, 0x2a0) X(DoPkt, 0xf0) X(SendPkt, 0xf6) X(WaitPkt, 0xfc) X(ReplyPkt, 0x102) \
    X(AbortPkt, 0x108) X(DateStamp, 0xc0) X(Delay, 0xc6) \
    X(Lock, 0x54) X(CreateDir, 0x78) X(DeleteFile, 0x48) X(SetComment, 0xb4) X(Rename, 0x4e) X(MakeLink, 0x1bc) X(Inhibit, 0x2d6) \
    X(AddBuffers, 0x2dc) X(Relabel, 0x2d0) X(Format, 0x2ca) X(IsFileSystem, 0x2c4) X(UnLock, 0x5a) X(DupLock, 0x60) X(Examine, 0x66) X(ExNext, 0x6c) \
    X(Info, 0x72) X(ParentDir, 0xd2) X(SameLock, 0x1a4) X(SameDevice, 0x3d8) X(NameFromLock, 0x192) X(Open, 0x1e) X(OpenFromLock, 0x17a) \
    X(ChangeMode, 0x1c2) X(ReadLink, 0x1b6) X(ExAll, 0x1b0) X(ExAllEnd, 0x3de) X(Read, 0x2a) X(Write, 0x30) X(WaitForChar, 0xcc) X(SetMode, 0x1aa) \
    X(IsInteractive, 0xd8) X(SetFileSize, 0x1c8) X(DupLockFromFH, 0x174) X(ParentOfFH, 0x180) X(ExamineFH, 0x186) X(NameFromFH, 0x198) \
    X(FGetC, 0x132) X(UnGetC, 0x13e) X(FGets, 0x150) X(FRead, 0x144) X(FPutC, 0x138) X(FPuts, 0x156) X(FWrite, 0x14a) X(Flush, 0x168) X(Seek, 0x42) \
    X(Close, 0x24) X(SetVBuf, 0x16e) X(VFPrintf, 0x162) X(VFWritef, 0x15c) X(SetProtection, 0xba) X(SetFileDate, 0x18c) X(SetOwner, 0x3e4) \
    X(SetVar, 0x384) X(GetVar, 0x38a) X(DeleteVar, 0x390) X(FindVar, 0x396) X(AssignLock, 0x264) X(AssignLate, 0x26a) \
    X(AssignPath, 0x270) X(AssignAdd, 0x276) X(RemAssignList, 0x27c) X(GetDeviceProc, 0x282) X(FreeDeviceProc, 0x288) X(DeviceProc, 0xae) X(ErrorReport, 0x1e0) \
    X(LoadSeg, 0x96) X(NewLoadSeg, 0x300) X(UnLoadSeg, 0x9c) X(InternalLoadSeg, 0x2f4) X(InternalUnLoadSeg, 0x2fa) \
    X(CreateNewProc, 0x1f2) X(CreateProc, 0x8a) X(RunCommand, 0x1f8) X(Exit, 0x90) X(SystemTagList, 0x25e) X(Execute, 0xde) X(CliInitNewcli, 0x3a2) X(CliInitRun, 0x3a8) \
    X(MatchFirst, 0x336) X(MatchNext, 0x33c) X(MatchEnd, 0x342) X(StartNotify, 0x378) X(EndNotify, 0x37e) X(LockRecord, 0x10e) X(LockRecords, 0x114) X(UnLockRecord, 0x11a) X(UnLockRecords, 0x120) X(GetText, 0x3d2) \
    X(PrintFault, 0x1da) X(PutStr, 0x3b4) X(WriteChars, 0x3ae) X(VPrintf, 0x3ba)
#define X(n, o) extern void p_##n(void);
CALLS
#undef X

/* 3.1's own calls, those that are not ours yet, get handles from us and give us theirs: so ours look the same, down to the functions in them. FAST as the last word: ours as it will be in the ROM */
struct bufset bufset;
static struct { struct FileHandle h; LONG size; BPTR mem; } sample;
void newhandle(struct FileHandle *f, struct DosLibrary *dos) { *(__typeof__(sample) *)f = sample; }

static BOOL learn(void)
{
    struct FileHandle *f = AllocDosObject(DOS_FILEHANDLE, 0); BPTR h;
    if (!f) return 0;
    sample = *(__typeof__(sample) *)f; FreeDosObject(DOS_FILEHANDLE, f);
    if (!(h = Open("RAM:dospatch.tmp", MODE_NEWFILE))) return 0;
    f = BADDR(h); FPutC(h, 'a'); FPutC(h, 'b'); bufset.func1 = f->fh_Func1; bufset.func2 = f->fh_Func2; bufset.writing = f->fh_Func3;
    Flush(h); Seek(h, 0, OFFSET_BEGINNING); FGetC(h); bufset.reading = f->fh_Func3; Close(h); DeleteFile("RAM:dospatch.tmp");
    if (bufset.fast) sample.size = 1024;
    return bufset.reading != bufset.writing;
}

int main(int argc, char **argv)
{
    static struct { char *name; WORD off; void (*f)(void); } c[] = {
#define X(n, o) { #n, o, p_##n },
        CALLS
        { 0 } };
    struct Process *me = (struct Process *)FindTask(0); int i, k, not = 0;
    if (argc > 1 && !strcmp(argv[argc - 1], "FAST")) { bufset.fast = 1; argc--; }
    if (argc > 1 && !strcmp(argv[1], "NOT")) { not = 1; argv++; argc--; }
    ((struct Library *)DOSBase)->lib_Node.ln_Name = (char *)libname;       /* our calls know the library by the address of its name (glue.S, base) */
    if (!learn()) { printf("cannot see how the handles work\n"); return 20; }
    for (i = 0; c[i].name; i++) {
        for (k = 1; k < argc && strcmp(argv[k], c[i].name); k++) ;
        if (argc > 1 && (k == argc) != not) continue;
        printf("%s was %lx\n", c[i].name, (ULONG)SetFunction((struct Library *)DOSBase, -c[i].off, (APTR)c[i].f));
    }
    if (me->pr_CLI) ((struct CommandLineInterface *)BADDR(me->pr_CLI))->cli_Module = 0;     /* the shell must not unload us */
    return 0;
}
