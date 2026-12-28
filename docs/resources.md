# The resources 40.100, and quiet floppy drives

`src/res/`, assembler (disk, battclock and battmem partly C), 68000, one build for every machine. Written from the NDK headers, the autodocs and what 3.1's answer; nothing was disassembled.

| | 3.1 | ours | |
|---|---|---|---|
| misc.resource | 252 | 208 | who has the serial and the parallel port |
| potgo.resource | 400 | 248 | who has which bits of POTGO |
| FileSystem.resource | 488 | 276 | the file systems of the ROM: DOS\1 to DOS\5 and UNI\1 |
| cia.resource | 1,088 | 764 | the interrupts of the two CIAs |
| disk.resource | 932 | 1,152 | who has which floppy drive, and the disk controller |
| battclock.resource | 2,496 | 1,952 | the clock: MSM6242 (A500 Plus, A2000) and RP5C01 (A3000, A4000) |
| battmem.resource | 564 | 1,236 | the 96 bits of battery memory in the RP5C01 |

(bytes in the ROM)

## What 3.1 does, and ours too

- misc: the owner is the name's address; a unit that is freed twice stays free. 3.1 has no `lib_IdString`; ours has one.
- potgo: only the bits 0 and 8-15 exist; 8-11 are taken already when programs start (the mouse port). `WritePotgo()` does not look who owns the bits. START (bit 0) is written but not kept.
  ExecBase is at 34, the taken bits at 38, the last value at 40, as in 3.1's.
- FileSystem: the version of the entries is that of the file system in the ROM, 40.1. An entry ends after `fse_PatchFlags`, or after the last field those flags name.
  The fields behind that are other memory: 3.1 does it too, so a program must look at the flags first. UNI\1 has the handler $80000000.
- cia: ciaa and ciab.resource. Adding a vector switches its cause on, and runs it at once if it was waiting. What has come before the start stays: graphics.library adds the
  alarm of CIA-B and counts on the one that has waited since power-on. A handler that asks for its own cause again gets it with the next interrupt, not at once.
- disk: **needs our cia.resource**; with 3.1's no floppy can be read, reason not known (the ROM maker refuses the pair).
- disk: five things trackdisk.device counts on and no autodoc says. The resource switches disk DMA on at the start (DMACON); GiveUnit deselects all drives (port B = $FF);
  d1, a0 and a1 are kept by all calls but GiveUnit; the interrupts pass on a0 = the custom chips; GetUnit gives the unit that had the disk before. All answers can be the same and
  still no disk is readable: test with a disk.
- battmem: the 12 bytes have a check byte, a CRC with polynomial $57 whose table has one mistake (7F for EF). Ours has the same mistake: 3.1 and 3.2 clear the memory if the check is wrong.
  Reading a chip with a wrong check clears it, as in 3.1. On an MSM6242, which has no memory, everything reads as 0.
- battclock: years 78 to 99 are 19xx, 00 to 77 are 20xx. Neither resource is there on a machine without a clock.

## Ours alone

- misc: a unit above 3 is refused (the answer is the resource's own name). 3.1's was not asked.
- cia: **needs our timer.device**, 3.1's does not start with it (the ROM maker refuses the pair). Asking for a taken timer of CIA-A answers the owner; with 3.1's cia.resource and our
  timer.device that crashed the machine.
- battmem: writing behind the end is ignored; 3.1 crashes.

## openkick.noclick

Empty floppy drives do not click: at the start (priority -58, before the "insert disk" picture) it sets `TDPF_NOCLICK` of each drive in trackdisk.device, the switch Commodore made for
that in V37. A disk that is put in is still noticed. A few old drives do not notice it then; the ways back:

- the line `CLICK` in the boot list (`boot.md`),
- the left mouse button held down at the start,
- a ROM without the module.

`clicks` (tests/clicks.c) shows the state of each drive; `clicks on` and `clicks off` change it until the next start.

## Tests

`python tests/restest.py 3.1.rom OURS.rom` (`tests/rescmp.c`; MODEL and CPU for another machine): 45 lines on the 68000 (A500 Plus), 68EC020 (A1200) and 68030 (A4000);
19 differ, all in versions, version strings and misc's COLDSTART/AUTOINIT flag only. The real A4000 gives the same, with the disks' own file systems added.

`PROG="ciacmp abdkm" python tests/restest.py 3.1.rom OURS.rom` (`tests/ciacmp.c`) for cia, disk, battclock and battmem, 90 to 151 lines on the same three processors. What differs: versions; 3.1's
timer.device holds more causes of CIA-A than ours; ours keeps some registers more; the seconds of the clock. `python tests/floptest.py ADF BIG ROM...` reads a large file from a floppy, writes it back and compares.
`python tests/clicktest.py ROM ADF`: NoClick, `CLICK`, and six dates on each clock chip.

Real A4000: `clocktest set` under 3.2.3: 15 times written by our code are read the same by ours and by 3.2.3's battclock.resource. Battery memory written by ours is read
by 3.2.3's battmem.resource unchanged. A real floppy in its drive works.
HD disks: read, written and read again in WinUAE with two HD drives, a DD disk in the other one too (`python tests/hduae.py`). An HD disk in the A4000's drive: `trackdisk.md`.
Not yet on a real MSM6242 (A2000).
