# okmmu.library 1.5 - OpenKick's MMU library

8 KB, `src/mmu`, interface in `include/okmmu.h`. For the 68030, 68040 and 68060. It opens on a
68020 or a CPU without an MMU too and says so; on a 68000/68010 it does not open. It is written from
the NDK and Motorola's manuals. It is a disk library for now: `MODULE Libs/okmmu.library` in the boot
list, or `LIBS:`. The ROM has 3,224 bytes left.

| Offset | Call | |
|---|---|---|
| -30 | `MMUInfo()` | CPU, FPU, is there an MMU, who has it, size of the tables |
| -36 | `MMUGetMap(va a0, &phys a1)` | mode and physical address; reads somebody else's tables too. While ours are not in use: what they would give |
| -42 | `MMUSetMap(va a0, phys a1, len d0, mode d1)` | whole 4 KB pages: cache mode, write protected, invalid, blank, moved |
| -48 | `MMUEnable()` | |
| -54 | `MMUDisable()` | back to exactly what was there before |
| -60 | `MMURomToFast(on d0)` | the ROM at $F80000 from fast RAM, write protected |
| -66 | `MMUCopyback()` | 1.2: fast RAM is written back later (68040, 68060), until the reset |

- **Opening it changes nothing.** It builds the tables, tries them for a moment with interrupts off (a
  68EC030 accepts the MMU instructions but does not translate) and puts the old state back.
- **If somebody else has the MMU** (68040.library, 68060.library, Enforcer) it builds nothing and every
  change is refused with `OKE_FOREIGN`.
- `OKE_UNSAFE`: a change that would take the ground from under exec, the vectors, the ROM or the
  library itself is refused.
- One layout for all CPUs: 7 + 7 + 6 bits. 204 KB of tables at most in the emulated machines on the
  68040/060 (it grows with RAM and boards: 1 KB per MB), 68 KB on the 68030, which can describe large areas in one entry.
- Defaults: chip RAM, hardware and boards not cached; fast RAM and ROM cached, **write-through**.
  Copyback (`OKM_COPYBACK`, `MMUCopyback`) is a choice, not the default: a driver that does DMA without calling
  `CachePreDMA`/`CachePostDMA` would miss what is still in the cache.
- **`MMUEnable` also switches the 68060's fast modes on**: superscalar dispatch (PCR bit 0), store buffer and branch cache
  (CACR bits 29 and 23). Up to revision 5 PCR bit 5 goes with it: Motorola's errata I14 and I15 (wrong data after a store and a load of
  the same address). `MMUDisable` puts them back.
- 3.1's `CacheControl()` is made for the 68040 and clears those two CACR bits at every call. The library puts its own in
  front of it (SetFunction, for good), which sets them again; the branch cache only while the code cache is on.
- Never from copyback to written through without a push in between (erratum S1): `MMUSetMap` pushes the cache first, and there is no call to
  take `MMUCopyback` back.
- On a 68040/060, addresses with neither RAM, ROM nor a board lead to a blank page. Memory or boards added later
  need an `MMUSetMap`.
- The ROM from fast RAM costs 512 KB. In the boot list: `WAIT OkMMU ON ROM COPYBACK`. On a real A4000 (68060) xSysInfo then reads the ROM at 46 MB/s instead of 9.7; the
  start takes as long as without. It must come before a program opens `mmu.library`: that takes the MMU over, keeps the mapping, and `OkMMU` is refused from then on.
- The `smash` tool (KickSmash) works with the ROM mapped.

SoftKick (`softkick.md`): from 1.4 its tables count as "off" and ours show its image too.

**Restart by software (1.5):** exec's `ColdReboot` ends in RESET and a jump into the ROM. With our tables on, RESET takes away the RAM the
tables are in (memory on an accelerator or a board), the processor finds no way to its next instruction, and the machine hangs. So
`MMUEnable` puts a routine in front of `ColdReboot` that writes the caches back and switches the MMU off first. Up to 1.4 every
restart from a real ROM hung on a 68030; under SoftKick it did not show, because that has a restart code of its own.

Not there yet: 68851, the `mmu.library` interface of other tools.

## CachePreDMA and CachePostDMA (1.3)

`MMUEnable` puts our own in front of exec's (SetFunction, for good); without our tables they go straight on to exec's. They take no
memory and no semaphore, so interrupts may call them.

- **Before:** the physical address, and how far the memory goes on in one piece (moved pages!). On a 68040/060 what is still in the cache is
  written out: line by line below 4 KB, else the whole cache.
- **A buffer that begins or ends inside a 16 byte cache line shares it with other data.** If the CPU writes next to the buffer during the
  transfer, the line comes back to life and overwrites what the device wrote. So the page of such an end is not cached
  until `CachePostDMA`; `MMUGetMap` then says `OKM_NOCACHE_NS`. Only for copyback pages and transfers into memory.
- Up to 64 such transfers at a time are remembered. Beyond that the page stays not cached (slow, never wrong) until an `MMUSetMap`.
- **After:** the CPU forgets what it read too early. The 68030, which always writes through, needs only this.
- `DMA_ReadFromRAM` must be the same in both calls, as exec's autodoc has it. A driver that never calls `CachePostDMA` leaves its page slow.

3.1's own calls with our copyback tables, on the A4000: **5,054 wrong bytes in 200 transfers** into memory, and moved pages get the wrong address. With
1.3: none. Both calls together, 1.3 against exec's: 512 bytes 60 us (20), 516 bytes 124 us (24), 64 KB 172 us (24).

`tests/dmatest.c` plays the device itself (`dmahw.S`): it reads and writes memory with the data cache switched off but not emptied, so
the cache knows nothing of it, as with a card on the bus. It first shows that this does damage without the calls. `python tests/dmatest.py ROM`
(Copperline: the bookkeeping only, it has no data cache), `dmatest.py uae ROM` + `run_gui_test` + `dmatest.py show`, and
`DH0:OpenKick/New/dmatest okmmu.library keep` on the A4000.

| | cache visible | 1.3 | exec's own (library 1.2) |
|---|---|---|---|
| A4000, 68060 rev 5 | yes | 28 of 28 | 18 of 27 (one check fewer then) |
| WinUAE 68040 | yes | 28 of 29 | 20 of 29 |
| WinUAE 68060 | yes | 28 of 29 | not run |
| WinUAE 68030 | **no** | 23 of 23 | 20 of 23 |
| Copperline 030, 040, 060 | no | all | - |

The one failure is WinUAE's: writing a byte through, it writes the whole longword with old neighbours (`dcache040_push_line`). With
whole longwords it passes, and so does the real chip with single bytes. WinUAE shows its data cache only with `cpu_data_cache=true`,
`uaeboard=full+indirect`, and once the cache is on (3.1 leaves that to SetPatch).

**The A2000's 68030** runs 3.2.3, whose `mmu.library` owns the MMU. `tests/borrow030.c` checks that the machine is the same without
translation, switches the MMU off, runs the tests and gives the registers back (`python tests/a2k030.py look|run`). In Copperline with
3.2.3, mmu.library 46.21 and MuFastRom everything passes. **On a real A2000 (68030, no FPU, mmu.library 47.11):** dmatest 25 of 25 with the
cache visible, mmutest 67 of 67, same registers afterwards. Without the calls 1,438 bytes were wrong in 50 small transfers, with them none in 500.
The 68030's cache is 256 bytes: only small buffers, compared with chip RAM, show old data (`little()` in dmatest.c, added for this).
Both calls together: 512 bytes 88 us, 64 KB 376 us.

**Not tested:** a real DMA card, a real 68040.

# FPU: what is there and what is missing (measured)

- Task switches keep all FPU registers (four tasks, 5 seconds: 68020/030 with 68881/2, 68040, and the real 68060 with 68060.library).
- **3.1 switches the 68060's FPU off** (PCR bit 1) and does not set its AttnFlags. A CPU library has to turn it on.
- **A 68040 lacks 27 of the 41 FPU instructions tested** (sin, exp, log, fint, fmovecr ...). WinUAE leaves them out like the real
  chip; Copperline 1.1.0 has them all, so it cannot test this. The 68060 gets them from
  `ok060.library` (`cpu060.md`), the 68040 from `ok040.library` (`cpu040.md`).
- **The A4000's 3.1 ROM has a broken mathieeesingbas.library 40.4.** Without a 68881/68882 in AttnFlags
  `IEEESPMul` and `IEEESPDiv` jump into a table of numbers and crash, and with them nearly all of
  `mathieeesingtrans`. Same in the original ROM and in Cloanto's A4000 ROM; the 40.63 ROM for the A500/600/2000 has
  the two routines, 45.x and later too. Double precision works on every CPU. The library
  chooses its routines at the boot, before a 68040.library sets the 68881's flags, so that does not help. **Fixed in our ROM: `singbas.md`.**
- With a 68881/2: 36 functions at 12 inputs are right to the last place or one off, except `pow` (up to 66).

## The support packages

Motorola's 68040 FPSP and 68060SP may be used, changed and passed on as long as the whole notice stays and changes are
marked. That is no named licence and does not say how it goes with the GPL: like PFS3, they stay modules
of their own. The 68060 needs `isp` (integer, about 7 KB) and `fpsp` (about 60 KB): on disk, not in the ROM.

# On a real A4000 (68060 rev 5)

- From the boot list before SetPatch: 54 checks passed, 476 KB of tables. Reading 2 MB of ROM takes
  15 ticks, from fast RAM 9.
- After 68060.library the library sees that the MMU is taken and changes nothing.

## Instead of 68060.library, with PrismD

PrismD without 68060-emulated instructions, OpenKick 3.1, Workbench 800x600 16 bit on a ZZ9000:

| Boot | Up after | Drawing checks | Alpha blending, 16 bit |
|---|---|---|---|
| SetPatch + 68060.library, then PrismD | 13 s | all pass | 157 Kpix/s |
| PrismD first, then SetPatch + 68060.library | 20 s | all pass | not measured |
| no CPU library at all | 76 s | pentest: 6 wrong | 70 |
| `OkMMU ON`, okmmu.library 1.1 | 14 s | all pass | 68 |
| `OkMMU ON`, okmmu.library 1.2 | 13 s | all pass | 122 |
| **`OkMMU ON COPYBACK`** | 20-23 s | all pass | 158 |

- With no CPU library nobody marks the boards as not cached. The CPU reads old data after the card has drawn, and
  the network (its buffers are on the card) loses packets: a 290 KB upload broke off twice. With okmmu.library it took 0.5 s.
  That it is the cache is concluded from this, not measured by itself.
- Checks: pentest, cliptest and alphabench's checksums everywhere but the second row (there pentest, cliptest, cgxtest). cgxtest
  has a 64-bit DIVU.L itself; it passes since ok060.library is there. Six starts out of six came up with `OkMMU ON`.
- `OkMMU [ON|OFF|ROM]` (`src/mmu/okmmu_cmd.c`) switches our tables on from the boot list.
- `tests/cpuregs.c` shows and sets PCR and CACR and times loops (1/50 s, less is faster):

  | | calc | jumps | read 4 KB | read 1 MB | write 4 KB | write 1 MB | store + load |
  |---|---|---|---|---|---|---|---|
  | 1.1 | 78 | 140 | 27 | 28 | 58 | 54 | 135 |
  | 1.2 | 32 | 122 | 11 | 15 | 27 | 20 | 59 |
  | 1.2 copyback | 32 | 122 | 11 | 15 | 9 | 21 | 58 |
  | 68060.library 47.2 | 32 | 122 | 11 | 15 | 9 | 21 | 59 |

- With copyback: mmutest 75 of 75, two 4 MB files right after a restart, 7 starts out of 7.
- That was without FPU and without emulation of missing instructions. Both come with ok060.library: `cpu060.md`.
- mmutest leaves the MMU as it found it. With the tables off a graphics card is cached and a network on it stops.

# Tests

- `python tests/cputest.py ROM [MACHINE ...]`: eleven CPU types in Copperline at once, about 25 s. With the original ROM the
  machines without a 68881/2 report the math fault above.
- `python tests/mmuuae.py ROM`, then `run_gui_test` for "OpenKick 030mmu / 040mmu / 060mmu" (volume DH1, settle 32 s),
  then `mmuuae.py show`.
- `mmutest` (in the machine): 67 to 76 checks (the emulators do not keep PCR bit 5: a note); it lets pages fault on purpose and compares 300 random changes with a list.
- WinUAE has no 68030 data cache: a real A2000 has to confirm the 68030.
