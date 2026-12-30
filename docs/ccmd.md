# The commands of C:

`src/c/`, one file per command, built to `out/c/` (`make out/c`). They belong to OpenBench, the part on disk; nothing of this is in the ROM.
Small, pure, no startup code, one 68000 build. They need dos.library 37 (2.04).

Written from the NDK headers, the autodocs, the AmigaDOS manual and what 3.1's commands answer in the tests below; not from their code.

## Done: 30, 47.7 KB; 3.1's take 48.4 KB

AddBuffers Assign Avail Break ChangeTaskPri Copy Date Delete Dir DiskChange Eval Filenote Info Join List Lock MakeDir MakeLink Protect
Relabel Rename Search SetClock SetDate Sort Status Type Version Wait Which

In use on the A4000 (3.1 side), 3.1's own kept beside them.

Not yet: AddDataTypes BindDrivers ConClip CPU Ed Edit Execute IconX Install IPrefs LoadWB MagTape Mount RemRAD RequestChoice RequestFile SetFont
SetKeyboard SetPatch.

## Better than 3.1 on purpose

What a script can notice is the same as in 3.1: texts, return codes, second results, order of the files. But for these:

| | |
|---|---|
| Join | an output that is one of the inputs is left alone. 3.1 empties it first, and the file is gone |
| Delete ALL | a link to a drawer is deleted, never entered: 3.1's way empties the drawer behind it |
| Info | right sizes above 4 GB (3.1: `-165824K`), also with blocks of 64 KB (network volumes) and beyond 4 TB (`103T`), disks of other file systems, and a disk that says it has 0 blocks does no harm (3.1 stands still) |
| Rename | no lock is left behind when it fails (3.1: the drawer cannot be deleted until the next start) |
| Copy | `NIL:` works; a copy that breaks off (disk full, Ctrl-C) is deleted; the whole name in messages; 20 when the input's volume is not there |
| Sort | equal lines stay in their order |
| Dir | drawers are sorted too |
| List | a wrong SINCE or UPTO is really ignored, as the message says; a wrong pattern is told; a file of 00:00 is one of today |
| Eval | `%x` and `%o` without a number of digits show all of them |
| Wait | Ctrl-C counts at once |
| Assign | the lists are written when the system's device list is free again: a window that is held does not stop other programs |

## Tests

`python tests/ctest.py`: all cases on 3.1's ROM, once with 3.1's commands and once with ours, compared line by line (`tests/ccmd/cases/`, intended differences in
`tests/ccmd/intended.txt`). `ROM=`, `MODEL="A500Plus 68000"`: other ROMs and machines. It refuses to run when a command is not built, because 3.1's would run in its place.
The case `leak` runs all commands three times and says how much memory is gone: ours 0 bytes, 3.1's about 80 a round.
`tests/creal.py` (not included, for the author's machines): ours (in `RAM:oc`) against those in `C:` on a real Amiga and its real disks. C: is not changed.

Run: 3.1's ROM and ours on a 68040, 3.1's ROM on a 68000 (emulated, 44 cases; no difference but the intended ones), and the A4000 (68060, 46 questions).
On the 68000 3.1's own Copy never came back from a buffer larger than the memory (`copy2`, big files), so there is nothing to compare with from there on.
Not tried: a disk that breaks while it is written to, other languages than English, an A500 with one floppy.

`tests/fakevol.c` plays disks of all sizes and states for `Info`.
