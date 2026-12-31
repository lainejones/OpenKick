# trackdisk.device 40.100

`src/trackdisk/`: C, with the interrupts, the task's start and the inner decoding loop in assembler; one 68000 build for every machine. Written from the NDK headers, the autodocs, the
Hardware Reference Manual and what 3.1's answers; nothing was disassembled. 7,256 bytes in the ROM (3.1's: 7,568); packed 5,448 in the A1200's image.

One task per drive (stack 1,024 bytes, 3.1's 512), one decoded track per drive in any kind of memory, and one raw buffer in chip RAM for all drives. Buffers are only taken when a disk is read
or written. DD and HD disks; needs our `disk.resource` or 3.1's.

## The same as 3.1's, and not in the autodocs

- Writes stay in the buffer until `CMD_UPDATE`, another track, or never: switching the motor off does not write.
- `ETD_` commands with an old change count give 29 (`TDERR_DiskChanged`), also those that are answered at once. Such commands come back with flag $80 besides `IOF_QUICK`.
- `CMD_RESET`, `CMD_FLUSH`, `TD_EJECT`: error -3. `AbortIO()` does nothing.
- `TD_SEEK` up to track 160 is allowed. `TD_RAWREAD` and `TD_RAWWRITE`: length above 32,767 or track 160 and up give -4.
- A plain `CMD_WRITE` keeps the sector labels that are on the disk.
- The public part of the unit: step 3000, settle 15000, retries 10, calibrate 4000, precompensation from track 80. A program may change them. An unknown drive gives error 33.

## Different, on purpose

| | 3.1 | ours |
|---|---|---|
| writing whole tracks | reads each track first | does not: 35 tracks in 9.1 s instead of 16.8 (68030), 13.1 instead of 18.3 (68000) |
| a damaged track | nothing of it can be read, nor written over | good sectors can be read; writing the whole track repairs it |
| `CMD_WRITE` to a protected disk | error 28 at `CMD_UPDATE` | error 28 at once |
| length 0 | moves 512 bytes | moves nothing |
| buffers at odd addresses | crash on a 68000, wrong data on a 68EC020 | right |
| raw reads into fast RAM or to an odd address | write to some other chip address | right |
| `TD_FORMAT` with labels | writes zeros | writes the labels |
| motor on | fixed wait | reading: until the drive says ready, 500 ms at most; writing: until it does, 500 ms at least and 1.5 s at most |
| disk taken out while the motor runs | motor stays on | motor off |
| `lib_IdString` | none | there |

## No drive

disk.resource always says that DF0: is there, as in 3.1: the drive inside an Amiga need not say what it is. In an Amiga without one 3.1's trackdisk.device sees a disk that nobody can read, and the Workbench shows
`DF0:????`. Ours moves the heads to track 0 first; if they never get there, DF0: is a drive without a disk. 3.2 has no DF0: at all then, but `AddBuffers DF0:` in 3.1's Startup-Sequence would ask for it.
`tests/nodrive.c` shows what each says.

## Tests

- `python tests/tdtest.py all 3.1.rom OURS.rom` (`tests/tdcmp.c`, Copperline; `OUT_AT=20`): 22 groups, from `node` (what the unit looks like) to raw access, damaged tracks, two drives at once, disk
  changes with unwritten data. `tests/tdrom.sh` builds 3.1 with nothing but our trackdisk.device. 68030 all groups, 68EC020 and 68000 the main ones: only what the table names differs, besides the
  version, the position of the first sync word in raw reads and the timing.
- `python tests/tdtest.py types ROM`, `DRIVES=1`: the drive types.
- `python tests/tduae.py`: the same program in WinUAE on DD and HD disks. `python tests/hduae.py`: files on two HD drives and a DD disk.
- `python tests/floptest.py ADF BIG ROM` (`MODEL=A4000` for an A4000 image): a large file read, written and read again.
- `tests/tdreal.c`: a real drive. `SCAN` reads whole tracks, `MOTOR` how long it takes to start, `TRIES` retries and raw data, `LOOK` the first bytes, `SPY` who asks for what; `WRITESCAN` overwrites.
- Real A4000 (68060), its own HD drive: an HD disk formatted in Workbench while a program read other tracks of it; all 160 tracks read without an error, 0.44 s each, one turn of the disk
  (150 a minute with an HD disk), 80 s in all. Another HD disk failed at cylinder 27, then at 32, and again later: the disk is bad.
- What the emulators did not show: the drive says ready 1.23 s after the motor starts (20 ms in Copperline). The driver waits for that. A quick format: right, all 160 tracks readable.

- DD disks in the same drive: a full format; a disk image of 901,120 bytes written in 39 s and read back in 38, all 160 tracks right (`IMAGE`); a file of 600,000 bytes copied in 31 s, read in
  27, the same. In Copperline 28 and 26 s, with 3.1's driver 52 and 25. One DD disk failed at the end of a full format, with audible retries: the boot block was not written. Its state was not looked
  at further.
- `python tests/fmttest.py ROM...`: Format, complete and quick, with files copied after each: right with 3.1's driver and with ours.

**Starting from a floppy:** the ROM's boot code asks for `TD_CHANGENUM` right after `OpenDevice()`, before
the drive's task has looked; such a request must not be queued for it; `tests/dosboot.py ROM` is the test. Seen in Copperline only, not tried on real drives yet.

Not tested: a real 68000, 68EC020 or 68030, copy-protected games and trackloaders that call the device, 5.25" drives.
