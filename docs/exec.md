# exec.library

`src/exec`, in every image. Written from the RKRMs, the NDK's include files and autodocs, and from watching 3.1's exec from outside: calls with chosen
arguments and what they leave in memory (`tests/execapi.c`). No code of 3.1 was taken over.

| File | |
|---|---|
| `entry.S` | the ROM's first bytes, reset, processor type, exception vectors, interrupts, task switch, caches, lists, `CopyMem` |
| `fast.S` | what everything goes through all the time: memory, signals, messages, semaphores that are free, `OpenLibrary` |
| `exec.c` | the rest |

17 KB. The build uses `-fno-delete-null-pointer-checks` (gcc makes a trap of reading address 0 otherwise) and `-fno-ivopts`.

## The start

1. The ROM's sum. Wrong: a coloured screen, and once more.
2. A ROM at $F00000 that starts with $1111 (accelerators) goes first and comes back through a5.
3. Is there an ExecBase from before the reset that is right (ChkBase, ChkSum)? Then its memory, captures and KickTags count again.
4. Processor and FPU. A 68060's FPU stays off until `ok060.library` switches it on, as with 3.1.
5. Chip RAM and the memory behind it, ExecBase, its functions, the residents.
6. After the first `InitCode()`, a task is what goes on.

`SoftKick` knows two places in here by their words: the ten of the restart (`again`) and the ten that call the ROM at $F00000, and the four writes to ITT0 to DTT1. They must stay.
`ok060.library` relies on what `Switch()` leaves on the stack: PC, SR, d0 to a6, 66 bytes. That must stay, too.

## Freezer cartridges

An Action Replay Mk II or III takes the processor at the first write to chip RAM after a reset and looks at the address behind that instruction. Only the one it knows is a start; with any other it thinks its button was
pressed and waits in its menu. It knows $FC0144 (Kickstart 1.3, all versions) and, from version 3.17 of the Mk III, $F80160 (2.04). Ours writes the first long word from there (`.org 0x15E` in `entry.S`), so a Mk III 3.17
starts as with 2.04. 3.1's own first write comes from elsewhere. Earlier versions of the cartridge know 1.3 only: they stop in their menu with every later Kickstart.

`tests/artest.py CARTRIDGE.rom ROM...` and `tests/uaedbg.py` (WinUAE's debugger port): start, reset, button, `X` back to the Workbench, in an A500 with a 68000. 3.1 needs WinUAE's change of the cartridge for the start. Not tried on a real cartridge.

## The first starts on real machines

Fine in every emulator, and at first no start on real machines. What only those have:

1. An accelerator's ROM at $F00000 (a TF4060's) uses d5, where the ROM's sum was. The sum is looked at before that ROM is called now.
2. $E00000 was read to see whether there is an extended ROM: a bus error. `x_peek()` takes it as a no.
3. Gary's timeout register, $DE0000: expansion.library sets it to "bus error" after the search for memory, as 3.1 does, and that outlives a reset. The next search for Zorro III boards ended there. Exec sets it back first of all.

4. A start after 3.2.3 without a power cycle: the vectors 48 to 63 (FPU, MMU) were still those of its exec, `ok060.library` kept them as "the ones before" and handed a program's divide by zero to the middle of our
   ROM. Exec sets 2 to 63 now, not 2 to 47. `tests/vecs.c` shows them.

5. ExecBase, the interrupt stack and the lists were asked for as `MEMF_LOCAL`: chip RAM wherever the fast RAM is on a Zorro board (A2000, CD32 with a TF330, many A1200s). Everything worked, but an interrupt
   on the CD32 was served after 39 us at best instead of 22, 173 at most, and SLIP at 115200 lost bytes: uploads were cut off. The best memory there is now, as with 3.1: 21 us, at most 71.
6. `ReadGayle()` took what floats on an A2000's bus for a Gayle, and `CC0:` was there. Only $D0 (A600) and $D1 (A1200) count now: a real A2000 and the CD32 with a TF330 give a steady $DF, and no register there keeps what is written (`tests/gayle.c`).

7. A machine whose own ROM is 1 MB: under SoftKick its upper half at $E00000 is still that of the other Kickstart, 3.2.3 for example, with `workbench.library` 47.42. The higher version won, as in 3.1, and that one ran in place of ours. A module at $E00000
   is added now, but takes the place of none of ours (`tests/extrom.py`). The CD32's extended ROM has no name in common with ours.

Found with an exec built with `-DBUSDUMP`: in place of an alert it writes the registers, the stack and ExecBase to COLOR00, one byte after the other with its number, and a Pi on the accelerator's JTAG port reads them from
the processor's bus (`tests/busdump.py`).

## Other than 3.1

| | 3.1 | here |
|---|---|---|
| lib_Sum | adds up differently | right for `SumLibrary()`, another number |
| tc_TDNestCnt of a waiting task | 0 | -1 |
| `Procure()`: shared, then two exclusive bids of one task | grants both at once, nest 3 | one after the other |
| `CreatePool()` puddles | 40 bytes more than asked for | 32 more |
| node types of `AddLibrary()` and the like | | not touched, as in 3.1 |
| `AllocMem()` pieces from the end (`MEMF_REVERSE`) | | the same |
| `ObtainQuickVector()` | 0 | 0 |

In no include file, but in use: a port whose `mp_Flags` are 3 has a function in `mp_SigTask`. `PutMsg()` and `ReplyMsg()` call it at once, interrupts off, a1 = the port. The CD32's
`cdfs.library` hangs without it.

A pool keeps its last empty puddle, like 3.1's: giving it back each time made `AllocPooled()` ten times as slow.

## Alerts

Text, places, colours and the frame that comes and goes every 64 frames are 3.1's. One that is not fatal goes away after 560 frames. After a fatal one the machine resets and shows it then.

## Speed

`tests/execspeed.c`, `python tests/execspeed.py 3.1.rom OURS.rom CPU...`, Copperline, us:

| | 68030 3.1 | ours | 68000 3.1 | ours |
|---|---|---|---|---|
| AllocMem 100 and FreeMem | 68 | 83 | 442 | 542 |
| AllocMem 4096 cleared and FreeMem | 593 | 518 | 3441 | 3271 |
| AllocPooled and FreePooled | 39 | 40 | 240 | 241 |
| two task switches | 126 | 137 | 658 | 693 |
| ObtainSemaphore and ReleaseSemaphore | 14 | 15 | 86 | 96 |
| PutMsg and GetMsg | 27 | 17 | 164 | 135 |
| OpenLibrary and CloseLibrary | 70 | 93 | 394 | 527 |
| CopyMem 4000 | 685 | 666 | 3167 | 2953 |
| CopyMem 4000 from an odd address | 2144 | 666 | 13729 | 14018 |

## Tests

All in Copperline unless it says otherwise.

- `python tests/execcmp.py 3.1.rom OURS.rom CPU...`: 526 lines in seven groups, 68000, 68020, 68030, 68040: only the differences above.
- `tests/execstate.py`: ExecBase, lists and memory after the start.
- `tests/boottest.py` for all machines; `tests/cd32test.py`; `tests/kickmem.py`: a KickTag survives the reset in Zorro II, Zorro III, motherboard and chip RAM.
- `tests/devspeed.c` found what the comparisons had missed: `AllocMem()` refused sizes that are a multiple of 65,536, because only the lower half was tested for 0. `tests/execapi.c` asks for such sizes now.
- `tests/softtest.py` and `tests/softmodels.py`: SoftKick with these images, 68030, 68040 and 68060.
- `out/sptest any`, 68030 and 68040: FPU registers of four tasks at once, as with 3.1. `out/irqlat t`: interrupts are off 3 us longer than with 3.1 (68030).
- Not yet: real machines.

## Seeing the first fault on a machine that goes silent

Built with `-DTRAPSHOW`, exec does not go on after a fault in supervisor mode or a `FreeMem()` of nobody's memory, but writes registers, stack and the code around the place to COLOR00, for ever: `$C0nn` and `$C1nn` in the upper word say which word it is. A logic analyser or, on a TF4060, `tests/busseq.py` (not included, for the author's machines) reads them. Coloured stripes on the screen are the sign that it has caught something. Not for normal images.

`CloseDevice()` leaves `io_Device` and `io_Unit` as the device left them; some of 3.1's devices write 0 there, some -1, and ours the same as each of them.

## What programs take for granted, 2

- An interrupt server may come back with another a6 (3.1 loads ExecBase again before it leaves the interrupt; ours does so now, `_x_exitintr`).
- The first copper list lies at $420. Programs that switch the display off with `LoadView(NULL)`, load themselves from $1000 on and leave the system's list running
  overwrote ours, which was higher up. `x_init()` keeps 256 bytes at the lowest address for it, `first()` in `src/graphics/start.c` finds them by a mark.
- A small machine: `scsi.device` ends itself when no drive is there and gives 35 KB back (IDESCSI, `GIVEBACK=1`).
- A recoverable `Alert()` comes back, with every register that has to be kept: `tests/alertret.py ROM...`. Up to 1.0.1 it crashed the caller, a5 was lost (issue 3).
- A KickTag in the lowest chip memory (the driver of the ICD Advantage 2000 has one) does not survive a reset, with 3.1 neither: both write there first. `SumKickData()` must get past such a damaged list:
  an odd link stopped a 68000 for good.

`tests/a6test.py ROM` checks the first (and the same for dos.library).

- Registers after a call. d1, a0 and a1 are free by the rules, and still there are games that go on using them, because 3.1 happens to leave them alone. One puts the old interrupt into the structure at a1 right behind
  `SetIntVector()`; with another a1 the sound interrupt jumped into data. Calls written in C go through `keep` in `entry.S`: d1, a0 and a1 come back as they were.
- The flags after a call. A program that branches right behind `AllocMem()` without testing d0 works with 3.1, where the last instruction before the RTS happens to be about d0. Now ours tell about d0, too.

`tests/regtest.py ROM` makes about 250 calls to exec, dos, graphics and intuition on 3.1 and on ours and names each register and flag that 3.1 leaves intact and ours does not. Left as they are: d1 after a `Wait()` whose signal was there
already, a1 after `FPutC()`, d1 after `UnLock(0)`.

## MOVE from SR in programs

A 68000 lets every program read the status register, the later processors stop it with a privilege violation, and many old programs do it. With 3.1 they need a patch such as Decigel. Ours does the
instruction for the program and goes on, on every processor from the 68010 on; the upper byte is the real one. Only if the task has no trap handler of its own (exec's or DOS's), and not for the form with an index
register. Nothing in the program is changed. `python tests/srtest.py ROM A500ROM`: 68000, 68010, 68030 and 68040; a real 68060 as well.
