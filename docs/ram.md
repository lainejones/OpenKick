# RAM: handler (ram-handler 40.100)

Our replacement for 3.1's ram-handler 39.4: `src/ram/`. Written from the NDK headers, the public packet documents and tests against the
original, which was not disassembled. One 68000 build for every machine: `out/ram.mod`, 8.7 KB against 9.4. The A4000, A2000 and A1200 ROMs hold
the same original, so ours goes into all three images: `--swap ram-handler=out/ram.mod`.

## Inside

- An entry has a hash of its name (folded with utility.library's `ToUpper` at the start, as the original folds: with 3.2's utility the multiply and divide signs ($D7, $F7) are two
  characters, with 3.1's one). Files are chains of pieces that grow with the file; an open file knows its piece.
- `ExNext` goes on from a number that only rises, so an entry deleted or renamed meanwhile does no harm.
- It needs a stack of 4 KB. OpenKick's dos gives it that much; 3.1's node for RAM: gives 1200 bytes, then it takes one of its own.
- `LockRecord` with a timeout waits in a list, timer.device wakes it.

## Tests

- `tests/ramcmp.c ORIGINAL OURS ROUNDS SEED SUFFIX MODE SKIP`: starts two handlers from their module files as `OLDR:` and `NEWR:`, sends both the same packets and
  compares results, error numbers, FileInfoBlocks and data: about 3,000 fixed cases, then random ones. After every packet it checks exec's list of free memory.
  `tests/ram4k.py` (not included, for the author's machines) runs the fixed cases on the A4000 (6 s), `tests/ramtest.py` runs it in Copperline (slow: minutes for thousands of random steps).
- `tests/rammisc.c MODULE NAME [full]`: notify messages, waiting record locks, deleting while listing, ExAll patterns, big files, memory full, speed.
- `tests/ramseeds.py FIRST PER STEPS`: many short random runs in 8 emulators, goes on with the next seed when 3.1's handler has brought the machine down
  (`SKIP=35`, the default, leaves out what does it). `ramtest.py` says when a machine started more than once: only what ran since then was compared.
- **Random packets against the original only in an emulator.** It brings the machine down (below); `tests/ramhunt.py` (not included, for the author's machines) finds the step.

Result: 3,025 fixed cases on the A4000 and 336 random runs (about 250,000 steps, `ramseeds.py 300` and `1000 18`) in Copperline,
no difference. Opening a file that is there as new is only in the fixed cases and in the first steps of the runs with `SKIP=99`.

## Speed, A4000 (68060), both from files on 3.2.3

| | 3.1's | ours |
|---|---|---|
| write, 512 bytes a time | 3,875 KB/s | 6,491 KB/s |
| write, 64 KB a time | 6,243 | 17,655 |
| read, 512 bytes / 64 KB | 6,977 / 17,429 | 6,803 / 18,285 |
| 2000 seeks | 397 ms | 273 ms |
| 1000 files: make / find / list / delete | 4,800 / 2,080 / 64 / 2,372 ms | 1,538 / 635 / 64 / 847 ms |

## Where ours differs on purpose

- **Requests that bring a machine with 3.1's handler down** (A4000 and emulator, at once or some packets later), and that ours answers:
  - making something above the root: `Open("RAM:/", MODE_READWRITE)`; ours: object not found;
  - names relative to a lock on a *file*: opening `""` or `"/name"` from it is fine until the file is closed;
  - opening a file that is there as new, often and mixed with other requests: random runs of 3.1's against itself went down in most cases, 33 of 34 runs
    without that request went to the end (Copperline, not looked into further; one plain overwrite is fine);
  - random hard links (not looked into further). Ours: more than 10,000 random steps with links without a fault.
- Memory runs out: 3.1 leaves the file partly grown and keeps the memory. Ours gives back what the failed write took.
- `SetFileSize` to a longer file: zeros, not what the memory held before.
- `Info`: used blocks count what is really used; 3.1's count is about twice as high for small files. Still "100% full", as programs know it.

## Kept as it is

Names cut at 30 characters, no soft links (error 236, not implemented), `SetOwner` not known, always 100% full.

## Quirks of 3.1 that are kept

- A request that makes something new (file, drawer, link) succeeds with 205, "object not found", as its second result, and so does a notify request for a name that is not there;
  renaming the disk leaves 210. `Execute` shows that 205 after "Invalid directive". (In ours; `ramcmp` compares the second result of successes too now.)
- The archive bit goes when a written file is closed, not at the write; a write of 0 bytes counts.
- Opening an existing file as new puts it first in the listing and takes the new spelling of its name; protection and comment stay.
- `SetFileSize` does not make a file shorter than where another open file on it stands; a longer file leaves the position at its end.
- The lock `CreateDir` gives back clears the new drawer's archive bit when it is freed.
- A hard link to a file on another volume is refused with "invalid object lock", as in 3.1.
- A hard link can be deleted when its target is protected against it.
- Write and read protection are not looked at, only delete protection. Which error comes first is 3.1's order.

## Not tested

ACTION_DIE, RAM: on a 68000, a machine with little memory.
