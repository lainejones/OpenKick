# scsi.device 48.6 (IDESCSI)

The driver for the motherboard IDE port is IDESCSI (expected in `../IDESCSI`, GPL-3.0). It keeps
variables in its own data, so it cannot run in the ROM: `tools/packmod.py` makes a
module of a loader and the packed driver (19,220 bytes, 11,591 packed), which goes to RAM at boot.

    python tools/packmod.py ../IDESCSI/out/scsi.device out/scsi.mod
    python tools/okrom.py build modules/A4000.40.68/layout.txt out/my.rom --up timer.device \
        --swap utility.library=out/utility.020 --swap scsi.device=out/scsi.mod

The module is 12,172 bytes, more than 3.1's. The lower 256 KB half is then too full, so
timer.device moves to the upper one (`--up`). 2,776 bytes stay free in the whole ROM.

## Tests (WinUAE)

`tests/mkidedisk.sh` makes the disks, `tests/ideuae.py` (not included, for the author's machines) the machines. There is no other
boot disk: without a working scsi.device nothing starts.

| | 3.1's 40.12 | ours, 68030 | ours, 68040 | ours, CD-ROM as slave |
|---|---|---|---|---|
| Workbench 3.1 boots from IDE | yes | yes | yes | yes |
| 39 files written, read back outside the Amiga | right | right | right | right |
| second boot from the same disk (48.5) | yes | yes | - | - |
| flysuite, disk (PASS/FAIL) | 45/9 | 124/0 | 124/0 | 122/0 |
| flysuite, CD-ROM | - | - | - | 116/2 (*) |
| PFS3 loaded from the RDB | right | right | - | - |

(*) INQUIRY with a 5 byte buffer, and a read past the end of the disc. The count in IDESCSI's
own notes is also two and is put down to the emulated CD.

PFS3 check: all 58,240 bytes and 207 relocations in memory are as a correct load gives, under both.
`Version OKS0:` shows a different, wrong date under each; that is C:Version, not the load.

## The A4000 (68060)

48.5 restarted endlessly. The debug serial port (`make TRACE=1` in IDESCSI) showed where: at the scan's first pause, alert $8000003D,
an integer instruction the 68060 lacks. gcc had turned a division by a constant into a MULU.L with a
64 bit product. Only 68060.library emulates that, and it comes from the disk. The pause is taken only
when the port gives no drive at once, so it does not show with a drive on the port.

48.6: built with `-m68060` (integer code that a 68020 to 68040 also runs), its own 64 bit division,
no interrupt server and no ConfigDev when the port is empty. `tools/check060.py` finds such
instructions; run it on every module.

## Differences from 40.12

- Added: TD_GETGEOMETRY, TD_CHANGESTATE's answer, TD64, NSD, disks over 4 GB, ATAPI, atapi.device as a second name.
- INQUIRY gives "ATA" as the maker and the drive's name as the product; 40.12 splits the name over both.
- Boot nodes of partitions that are not bootable have type 16 and a ConfigDev, as the bootable ones.
- rt_Version is 48, not 40.
- Left mouse button held at power-on: the port is left alone.

## 48.8: the partition's flags

Up to 48.7 the flags were read from the wrong place (offset 32, `pb_DevFlags`, instead of 20, `pb_Flags`). So every partition got boot priority -128 whatever the table said, and "do not mount" was ignored.
A machine with one disk started all the same, which hid it; an A4000 with a second disk did not start from the partition with the highest priority.
`python tests/bootpart.py ROM...` checks it: the bootable partition second in the table, a higher priority, a hidden partition. 3.1's ROM and ours right, the driver before wrong in all three.

## The TF1230/TF1232's own port (A1200)

An A1200 with that accelerator boots from the card's IDE port. It has the registers and distances of the motherboard's port, at $DA4000 (alternate status $DA5018);
interrupt enable $DAE000, bit 7. Read on the real card: status $50, drive/head $E0 at both $DA4018 and $DA401A, so the driver's register layout fits.
IDESCSI branch `tf1230-port`: the BOARD=GAYLE build looks there first and takes the motherboard's port if no drive answers. One of the two, never both.
WinUAE (no such card there): an A1200 boots from the motherboard's port, 124/0.
**On the real card:** a tracing image without `ehide.device` came up to Workbench 3.1 from it, and three files of 6.8 MB together, on DH1: and DH2:, were read back equal.
(That image dropped every write; DH0:, which the start writes to, stood still soon after, probably because of that.)
The full image comes up too. Written through our driver on DH0:, DH1: and DH2: (PFS3), up to three copies at once: 8 files, 41 MB in all.
All equal when read back under 3.2.3 through `ehide.device`, four of them after a cold boot just after the last copy.

| Raw reads, unit 0 | our 48.7, OpenKick 3.1 | ehide.device 1.2, 3.2.3 |
|---|---|---|
| 64 KB pieces | 5,620 KB/s | 2,410 KB/s |
| 4 KB pieces | 3,170 KB/s | 1,690 KB/s |
| 500 single blocks | 350 ms | 509 ms |

Not the same system under both drivers, so part of the difference may come from there. Not measured: writes, and how much processor time polling takes from other programs.
Do not try it next to `ehide.device`: with two drivers on the port the A1200 froze. It has to be the only one, in an image. The driver is `make BOARD=GAYLE`; `NOWRITE=1` drops
every write. (Refused writes were no good: the file system asks with a requester, and the start waits for a click.)

`bash tools/images.sh` does all of this. The names `tools/release.sh` and the ROM maker look for, in IDESCSI and then here:

    make SMALL=1 GIVEBACK=1                            python tools/packmod.py ../IDESCSI/out/small/giveback/scsi.device out/scsi-4813.mod                    A4000
    make BOARD=GAYLE SMALL=1 GIVEBACK=1                python tools/packmod.py ../IDESCSI/out/gayle/small/giveback/scsi.device out/scsi-4813g.mod             A1200, A2000, CD32
    make BOARD=GAYLE SMALL=1 GIVEBACK=1 CPU=68000      python tools/packmod.py ../IDESCSI/out/gayle/small/giveback/68000/scsi.device out/scsi-4813g0.mod      A500, A600 with a 68000

To do: processor time while reading (ours polls); the interrupt ($DAC000/$DAE000); both ports at once; the TF4060's port, whose address the board is given at
the start (its `ehide.device` is in the card's firmware and is the one that now and then misses the disk).

## Not tested

A drive on the A4000's IDE port under this ROM , the left mouse button
under 3.1, writing past 4 GB under 3.1, two disks, disks partitioned by 3.1's HDToolBox.
Reading past 4 GB works: on a real A4000 (IDESCSI 48.8, 32 GB CF card) `tests/big64.c` read 2,000 blocks from 4 GB up to the last one with TD64, NSD and a SCSI READ(10); all three agree, and the data is not what lies 4 GB lower.
Copperline cannot test it: with host drawers it leaves scsi.device out, also the original.

## 48.10: every processor, and the copy loop

- `make BOARD=GAYLE SMALL=1 GIVEBACK=1 CPU=68000` in IDESCSI: for an A600 as it was built (a500 image, `out/scsi-4813g0.mod`, 12,392 bytes). On a 68000 or 68010 Gayle is asked for first: an A500 or A2000 without a port is left alone.
- The CD32 image has it too: no module of 3.1 is left in any of the five images.
- Buffers at odd addresses work on a 68000 as well (`tests/ideodd.c`).
- The loop that moves a sector fits the cache of a 68020 or 68030 now. In 48.9 it was 256 instructions in a row, and on an A1200 without fast RAM that was slower than 3.1's driver.

`tests/idetest.py` in Copperline 1.1.0, start from an IDE disk made under 3.1; 1 MB to the disk and back equal everywhere. Copperline's drive answers at once, so this is the driver's own time.

| Machine | Driver | flysuite | 64 KB pieces | 4 KB pieces | 500 single blocks |
|---|---|---|---|---|---|
| A600, 68000 | 48.10 | 120 PASS, 0 FAIL | 944 KB/s | 622 KB/s | 1,455 ms |
| | 3.1's 40.5 | 43 PASS, 11 FAIL | 885 KB/s | 616 KB/s | 1,381 ms |
| A1200, 68EC020, no fast RAM | 48.10 | 120 PASS, 0 FAIL | 2,891 KB/s | 1,766 KB/s | 573 ms |
| | 48.9's loop | 120 PASS, 0 FAIL | 1,534 KB/s | 1,157 KB/s | 625 ms |
| | 3.1's 40.12 | 44 PASS, 10 FAIL | 2,751 KB/s | 1,789 KB/s | 526 ms |
| A4000, 68030 | 48.10 | 124 PASS, 0 FAIL | 3,109 KB/s | 2,438 KB/s | 274 ms |
| | 3.1's 40.12 | 44 PASS, 10 FAIL | 3,062 KB/s | 2,416 KB/s | 275 ms |

Empty ports: A600, A500, A1200, A2000 with a 68030, A4000 and CD32 start without a delay.

## CD32 with a TF330: how fast, before and after

`devspeed DH0` (`tests/devspeed.c`, reads only) on the real machine, 68030 with the TF330's fast RAM. "Before" is 3.1's scsi.device 40.4, "after" is ours, 48.10, in an image without any module of 3.1.
Rounds differ by less than 1 %.

| Raw reads, unit 0 | before, Kickstart 3.2.3 | before, OpenKick | after, OpenKick |
|---|---|---|---|
| 64 KB pieces | 2,930 KB/s | 3,180 KB/s | **6,390 KB/s** |
| 4 KB pieces | 1,930 KB/s | 2,090 KB/s | **3,260 KB/s** |
| 500 single blocks | 357 ms | 288 ms | **232 ms** |
| processor left for others, 64 KB / 4 KB | 1 % / 10 % | 0 % / 11 % | 0 % / 0 % |

The same bytes: the sums over the start of DH2: and DH3: (20 MB each) are equal with both drivers. DH1: is written to at every start, its sum changes with one and the same driver too.
A 512 KB file written by ours and read back is right.
Again with a later image: ours 6,390 and 3,300 KB/s, single blocks 231 ms; the stock driver under Kickstart 3.2.3 2,950 and 1,850 KB/s, 364 ms. The sums of DH2: and DH3: are equal again.

IDESCSI 48.11 differs from the 48.10 in the images only in its size: 48.10's small build no longer fitted a plain 3.1 ROM. Nothing changes for OpenKick.

## 48.12: reading by the long word

The images have 48.12. It reads a sector 32 bits at a time; writing stays at 16 bits, because long writes to the A1200's own port stopped a real machine.
Real machines, reading, `devspeed`:

| Machine and port | other driver, 64 KB / 4 KB pieces | 48.12 |
|---|---|---|
| A1200, TF1232 | `ehide.device` 1.2: 2,698 / 1,891 KB/s | **8,270 / 3,856 KB/s** |
| CD32, TF330 | 40.4: 2,968 / 1,992 KB/s | **8,295 / 3,761 KB/s** |
| A4000, own port | 47.4: 2,391 / 2,159 KB/s | 2,629 / 2,422 KB/s |

- The other drivers ran under 3.2.3, 48.12 under OpenKick; on the A4000 both ran under 3.2.3. Under the same 3.2.3 the TF1232 reads 8,011 / 3,727 KB/s with 48.12.
- Those two rows with the image in fast RAM (SoftKick). The same A1200 with the image in a KickSmash, so read from the board: 7,968 / 3,447 KB/s, single blocks
  260 ms. With `OkMMU ON ROM` in the start file 8,159 / 3,831 KB/s and 203 ms.
- All five images start with it on their machines (A4000, A1200, A2000, CD32, A500). In the emulator: 0 FAIL with a disk and with an empty port.
- The A1200 image needs no `ehide.device` for the TF1230/TF1232. A SCSI board's driver that redirects units 0 and 1 of
  `scsi.device` to the A1200's own port must stay out there: those units are the drives on the TF card now.

## A2000 with a TF536, and the A1200's own port

`devspeed DH0`, A2000 (68030): 3.2.3 with its `scsi.device` 47.4 3,070 KB/s in 64 KB pieces, 1,370 in 4 KB pieces, single blocks 370 to 450 ms; OpenKick with 48.10 5,520, 3,150 and 213 ms.
The sums of DH2: and DH3: are equal; DH1: is written to at every start.

`tests/devraw.c` tries a drive without a file system, writing too (it puts back what was there). A1200 (68030), CF card on the motherboard's port, both under 3.2.3: 47.4 reads 2,690 and 2,170 KB/s, IDESCSI 48.11
2,470 and 2,030; writing 2,000 and 1,560 against 2,050 and 1,600. With long-word moves IDESCSI does 2,720 and 2,210, writing 2,250 and 1,730. Not in use: a long write to this port froze an A1200 once.
