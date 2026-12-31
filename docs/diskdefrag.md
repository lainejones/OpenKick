# DiskDefrag: puts the files of OFS, FFS, PFS3 and SFS disks in one piece (begun)

`src/diskdefrag`, a program for OpenBench (on disk, not in the ROM), with a window (`diskrepair.md`) and for the shell: `make out/DiskDefrag`, about 115 KB, 68000, needs Kickstart 2.04 or later and works with the system's own file system as well as
with ours. It uses DiskRepair's code for reading and checking (`diskrepair.md`).

    DiskDefrag DF0:            looks, says how many files are in pieces, changes nothing
    DiskDefrag DF0: START      does it; after a power failure it goes on where it was
    DiskDefrag Work.hdf        a file with a disk image without a partition table

Ctrl-C ends it after the step it is in; the disk is in order then. Return codes: 0 in order, 5 there is something to do or it was stopped or the disk is too full, 10 it cannot be done, 20 wrong use, no memory, or a
step was not finished.

**What it refuses:** a disk that is not in order (DiskRepair first); a disk on which something is open, because files and drawers get other numbers (this also means the disk with the running system: start from another
one); a disk that is mounted on two drives; partitions that end beyond 4 GB if the driver has neither NSD nor TD64
(`diskrepair.md`; ends with 20, nothing is changed); partitions of more than 128 GB with blocks of 512 bytes (256 GB with 1 KB, and so on). Blocks of 512 bytes to 32 KB: `diskrepair.md`.

## PFS3 and SFS

**PFS3** (`others.c`): the files keep the order they have on the disk and are packed from the front. Steps and journal as below, but the mark goes into the root block (sector 2), since pfs3aio looks there. Pieces are copied to free
blocks, and only the pointers change. Deleted files are given up first: they can no longer be undeleted.

**SFS** has a defragmenter in its file system, as safe as everything it writes. DiskDefrag drives that one, and checks the disk before and after it. So it needs SmartFilesystem 1.83 or later, and a drive, not an image. What a power failure does
there was not tested here.

## Where things go (OFS, FFS)

From the root block (the middle of the disk) to the end, then from the beginning on: the map; then drawer after drawer its directory cache, the headers of what is in it in the order in which it is listed, a file of up to
16 blocks right behind its header, the larger files behind all of them. Larger files have their list blocks where a program that reads the file gets to them. The free space is one piece, or two on a disk that is
less than half full, since the root cannot move. One file may go over the end of the disk and be in two pieces.

## How it is safe

The disk is changed in steps of up to 2048 blocks:

1. Blocks are copied to places that are free. What is in use stays as it is.
2. The blocks in use that change with it (what points to the moved ones, the map of free blocks) are written to free places too, with a list: the journal.
3. All of that is read back and compared.
4. The boot block gets a mark (`OKDF`) that leads to the journal. **This one block decides**: before it nothing has happened, after it the step counts.
5. The journal is carried out, and moved headers are written into their list blocks, drawers' contents and (OFS) data blocks. All of it can be done again as often as necessary. It is read back and compared, too.
6. The boot block is put back.

A power failure in 1 to 3 leaves the disk as it was. In 4 to 6 it shows up as "Not a DOS disk", so no file system changes it; `DiskDefrag DRIVE: START` finishes the step and goes on. **Do not format it.** Nor does
DiskRepair touch such a disk. One thing no program can help: a floppy drive writes whole tracks, so a power failure can damage the one track that is being written, with whatever is on it.

**Blocks larger than 512 bytes:** a drive writes a sector as a whole or not at all, but a power failure can leave a larger block half written. The journal has whole blocks, so doing it again puts that right. In 5 a block that
already has its new owner is skipped only if its checksum is right, too; and the mark changes only the first sector of the boot block, so that boot code behind it is never lost. Both were found by the power failure test.

It needs some free blocks: with 16 it did every test disk, with 8 most of them, with 4 it stops at once and says so. The fewer there are, the more steps. A place that cannot be written is left out.

Memory: 13 bytes for each block, 23 KB for a floppy, 13 MB for 512 MB, 104 MB for 4 GB, 732 MB for 30 GB; with larger blocks accordingly less (30 GB with 2 KB: 183 MB). It is looked at first: too little, and DiskDefrag says how much is needed and stops before anything is changed.

## Tests

    CUTS=40 python3 tests/otherdefrag.py         (WSL, vamos) PFS3 volumes of `fsvol.py`, with power cuts; FULL=60: only 60 free blocks

    CUTS=40 python3 tests/defragtest.py out/fs/DOS[0-5].adf      (WSL, vamos) scatters each disk at random, puts it in order, and cuts the power at random places; BAD=1, KEEP=1, SEED=
    python3 tests/defragmake.py FILE KIND BLOCKS FREE            makes disks of any size, as full as you like
    python tests/defragdrive.py [ref|ours] [KIND...]             floppy drive in Copperline, under 3.1's file system and ours; needs the disks of KEEP=1
    python tests/defraghd.py make 1 500000; ... run cf1          a 512 MB hard disk on the emulated A4000's IDE
    python tests/bigtest.py [defrag|cut|none|large]              partitions over and beyond 4 GB (`diskrepair.md`), OS=32: under 3.2.3

A cut means: what was written since the last CMD_UPDATE is on the disk or not, in any mixture. Then the disk must be whole, or carry the mark and be whole after START, also when that is cut again. Judged by
`fscheck.py`, which shares no code with it: the same files, contents, dates, comments, links.

## Results for PFS3 and SFS

- PFS3 in vamos: three volumes, every file in one piece, same contents, dates, comments and links; about 200 power cuts, whole afterwards or after START. With 60 free blocks: right, 2536 steps instead of 4.
- Copperline, 3.1 and 3.2.3, under pfs3aio and SmartFilesystem: right, all files read back; a PFS3 disk cut off in the middle of a step is not taken by the file system, and START finishes it.
- Also across and beyond 4 GB, under 3.2.3.
- **Real A4000 (68060, 3.2.3, 32 GB CF card), `tests/toolreal.py defrag` (not included, for the author's machines):** OFS, FFS over the 4 GB border, PFS3 at 8 GB and SFS at 28 GB, 60 MB each, 622 to 731 files: no file in several pieces any more (PFS3: 1417 pieces before, 614 after), free
  space in one or two pieces, all files the same, whole for the checkers on the PC. Not tested: PFS3 and SFS larger than 60 MB, a power failure on the real machine.
- **Version 0.3 on the same machine, with a Shell's stack of 4096 bytes:** the four kinds, 549 to 702 files: no file in several pieces any more (PFS3: 4363 pieces before, 511 after), every file the same; the window as well.

## Results

- Power cuts: more than 1500 on disks of all six kinds, floppies, 6 MB and 55 MB images: every disk whole afterwards, nothing lost. 20 floppies with 16 to 900 free blocks and disks with a block that cannot be written: right.
- Floppy drive in Copperline, under 3.1's file system and ours: right, and refused with an open drawer or mounted twice. As badly scattered as possible it takes 14 minutes (FFS) or 20 (OFS). Reading 140 small files
  (FFS): 98 s scattered, 9.5 s in order, 68 s on a disk written fresh by 3.1. Listing them: 39, 12 and 7 s.
- Emulated A4000 with 3.1's scsi.device: 250 MB on a 512 MB disk in 329 s; a 40 MB partition with 18 MB in 164 files on a real CF card (in the PC's reader, 100 MHz 68030 with JIT) in 25 s.
- **Real A4000, CF card on the motherboard's IDE, 3.2.3:** a 40 MB partition with 154 KB free, 650 files: 965 pieces to 621 in 14 minutes; all contents compared right in 3.2.3 and in OpenKick. Probably slow because there was hardly any room to move things (not measured with more).
- **Real A4000, floppy drive, 3.2.3:** 897 pieces to 34 in 8.1 minutes, all files right, refused while a drawer was open. Copying the whole disk (430 KB) to RAM: takes 37 s, scattered it took 309 s.

### Blocks larger than 512 bytes

- vamos: disks with 1, 2, 4, 8, 16 and 32 KB, made by `defragmake.py` (`BS=2048`) and by 3.1, 3.2.3 and our file system: 1,024 power cuts, 450 of them in the middle of a step, in any mixture of sectors, also in the middle of a block: whole at once or after START, the boot blocks as before. Six runs with a block that cannot be written: right.
- Copperline, under 3.1, 3.2.3 and ours: the 36 undamaged ones of the 48 volumes in `diskrepair.md`: no file in several pieces afterwards (one at most, where the end of the disk is), every file the same, and the file system goes on writing.
- 512 bytes: the same disk and the same output as before, byte for byte.
- **Real A4000 (68060, 3.2.3, 32 GB CF card):** the partitions with 1, 2, 8 and 16 KB from `diskrepair.md`: one file at most in two pieces afterwards, free space in one piece, all files the same. 16 KB, 84 % full: 7.5 minutes.
- **Not tested on a real machine:** 4 and 32 KB, a power failure, partitions larger than 60 MB.
### Beyond 4 GB

Partitions of 295 MB over the 4 GB border and wholly beyond it, 40 MB of files in up to 11,000 pieces, `bigtest.py`:

| | |
|---|---|
| NSD, TD64, both | in order; `fscheck.py` finds the same files, our file system copies them right and writes on; nothing outside of the partitions changed |
| 3.2.3 with its own scsi.device and file system | the same, copied and written to by 3.2.3 |
| the machine stopped while it runs, 6 times each with NSD, TD64 and both, 13 of the 18 in the middle of a step | whole at once, or after START |
| neither NSD nor TD64; also 3.1's scsi.device | refused, nothing written |
| 30 GB partition, 318 files | with 32 MB of memory refused, disk unchanged; with 1 GB in order after 46 steps, about 6 minutes on the emulated machine; all files right. The files were in one piece each before, with gaps between them |

The numbers of the blocks were kept in 24 bits: from 8 GB on that would have gone wrong (28 bits now), as would the percentage from 20 GB on. Real A4000 (68060, 3.2.3, 32 GB CF card): a partition of 315 MB over the border and one of 20 MB at 30 GB defragmented (29 and 37 steps, few files in pieces before), all files right afterwards. Not measured: a real machine with a badly scattered or full large partition, 128 GB.

**3.2.3 and old blocks:** Workbench reads a disk as soon as a program lets go of the drive (`Inhibit(FALSE)`). If the drive is taken again within that moment (0.2 s in the emulator at eight times floppy speed, longer on
a real one), 3.2.3's file system keeps its buffers over the whole inhibited time and afterwards uses blocks that are elsewhere by then: "checksum error", and writing would damage the disk. Looking first and then START
does just that. DiskDefrag and DiskRepair therefore let go of the drive twice at the end, which made it right every time, in the emulator and on the A4000. Any program that writes to an inhibited disk should do the same.
With a pause in between (2 s, floppies 5 s), and only if something was written: at once, 3.2.3 on the A4000 asked about "a checksum error on disk block 0" that was not there.
**3.2.3 refuses `Inhibit` with error 202 while the last write is not on the disk yet.** Our programs then sent a command to a device that was not open, and the A4000 restarted (twice on the CF card). They now wait up to 8 s and
otherwise say so. Ten checks right after a write: right.

**Open:** a quick mode that moves less, less memory for large partitions.
