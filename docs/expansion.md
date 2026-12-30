# expansion.library 40.100

Our replacement for 3.1's expansion.library 40.2 and its "diag init": `src/expansion/`. It gives the Zorro boards their addresses, adds
their memory, runs the ROMs on them and keeps the list of devices to boot from. Written from the NDK headers, the public Zorro
documents and tests against the original, which was not disassembled. Three builds of one source:

- `out/expansion-z3.mod` (68020, 4,128 bytes; 3.1: 2,864): A3000 / A4000, with the Zorro III config area and the memory on the motherboard
- `out/expansion.mod` (68000, 3,768 bytes; 3.1: 2,672): A500, A600, A2000. Zorro III boards that answer in the Zorro II area work there too, as with 3.1
- `out/expansion-12.mod` (68020, 4,024 bytes; 3.1: 2,776): A1200, with the memory of a processor card at $08000000

(`okrom.py` finds this module by that name only: it holds two ROMTags.)

## Tests

- `sh tests/busrig.sh`, then `tests/expcmp.py ORIGINAL OURS [SECONDS] [SEED]` (amitools' Python in WSL): both run in a 68k emulator with 4 GB of
  address space (`busrig.c`, `busrig.py`), up to nine random boards of every size and kind, RAM on the motherboard, ROMs on boards, then 25
  random calls. Compared: addresses, ConfigDevs, slot map, memory lists, what the board ROMs are called with, all answers.
  About 11,000 sets of boards and 360,000 calls without a difference other than the ones below.
- `tests/snooptest.py EXPANSION...`: a model of a memory board without a CFGIN wire (GottaGoFastRAM, branch `snoopy`), alone and behind other boards. 3.1 for the A500, A2000 and A1200 finds it, so does ours.
- `tests/boardsuae.py ROM...` (not included, for the author's machines): WinUAE machines with 7 boards each (Zorro II and III memory, graphics, sound, UAE's own board with a
  ROM that boots DH0:), 3.1 against ours. `tests/boards.c` lists what was found: the same.
- `tests/boottest.py`, `tests/extest.py` (Copperline); `tests/a2kuae.py` (not included, for the author's machines): SoftKick, software reset, and back.
- Real A4000 (68060) and A2000 (68030): boards, addresses and memory as under 3.2.3, network and graphics cards, typing, console windows; a KickTag in processor-card and in Zorro III memory kept over a software reset.

KickTags and ColdCapture in expansion memory must survive a software reset: `tests/kickmem.py` checks it; `expcmp.py` now gives half of its machines an old ExecBase.

**Not checked:** boards with a boot ROM on a real machine (SCSI controllers).

## What the tests taught that the documents do not say

- **ExecBase in expansion memory.** exec moves ExecBase into fast RAM. After a software reset that memory is not there until the boards have
  addresses, so exec makes a new ExecBase and leaves the address of the old one in the new one's ChkBase. expansion.library then, after the boards
  and before the first AddMemList: if the old one is good (ChkBase the complement, words from SoftVer to ChkSum add up to $FFFF), clears its
  ColdCapture and calls it (a6 = old ExecBase, back with `jmp (a5)`), then copies KickMemPtr, KickTagPtr, KickCheckSum, the three captures and
  LastAlert[3] to the new one. Without this every reset-proof program in fast RAM is lost.
- The A1200's memory at $08000000: 1 MB steps, up to where nothing is or the start shows up again (mirrors), priority 40.
- After an empty answer 3.1 asks at $E80000 once more before it stops, on machines without Zorro III too. Boards count on it that listen until all others have their address and answer only then. (Told by LIV2.)
- A 64 KB board that cannot be told to go gets $E80000 itself when there is no room: it works, but nothing behind it is found.
- AllocExpansionMem looks at $E9-$EF first and ignores the offset there, then from $20 on with the offset, then $E9-$EF with it.
- The size of a device's name in a DosNode counts the 0 at its end, that of the DOS name does not.
- Without a ConfigDev a BootNode has type 0 and the DOS name as ln_Name: it is mounted, not booted from.
- If DOS runs already, the device goes into its list at once, and ADNF_STARTPROC starts the handler with GetDeviceProc.
- The memory of all boards is added in the order of addresses, after that on the motherboard; neighbours become one piece.

- Zorro III, the write of the address at $44: in WinUAE's own mapping of its boards the ROM's a3 must hold the `ConfigDev`, the emulator writes the address it chose into it; the byte is written before the word, and the address is read back afterwards. Without that, large Zorro III memory stands at a wrong address.

## Where ours differs on purpose

- 3.1 adds memory at an address up to 15 bytes too high (a board's flags get into it) after some boards. Ours starts where the board does.
- No board at address 0, over chip RAM, when Zorro III space is full.
- Zorro III space ends at $FF000000: a board that does not fit is shut up. 3.1 goes on past the end and may hang.
- Sizes marked "reserved" (Zorro III size 7, sub-sizes 14 and 15) give no nonsense: no board at 0, no board of -64 KB.
- AllocExpansionMem(0) gives -1; 3.1 does not come back.
- ADNF_STARTPROC with DOS running: the name goes to GetDeviceProc with the colon it needs. 3.1 leaves it out.
- The caches are cleared after the program from a board's ROM was copied.
