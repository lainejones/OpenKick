# dos.library

3.1's `dos.library_40.3` is 40 KB with some 160 calls. Ours is made in parts, each compared with the original before the next. **In the ROM of every image**,
52,392 bytes with its relocations against 40,272; workbench.library is packed to make room. For the tests the calls can also be put into a running 3.1 by `out/dospatch`.

Written from the NDK headers, the autodocs and the answers of the original to `tests/doscmp.c`, `tests/dossys.c`, `tests/dosfile.c`, `tests/dosname.c`, `tests/dosload.c`, `tests/dosproc.c`, `tests/dosmatch.c` and `tests/clinit.c`. No disassembly.

| part | state |
|---|---|
| calls that work on text: 18 with the texts themselves, in `src/dos/text.c` | done, same answers as 3.1 |
| process and Shell: 46, in `src/dos/proc.c` and `glue.S` | done, same answers as 3.1 |
| locks and files: 39, in `src/dos/file.c` | done, same packets and answers as 3.1 |
| buffered files: 17, in `src/dos/buffer.c` | done, same answers, fewer packets |
| variables: 4, in `src/dos/var.c` | done, same answers as 3.1 |
| assigns, `GetDeviceProc` and the requesters: 9, in `src/dos/assign.c` | done, same answers as 3.1 |
| loading programs: 5, in `src/dos/load.c` | done, same answers as 3.1 |
| starting them, processes, `System`: 8, in `src/dos/run.c` and `glue.S` | done, same answers as 3.1 |
| `MatchFirst`, notify, record locks: 9, in `src/dos/match.c` | done, same answers, fewer packets |
| `CliInit`, the start of the machine, in `src/dos/cliinit.c` | done, leaves the same state as 3.1 |
| the library's own start (`rt_Init`), handlers that start like BCPL, in `src/dos/start.c` and `entry.S` | done |

## The text calls

`FilePart PathPart AddPart SplitName StrToLong ReadItem FindArg ReadArgs FreeArgs ParsePattern ParsePatternNoCase MatchPattern MatchPatternNoCase
CompareDates DateToStr StrToDate Fault`. 68000 code, 9 KB, no data of its own.

### Kept as 3.1 has it, although the autodocs say something else or nothing

- `FindArg()` takes the template first, whatever the prototype says.
- `ReadItem()` steps back one character at the end of the buffer too: a last word without a line end comes again and again.
- `StrToLong()` stops at 2^28 with an odd value; no digits give -1.
- `~` in a pattern: the rest of the pattern belongs to it. `~a#?` is "not (`a#?`), but `#?` fits further on".
- `'` makes only a special character plain; in front of any other it is itself. `#(~x)` starts no second round from inside the `~`.
- `MatchPattern()` sets `IoErr()` to 0, match or not.
- `DateToStr()` writes `-------` first and goes to 6-Dec-2077; `StrToDate()` takes 1978 to 2045. Day 0 is the day before the first.
- `Fault()` counts a zero for each piece it puts together, so it cuts a few characters early.
- `ReadArgs()`: which error comes first (value missing 117, too many 118, quotes 120), and that blanks stay behind `KEY=` of a `/F`.
- All results are 32 bits wide, also those the headers call `BOOL`.

### Different on purpose

- `StrToDate()` of 3.1 steps over the zero of a text that ends too early (`9`, `21-May`) and reads what lies behind it. Ours says no.
- In the American format 3.1 takes any number from 1000 up as a month (`1992-12-24`). Ours says no.
- `MatchPattern()` does not call itself: a long name against `#(a|b)` needs no more stack than a plain name.
  Very deep brackets stop at `ParsePattern()` in ours (217, "too many levels", somewhere between 49 and 73 with 4 KB); 3.1 takes those, and gives up while matching between 73 and 109.
- `IoErr()` after a `ParsePattern()` that worked is left alone; 3.1 leaves 114 there.

## Process and Shell

`IoErr SetIoErr Input Output SelectInput SelectOutput CurrentDir CheckSignal Cli FindCliProc MaxCli`, `Get`/`Set` of `ConsoleTask FileSysTask ProgramDir ArgStr
CurrentDirName ProgramName Prompt`, `AllocDosObject FreeDosObject`, `AddSegment FindSegment RemSegment`, `LockDosList AttemptLockDosList UnLockDosList
NextDosEntry FindDosEntry MakeDosEntry FreeDosEntry AddDosEntry RemDosEntry`, `DoPkt SendPkt WaitPkt ReplyPkt AbortPkt`, `DateStamp Delay`. 4.5 KB.

### How 3.1 does it, and so do we

- The resident list hangs on `di_NetHand`; `di_ResList` of the header is empty.
- `AllocDosObject(DOS_STDPKT)` gives the packet; the message is in front of it. A Shell's buffers: directory 80, command 104, script 40, prompt 60 bytes;
  names are cut to two less.
- `GetPrompt()` and its like want one byte more than the text and its zero, or `IoErr()` is 120, although all of the text is there.
- `MaxCli()` is one more than the highest number in use.
- A process that a plain task makes has the boot volume's file system in `pr_FileSystemTask`. Classes of datatypes.library make one after a click, and a name without a volume has to end with an error there (`tests/taskproc.py ROM ROM...`).
- `FindSegment()` never finds a use count of 0. `RemSegment()` takes 0 and 1 away. It leaves 202 in `IoErr()` either way.
- `LockDosList()` takes the semaphores in `DosInfo` and does a `Forbid()` as well. The attempts take them exclusively for reading too.
- A new volume may have the name of a device or an assign, and of a volume with another date. Nothing else may have a name that is there, a volume's included.

### Better than 3.1

- `DoPkt()` works from a plain task. 3.1 sends the packet and waits for ever.
- Other packets that come back during a `DoPkt()` are kept and are there afterwards, in order. 3.1 stops.
- `AttemptLockDosList()` that fails for one of several locks gives back those it had. 3.1 keeps them, and the next one who wants them hangs.

## Locks and files

`Lock UnLock DupLock Examine ExNext Info ParentDir SameLock SameDevice NameFromLock CreateDir DeleteFile Rename SetComment SetProtection SetFileDate SetOwner MakeLink ReadLink
Inhibit AddBuffers Relabel Format IsFileSystem ExAll ExAllEnd`, `Open OpenFromLock Close Read Write Seek WaitForChar SetMode IsInteractive SetFileSize ChangeMode DupLockFromFH
ParentOfFH ExamineFH NameFromFH`, `FGetC UnGetC FGets FRead FPutC FPuts FWrite Flush SetVBuf VFPrintf VFWritef VPrintf PutStr WriteChars PrintFault`. 8.5 KB.

These calls are packets to a file system. `tests/dosfile.c` mounts one of its own, `TST:`, that writes down what it gets, so the packets are compared, not only the answers.

### How 3.1 does it, and so do we

- The file system gets the name as the program wrote it, device and all, with the lock of the assign or the current directory.
- Error 205 on an assign with several directories: the next one is tried. Not for `Open()` with `MODE_NEWFILE` and not for `Rename()`.
- Soft links are followed by all calls with a name, but not by `Rename()`.
- A name goes to the file system as a BPTR to a copy on the stack, so that copy has to lie on a long word. gcc does not see to that, and a program may call with its stack 2 bytes beside one
  (compiled C hardly ever does, assembler does): the file system then got an empty name, and nothing could be opened. Names and packets are put on a long word by hand now. `tests/oddstack.c`.
- Under a program's stack there are 8 bytes that nobody uses. The start code of Aztec C writes a mark 4 bytes below its stack, with 3.1 too; what lay there was luck, and here it was once the last instruction of the program itself
  (MIDI preferences: error 80000004). `tests/entrysp.S` shows what a program finds on its stack: the same as with 3.1.
- A process with less than 4000 bytes of stack has 800 more than it reports. PatchRAM starts one with 768, which 3.1's calls just fit in and ours did not.
- A requester for a missing volume needs 2.7 KB of the caller's stack, as with 3.1 (it was 3.1 KB, and the Shell, with 3.2 KB, crashed at `$name` without an `ENV:`; now it has 800 bytes more below the 3200 it reports). `tests/reqstack.c`.
- After a failure `ErrorReport()` may ask for the disk, and the packet is sent again. Not for `SameLock ChangeMode SetFileSize SetMode WaitForChar`.
- A Shell makes handles without a file system, with a command line as the buffer. That buffer is read like any other, never written and never freed.
- `Read()` and `Write()` pass the buffer by. `Seek()` empties it first.
- `*` as a name is the window, as in 3.1: `IsFileSystem("*")` is 0 with error 209, also without a window, and `MatchFirst("*")` gives it as its only entry, unless a file has that name. `Copy * file` depends on it
  (case `programs` in `tests/edittest.py`).
- `ExAll()` and `ExAllEnd()` work with file systems that do not have them, `IsFileSystem()` too (is there a root directory?).
- File systems put BCPL strings in the `FileInfoBlock`; `Examine()` and its like turn them into C strings.

### Better than 3.1

- **Speed.** The buffer has 1024 bytes instead of 196. `FRead()` and `FWrite()` of more than that go straight to and from the program's memory. A console gets several lines in one
  packet. From `RAM:` in the emulated 68030, in KB a second (`tests/dostest.py fspeed`, `PATCH=FAST`):

  | | 3.1 | ours |
  |---|---|---|
  | `FGetC` | 80 | 183 |
  | `FGets`, lines of 40 | 75 | 370 |
  | `FRead`, 16 at a time | 66 | 267 |
  | `FRead`, 4096 at a time | 71 | 3000 |
  | `FPutC` | 77 | 141 |
  | `FPuts`, lines of 40 | 76 | 371 |
  | `FWrite`, 4096 at a time | 73 | 2760 |

- A buffer that cannot be written: `IoErr()` says why, and `Close()` answers 0. 3.1 says all is well.
- A name of more than 254 characters gives error 210. 3.1's `Lock()` takes the first 254, its `Open()` something else altogether.
- A soft link without a device in it starts from the directory the link was found with, not from the current directory.
- `UnGetC()` before the first character or after the end of the file does not write in front of the buffer.
- `ExAll()` with a buffer too small for one entry ends with error 303. 3.1 says "go on", for ever.
- `FGets()` with a size of 0 does nothing. 3.1 reads a line, however long.

### Not finished

- Private functions of file handles (`fh_Func1` to 3 of a new handle) are 3.1's in the patched tests and our own in the ROM; no program is known that calls them.

## Variables, assigns, requesters

`SetVar GetVar DeleteVar FindVar`, `AssignLock AssignLate AssignPath AssignAdd RemAssignList GetDeviceProc FreeDeviceProc DeviceProc ErrorReport`. 6 KB.

### How 3.1 does it, and so do we

- Local variables are sorted by name, letters above 127 first. A node with its name is one `AllocVec()`, the value an `AllocMem()` of `lv_Len`: the end of a process frees them, whoever made them.
- `GetVar()` leaves the whole length in `IoErr()`. A text ends with its first line; with `GVF_BINARY_VAR` all of it comes.
- A global variable is a file, opened with `ENV:` as the current directory. `SetVar()` makes the drawers for a name with slashes. `GVF_SAVE_VAR` counts only with `GVF_GLOBAL_ONLY`.
- A name of an assign has 30 characters at most (error 210). `AssignLock()` with no lock on a name that is not there says yes.
- An assign with a path (`AssignPath()`) is locked anew each time; `DeviceProc()` cannot say so and answers 0. A late one becomes an ordinary assign the first time.
- `NIL:` is no device: 0 and error 218, without a requester. `CONSOLE:` and `PROGDIR:` belong to the process; without one there is a requester for the volume `PROGDIR`.
- A handler is started when it is first asked for: a packet with the whole name, `dn_Startup` and the node. Two programs that ask at the same time get the same one. A handler that
  asks for another one while it starts waits for ever, in 3.1 and in ours.
- `ErrorReport()` hands its requester over line by line, as 3.1 does: format `%s\n%s\n%s` and three texts. AssignWedge reads the volume's name there to add its buttons. `tests/errform.c` writes down the form for all errors; where 3.1 names a unit by the error's number ("in unit 225") ours says "in any drive".
- `ErrorReport()` knows the errors 213, 214, 218, 221, 225, 226, 288 and 296. It asks the file system for the volume (`ACTION_CURRENT_VOLUME`), sends `ACTION_FLUSH` before all but
  the last two, also when `pr_WindowPtr` is -1, and takes "disk inserted" for Retry.

### Better than 3.1

- An assign that leads to itself gives error 217. 3.1 runs out of stack.
- Global variables: a failure to write, close or delete gives 0 and the reason. 3.1 often says yes, or no with error 0. Saved in `ENV:` but not in `ENVARC:` is yes, with the reason in `IoErr()`.
- `GetVar()` with `GVF_DONT_NULL_TERM` answers the number of bytes. 3.1 says one too many, or counts on into what lies behind.
- Two volumes of one name, one of them not in a drive: the other one is taken.
- A drive that no device belongs to is "in any drive", not "in unit 218".
- Speed, calls a second in the emulated 68030 (`tests/dostest.py nspeed`):

  | | 3.1 | ours |
  |---|---|---|
  | FindVar | 1510 | 2800 |
  | FindVar, none | 2830 | 3610 |
  | GetVar | 1420 | 2390 |
  | SetVar | 1370 | 2290 |
  | GetVar global in RAM: | 310 | 390 |
  | SetVar global in RAM: | 340 | 360 |
  | GetDeviceProc here | 9370 | 11440 |
  | GetDeviceProc RAM: | 1420 | 1940 |
  | GetDeviceProc SYS: | 1890 | 2650 |
  | GetDeviceProc NOSUCH: | 730 | 1110 |
  | AssignLock | 1380 | 1400 |
  | Lock T: | 960 | 1060 |

### Not finished

- Handlers really written in BCPL: see "The library's own start".

## Loading and starting programs

`LoadSeg NewLoadSeg UnLoadSeg InternalLoadSeg InternalUnLoadSeg` and `CreateNewProc CreateProc Exit RunCommand SystemTagList Execute CliInitNewcli CliInitRun`.

What a Shell or a program that starts others has to know, found by tests:

- `CliInitRun()`/`CliInitNewcli()` leave the packet's address in `IoErr()` when they worked, the process's address when not. Their answer is a set of flags with bit 31, or a value
  that is not negative: that one must not be 0, or 3.1's Shell never answers the packet and `Run` waits for ever.
- `System()`: an input or output that is not given (`SYS_Input`, `SYS_Output`) is the caller's own; given as 0 it is a new one, `NIL:` and `*`. `*` leads nowhere when the input is `NIL:`. An `NP_WindowPtr` among the tags counts, without one an asynchronous command gets 0, not the caller's -1. `tests/sysio.c`, `sysout.c`, `inherit.c`.
- `System()` and `Execute()` without a command (that is what `Run` does) print `[CLI n]` themselves. The new Shell opens an output `*` of its own; the caller's one stays the caller's.
- The arguments of `RunCommand()` are also put into the buffer of `Input()`. All other fields of a file handle that holds a command text must be 0.
- Every process that ends comes off the list of CLIs. The first Shell has no flags, as in 3.1, and needs care: its entry once pointed into freed memory. `tests/firstcli.c`.
- `EndCLI` ends its Shell by setting `fh_End` of the input to 0: then nothing more is read from that handle, and `RunCommand()` has to leave that 0 alone.
- What a command hangs on `tc_MemEntry` is freed after it. An end of the file that it met is not one for the Shell.
- A file handle of 0 is answered with an error by reading, writing and closing. `WaitForChar()` and `SetMode()` crash 3.1 with it, ours return 0.

Different on purpose:

- A program that crashes gets a requester with its name and the number of the error (Suspend, Reboot), and the rest runs on. 3.1 shows a red alert that stops the machine.
- Damaged program files are refused (errors 235 and 212).
- A command that reads on behind its arguments from a file does not lose the rest of the buffer. From a window the rest of the line goes, as in 3.1.
- `<>file`: what the command prints is written to the file; 3.1 loses it.
- `NP_Error` and `NP_CloseError` work.

The process that runs the first Shell is made by 3.1 before our calls are there, so a crash inside it still ends in 3.1's alert during these tests.

## Walking through drawers, notification, record locks

`MatchFirst MatchNext MatchEnd`, `StartNotify EndNotify`, `LockRecord LockRecords UnLockRecord UnLockRecords`. 3.7 KB.

### How 3.1 does it, and so do we

- An error of `ExNext()` ends its drawer without a word. The next drawer up goes on.
- The path in the buffer: error 303 when the text and one byte for each of its parts do not fit.
- `UnLockRecords()` leaves the `IoErr()` of its last packet.

### Better than 3.1

- Fewer packets: one lock a drawer instead of two, no question whether it is a file system, no second `Examine()`.
- Matches in 4 s in the emulated 68030 (`tests/dostest.py mspeed`), 3.1 and ours: `RAM:s/#?` 86 and 87, `~(#?.info)` 71 and 71, `RAM:s/f10` 477 and 738, `#?7` 80 and 104.
- A drawer that has gone while its parent is walked is stepped over. 3.1 ends the walk.
- The path always ends with a zero, also when it was cut.
- `APF_DODIR` on a file does nothing (3.1 reads what is not there); set before `MatchFirst()` it enters the drawer once.
- After an error `ap_Last` is 0; 3.1 leaves the address of freed memory. A drawer that is not there gives error 205 without the "no memory" flag.
- `StartNotify()` that fails leaves no lock behind. `EndNotify()` counts `nr_MsgCount` down for the messages it takes back.
- 3.1 on a 68000 answers one of the 1190 questions of `mfail` with error 114, "bad template". Nobody else does, nor do we.

## The texts

The call at -978 gives all texts by number: errors from 103 up, those of the Shell, the commands and the requesters from -100 to -162. locale.library puts its own in its place, with the
user's language. So everybody asks through the vector, `Fault()` as well. A code without a text gives 0, -116 an empty one.

## `CliInit()`, the start of the machine

The first Shell calls it, and dos begins with it. In this order: the table of processes, the resident list (`FileHandler`, the handlers for `CON:` and `RAM:`, the Shell under its three
names), the device list, the file system the machine started from, the assigns, ramlib, the other devices with `ADNF_STARTPROC` or without, the window, `S:Startup-Sequence`.

- The library's start leaves the boot device's node in `rn_FileHandlerSegment`, a plain address. expansion.library's list does not have it any more.
- `L FONTS DEVS LIBS S C`: the drawer of that name on the boot disk, or the disk itself. `ENVARC:` is a late assign to `sys:prefs/env-archive`.
- The script is `:S/Startup-Sequence` of the boot disk, not `S:`. Without one `IoErr()` is 205 and the window is the input. After "boot with no startup-sequence" nobody looks for it.
- The boot block of 1.x does not set `EBF_SILENTSTART`: then the window opens at once with a line of text and there is no current directory. The text is ours, not Commodore's.
- A device without a startup message, or without a handler: stays in the list, does not start, does not stop the others. Of two with one name the first counts.

`tests/clinit.py` builds a ROM out of 3.1 with a Shell that writes the state of the system down before and after the call: processes, handles, lists, assigns, windows, 117 lines. 23 cases: missing
drawers, files instead of drawers, boot flags, disks with old and new boot blocks, broken device nodes. All 23 the same on the 68030, 10 of them run on the 68000, the same too. `WHOLE=1` in front takes the ROM with our
whole library: the same 23. That run found a device with nothing to start that put up a requester, and a fail limit of 0 instead of 10 for 3.1's Shell.

`DEVS:system-configuration` (1.x Preferences, 232 bytes) goes to `SetPrefs()` before the first window opens; a shorter file is ignored, of a longer one the first 232 bytes count (`tests/bootprefs.c`).

## The library's own start

`rt_Init`, to which the boot blocks of all disks jump. It does not come back: the task that started the machine ends there, as in 3.1. It makes the library (1044 bytes of vectors) and the root node,
opens utility.library and timer.device, takes the boot node off expansion.library's list and starts the process "Initial CLI" with the Shell's CLI segment.

- Functions of 3.1's that are private and that nobody was seen to call answer 0.
- **A partition mounted later without a file system of its own** (no segment, no handler name, but start-up data) gets the ROM's; 3.1 leaves it unusable.
- **A segment that begins with its own length** wants to be started like a BCPL program: the ROM's file system and `L:Port-Handler` do, although they are not written in it. They get a stack that
  grows upwards, a global vector (150 entries or more, filled from the table at the end of each segment) and the startup packet in D1.
- Such a handler from a disk gets 1200 bytes of stack more than its entry asks for: the functions of our kernel use more than 3.1's. Up to 1.0 `L:Port-Handler` with the usual 600 crashed for `PRT:`
  and for a text as `Startup` (80000008).
- **Commands of 1.x written in BCPL run** (`src/dos/kernel.c`): their global vector has the functions of the old kernel. `tests/bcplunit.c` calls them one by one on both, `tests/bcpltrace.c` shows which
  ones a program uses. A BCPL program is started with `a1` at the lower end of its stack: it grows upwards from there. Not there: coroutines (globals 20, 23 to 27, 112, 127), which no command of 1.0 to 1.3 was
  seen to use. Differences left: `writef` with `%Q`, and what `why` says after some errors. Handlers written in BCPL were not tried. 1.3's Format, Install (also `NOBOOT`,
  `CHECK`), DiskCopy, DiskDoctor, Relabel and Lock give the same texts and, but for the dates, the same disk as with 3.1 (`tests/old13.py`).
- The library's old calls (-30 to -222) give their result in `d1` too, as 3.1's do: programs of 1.x rely on it.
- A handler's process and its startup packet are made in one `Forbid()`: 3.1's ram-handler looks for the packet without waiting.
- File buffers are 1024 bytes (3.1: 196).
- Stacks in the device nodes: `CON:` and `RAW:` 6000 bytes, `RAM:` 4096, so that the handlers need not take a second one.

Checked: in Copperline the ROM instead of the patch, all 134 groups on the 68030 (four of them differ in bytes of memory only: our Shell, and the larger buffer of a file that is still open), 12 on the 68000, the Shell's 126 cases (13 differ, as intended), Workbench, a start from floppy. On a real A4000 (68060, PFS3
disks, network, RTG): up in 14 to 28 s, nine starts of nine; buffered and unbuffered files, errors, variables, assigns, requesters, `MatchFirst`, links, `LoadSeg` with overlays the same as in the
emulator; process groups run to the end and differ only by names and the missing console; `C:` copied to the disk and back, three files compared, equal. **Not checked:** the A2000 and A1200, long use, printing, real 1.x software.

## Not dos.library's

`locale.library`, once `IPrefs` has opened it, puts its own `DateToStr()`, `StrToDate()` and error texts (-978) in the place of dos.library's
(`out/dosvec` shows it). So the tests start without `IPrefs`. The endless loop of `StrToDate()` with a time like `"9:0:39 "` is in `locale.library`, not in the ROM.

### Open in the text calls

- Capital letters are Latin 1. A `locale.library` with another alphabet changes `utility.library`'s `ToUpper()`, which ours does not ask.
- `~(#?.info)` takes about 0.3 ms a name, twice 3.1's.

## Speed

Calls a second, emulated A4000 (68030), test loop included:

| | 3.1 | ours |
|---|---|---|
| `ReadArgs`, 4 options | 940 | 1480 |
| `MatchPattern`, `#?.info` | 6690 | 10830 |
| `MatchPattern`, `~(#?.info)` | 6140 | 3220 |
| `ParsePattern`, `#?.info` | 9360 | 9310 |
| `DateToStr` | 8670 | 6650 |
| `StrToDate` | 1680 | 1800 |
| `AddPart` | 19380 | 16110 |
| `FilePart` | 24680 | 20050 |
| `Fault` | 5060 | 3040 |
| `CreateNewProc` | 300 | 446 |
| `RunCommand` | 2653 | 3758 |
| `System` | 76 | 82 |
| `Execute` | 70 | 80 |

The slower ones cost 0.01 to 0.15 ms more a call. Loading a program takes as long as with 3.1.

Files, in the ROM against 3.1, KB or calls a second (`fspeed`):

| | 3.1 | ours |
|---|---|---|
| `FGetC` | 77 | 170 |
| `FGets` | 75 | 371 |
| `FRead`, 4096 bytes | 71 | 2950 |
| `FPutC` | 78 | 142 |
| `FWrite`, 4096 bytes | 73 | 3470 |
| `Open` and `Close` | 547 | 697 |
| `Lock` and `UnLock` | 638 | 767 |
| `Read`, 16 bytes | 2281 | 2542 |
| `GetVar` | 1420 | 2400 |

## Tests

    make out/doscmp out/dossys out/dosfile out/dosname out/dosload out/dosproc out/dosmatch out/dosours out/dospatch
    python tests/dostest.py ref          3.1 alone, twice; stores its answers
    VAMOS=... python tests/dostext.py    our functions on the PC, ten seconds
    python tests/dostest.py              3.1 with ours put in, in Copperline, a machine for each of 134 groups
    python tests/dostest.py async        packets that come back in the wrong order, ours only
    python tests/dostest.py fspeed       files, KB a second; PATCH=FAST in front: ours as in the ROM
    python tests/dostest.py speed deep   calls a second; a stack of 4 KB

    OURROM=OUR.rom python tests/dostest.py [GROUP...]    the same groups with the library in the ROM, nothing put in
    WHOLE=1 REF=old python tests/shelltest.py 3.1.rom OUR.rom    the Shell's cases, likewise
    tests/dosboot.sh (WSL), python tests/dosboot.py ROM  start from a floppy; what the library's start leaves
    python tests/dos4k.py dosfile buf fmt file error     on a real A4000

    python tests/clinit.py [ref] [CASE]  what `CliInit()` leaves behind; MODEL="A500Plus 68000" in front: the small machine

    DOS=1 python tests/shelltest.py 3.1.rom COPY.rom     the Shell's 126 cases with our calls put in; COPY a copy of 3.1's ROM: 3.1's Shell, or a ROM with ours

The Shell's set found five faults that the groups had missed, all where a window is the input: run it after every change to buffers, `ReadArgs()` or processes.
`PATCH="name name"` puts only those calls in, `PATCH="NOT name name"` all but those; the line in the start script must stay short, or nothing is put in: look at `patch.txt`.

134 groups: fixed questions, random ones with fixed seeds, and `tests/dosshell.txt`, about 70 of 3.1's own commands with all output and return codes.

## Calls without DOSBase in a6

3.1's calls work with anything in a6, and some programs leave ExecBase there. `base` in `src/dos/glue.S` looks at a6 for each call that needs the base: odd, or not our name in it, then the library is looked up;
the caller's a6 comes back unchanged. `LoadSeg`'s inner calls and the CLI's start calls have other registers and are left out. `tests/a6cmp.c`, 48 calls the same as 3.1.
