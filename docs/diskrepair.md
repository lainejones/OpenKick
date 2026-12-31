# DiskRepair: checks and repairs OFS, FFS, PFS3 and SFS disks (begun)

`src/diskrepair`, a program for OpenBench (on disk, not in the ROM), with a window and for the shell: `make out/DiskRepair`, about 100 KB, 68000, needs Kickstart 2.04 or later and works with the system's own file system as well as
with ours. It is written from the published disk format, apart from `src/filesystem`.

The file system repairs what a power failure leaves behind (`filesystem.md`). DiskRepair is for the rest: disks that stay "validating" or that ask for a block to be read again.

    DiskRepair DF0:                              looks, says what is wrong, changes nothing
    DiskRepair DF0: REPAIR UNDO=RAM:df0.undo     repairs; the undo file has the old blocks
    DiskRepair DF0: RESTORE=RAM:df0.undo         puts them back
    DiskRepair DF0: COPY=Work:Saved              copies all files that can be read to a drawer; with or without REPAIR

| | |
|---|---|
| `DRIVE` | the drive (`DF0:`, `DH1:`), not the name of the disk; or a file with a disk image |
| `REPAIR` | needs `UNDO=file` on another disk, or `NOUNDO` |
| `DELETED` | also brings back deleted files whose blocks nobody has used since. They come into the drawer `Recovered` |
| `DATA` | reads every block of every file, to find those that cannot be read (FFS; on OFS disks it does so anyway) |
| `BLOCKSIZE=n` | the size of a block in an image file whose root is gone: 512, 1024 ... 32768. A drive says it itself |
| `TYPE=n` | the kind when the boot block is gone and the guess is wrong: 0 to 5 for `DOS\n`, `PFS` or `SFS` |

**The window** (0.2) opens from the icon, or in a shell without arguments. Choose a drive, then `Check`, `Repair...`, `Undo...` or `Copy files...`; `Stop` ends it. It starts the same program as a command and shows
what that says (`gui.c`, shared with DiskDefrag): GadTools, Kickstart 2.04, 640x200 is enough. Undo files get the drive's name and a number, in the drawer you give; that is `RAM:` at first, which is empty after a reset.

**What it does not take** (it says so and changes nothing): `DOS\6` and `DOS\7`, PFS3 with logical blocks larger than 512 bytes, `SFS\2`, drives whose sectors are not 512 bytes, an SFS disk with an
unfinished transaction (mount it once, then its file system finishes it).

**Blocks of 512 bytes to 32 KB** (0.4; OFS and FFS, `DOS\0` to `DOS\5`). A drive's own setting says how large they are, an image's root block. If a drive is set up for one size and its root has another, nothing is
changed. A cylinder need not be a whole number of blocks (1008 sectors, blocks of 16 KB): the partition begins at its sector, and what is left over at its end is not used, as with 3.1 and 3.2.3. 3.1's Format makes
one bitmap block more than needed with 16 KB and three more with 32 KB, and lists them in the root: they stay.

**The driver's name** is read up to its 0 (after 0.5), in DiskDefrag too, not by the length in front of it: the ROM of the Blizzard 1230-II's SCSI kit counts wrong. With such a length 0.5 said "does not open" or
"is not a disk drive", or the window did not list the drive.

**Partitions that end beyond 4 GB** (since) need a driver with 64 bit commands. DiskRepair asks once, only for such a partition, and as our file system does: NSD first (both `NSCMD_TD_READ64` and `WRITE64`
must be in the list), then TD64 (a read of length 0). With neither it says so, changes nothing and ends with 20: `CMD_WRITE` would start again at the front of the disk. What lies before 4 GB goes through `CMD_READ` and
`CMD_WRITE` as before. The limit is now 2 TB; an image file may have up to 2 GB.

Memory: 9 bits for each block, plus what is changed: 70 KB for 32 MB, 64 MB for 30 GB (16 MB with blocks of 2 KB). Looked at first: too little, and it says how much is needed, before anything is changed.

Return codes: 0 in order or repaired, 5 faults found, 10 it cannot be done, 20 wrong use or no memory.

**If the system shows a requester for the disk ("Error validating", "checksum error"), answer `Cancel` first.** Until then the drive's file system does not answer, and DiskRepair waits for it.

## How it is safe

- **Everything is repaired in memory first.** Then the disk that would come out is checked from the beginning; only when that finds nothing is anything written. Otherwise, or after Ctrl-C, the disk is as it was.
- The undo file is written and closed before the first block of the disk. A power failure while the disk is written: `RESTORE`, then start again.
- `RESTORE` looks at all blocks first and refuses when the disk has been changed since the repair.
- What is written is read back and compared.

## What it repairs

| Fault | What happens |
|---|---|
| a header is damaged | it is taken out; what hung behind it in the chain goes back to its place. The name and the list of blocks of that one file are gone |
| only its checksum is wrong, name and place are right | new checksum |
| a drawer is gone | what was in it: `Recovered/drawer-NUMBER` |
| the root is gone | a new one, name "Repaired"; the files that belong there go back |
| a file or drawer that is in no drawer | back to its place, or to `Recovered` when it may have been deleted |
| a block in two files | the second one gets a copy. Both have to be looked at: one of them has something else there |
| a list block is damaged | the file ends before it |
| length and number of blocks differ | the length of its blocks |
| links | chains made anew; a link to something that is gone is taken out |
| OFS: numbers and owners in the data blocks | made right. 3.1 itself numbers them wrongly when a file is made longer; that does no harm |
| a name twice, no name, `/` or `:` in it, in the wrong chain | `name~NUMBER`, right chain |
| directory cache, map of free blocks, boot block | made anew |

It does not bring back: the file of a damaged header (its blocks are freed; the undo file has only what was changed, so use `COPY` and keep the disk if that file matters), names of lost drawers, damaged contents.

## PFS3 and SFS

The same rules hold: everything in memory first, checked again from the beginning, the undo file before the first block. Written from the published sources' disk format (`pfs.c`, `sfs.c`; what the two have in common is in `other.c`).

| | PFS3 | SFS |
|---|---|---|
| root damaged | from the maps and what is found on the disk; the name is lost | from the second root at the end; both gone is refused if nothing can be found |
| lists of the files' pieces | anode blocks are looked for on the whole disk, the newest copy counts | the tree of extents is made anew from the leaves that are left |
| a drawer or file that is in no drawer | back, or into `Recovered`, with its name if an old copy of the directory has it, else `file-NUMBER` | the same |
| maps, indexes, hash tables, number lists, counters, deleted files | made anew | made anew |

What is lost: the files whose list of pieces was in a block that is gone. A file whose entry is gone comes back as long as its blocks, so it can end with up to one block of zeros or old data.

`RESTORE` on PFS3: this file system writes a new root and extension each time it gets the disk back. DiskRepair knows this and accepts it; anything else that was written since, and it refuses.

## Tests

    python tests/fsvol.py make                   PFS3 and SFS volumes made by pfs3aio and SmartFilesystem in Copperline; the two are not in this repository
    python3 tests/othertest.py 1 25              (WSL, vamos) damage on them, 1 to 5 faults each, FAULTS=8; `clean`: nothing may be found
    python tests/fsvol.py tools                  both tools on drives under pfs3aio and SmartFilesystem, which then read every file; ROM=
    python tests/devname.py tools                a wrong length in front of the driver's name; the pictures are to be looked at
    python tests/toolwin.py; tests/toolicon.py   the windows by mouse and keyboard, the icons; the pictures are to be looked at
    python3 tests/repairtest.py 1 150            (WSL, vamos) damaged disks, six kinds, 1 to 6 faults each: about 25 disks a second
    python3 tests/repairtest.py IMAGE...         disks as they are, also with DELETED and COPY
    python tests/repairdrive.py [SEED...]        a floppy drive in Copperline; MODEL="A500Plus 68000"
    python tests/bigtest.py [repair|none|large]  partitions over and beyond 4 GB in Copperline, see below; OS=32: under 3.2.3

Right means: `fscheck.py`, which shares no code with it, finds nothing; every file of which no block was hit is there with its contents; the check changes nothing; `RESTORE` gives the damaged disk back, bit for bit.

- vamos: 2,844 damaged disks since the last fix, 1,332 of them with the program as it is, none wrong; and all 355 images that the file system tests left behind, among them those that 3.1 damaged itself and those of the power failure test.
- Copperline: nine damaged floppies in the drive, 68030 and 68000 (3.1): repaired, 3.1 mounts and lists them; `COPY` and the refusal of an undo file on the same disk.
- **The A4000 (3.2.3), a real DD floppy** (`DOS\5`), damaged on purpose: a header, the root's mark, the map, a block in two files. Every file came back but the one whose header was overwritten; the undo file gave
  the damaged disk back exactly. A check takes 16 s, a repair 34 s.

At the end the drive is let go of twice if anything was written, against 3.2.3 using old blocks (`diskdefrag.md`). A disk in the middle of being defragmented (`diskdefrag.md`) is left alone. On hard disks blocks are read one by one unless they follow each other: a 512 MB image takes 7 s instead of 52 to check.

### PFS3, SFS and the window

- vamos: 6 volumes (10 to 40 MB, SFS also with 1024 byte blocks), damaged at random: seeds 541 to 628, 408 volumes since the last fault was found, none wrong. Judged by `pfscheck.py` and `sfscheck.py`, which share no code with it. Each undo also after a repair that
  was cut off, after what PFS3 writes at mounting, and refused after a change.
- Copperline, 3.1 and 3.2.3: repaired drives are read completely by pfs3aio 19.2 and SmartFilesystem 1.279, with the right contents, and can be written to; SFScheck finds nothing.
- The window on 640x200, 256 and 512 lines; repair, undo and stop by mouse and keyboard on PFS3 and SFS; from its icon on Workbench 3.1 and 3.2.3.
- Found by it: Ctrl-C ended the program at once by way of the C library, and the drive stayed out of use until a reset. Only `stop()` looks at Ctrl-C now.
- Under 3.2.3, partitions across and beyond 4 GB (`AT=8310 fsvol.py tools`): right, nothing written in the first 4 GB.
- **Real A4000 (68060, 3.2.3, 32 GB CF card on the IDE port), `tests/toolreal.py` (not included, for the author's machines):** OFS at 100 MB, FFS over the 4 GB border, PFS3 at 8 GB, SFS at 28 GB, 60 MB each with about 620 files, damaged at random (two to four faults: headers,
  drawers, maps, admin lists, a soft link). All four repaired and whole for the checkers on the PC; only files whose own blocks were overwritten are missing or have a new name; on FFS, PFS3 and SFS `RESTORE` brought back the same faults, and a second repair said the same.
- **Version 0.3 on the same machine, with a Shell's stack of 4096 bytes:** one round for each of the four kinds, about 550 to 700 files: repaired, in order, undone and repaired again with the same result; the window as well.
- The window on the A4000's own Workbench (800x600, graphics card), by mouse: a damaged PFS3 volume checked and repaired, whole and with the same files for the checker on the PC. Network shares, which are no disks, are not in the list.
- A partition of 28.8 GB on the same card (320 files): SFS checked in 22 s, before 65 (the maps are now compared eight blocks at a time), PFS3 in 35 s, 1 GB SFS in 2 s.
- **The disk the system runs from is refused,** and the one the program comes from, before anything is stopped. `DiskRepair DH0:` on the A4000 had restarted the machine; the disk was not harmed. `tests/toolsys.py`.
- `tests/sametool.py`: two builds of the program do the same on 108 damaged volumes, but for dates (before and after the faster maps, and without the compiler's late optimizer).
- **A damaged PFS3 partition can stop the start (A4000, 3.2.3):** with a wrong block in the anode index, pfs3aio puts up a requester ("Wrong index block id") on a bare screen, and nothing goes on until somebody clicks; it comes back again and
  again. After some clicks the machine was up far enough for `DiskRepair TP: REPAIR`, which put it right (27 faults); then no more requesters.
- **Stack:** both programs work on a stack of their own (32,000 bytes) if they get less; a shell gives 4096 as a rule. Until 0.2 they ran on whatever they got: the C library's `__stack` does nothing unless its
  `__stkinit` is linked in. With 4096 bytes they hung or wrote over other memory, and the tests did not see it, because they said `Stack 8000` first. `repairdrive.py`, `defragdrive.py` and `defraghd.py` now use 4096.
- **Letting go of a PFS3 drive (found in the emulator):** pfs3aio 19.2 sends its timer request again when it is let go within 0.7 s (`timer.md`). DiskRepair and DiskDefrag now wait 1.2 s before they let go of a drive that is not FFS or OFS. `tests/toolloop.py`, 30 rounds of writing and checking, four machines each:
  with 3.2.3's ROM the last file was missing on the disk in 4 of 4 before, 0 of 4 now; with OpenKick's timer.device 40.100 it hung in 4 of 4 before, 0 of 4 now.
- **Not tested:** damage on PFS3 and SFS partitions larger than 60 MB; damaged root and index blocks of these on purpose on the real machine (their handlers would ask, and nobody answers); Kickstart 2.04 itself.

### Blocks larger than 512 bytes

`tests/fsblk.py`: 3.1, 3.2.3 and our own file system each format and fill twelve volumes of 24 MB (200 to 300 files, drawers, links, comments), all six sizes from 1 to 32 KB with all six types.

- vamos: 156 of these disks damaged at random (one to six faults: headers, lists, checksums, the root, the map, the boot block): all repaired, whole for `fscheck.py`, no file missing that was not hit, undone bit for bit. The same for 78 floppies with 512 bytes;
  there `sametool.py` finds no difference to the version before.
- Copperline: the volumes as drives, their file system running, under 3.1, 3.2.3 and ours: 48 volumes; checked, some damaged and repaired, then used: every byte read back by the file system, one file more written, whole for `fscheck.py`.
- 3.1 looks through a damaged disk itself when it is first used, from 8 KB on, and asks about the checksum error before DiskRepair has begun. Cancel, and the repair goes on (tried with 8 and 16 KB).
- An image with a leftover root of another size, a wrong `BLOCKSIZE`, an undo file of a disk with another size: recognized or refused.
- **Real A4000 (68060, 3.2.3, 32 GB CF card), `tests/toolreal.py` (not included, for the author's machines):** partitions of 60 MB with 1, 2, 8 and 16 KB, about 800 files each, 50 to 84 % full, the one with 16 KB beginning in the middle of a block of the drive, a 512-byte
  one right before it. Three faults each: repaired, `RESTORE` gave the damaged disk back, repaired again the same; whole for `fscheck.py`; only files that were hit are missing or have other contents.
- The same partitions under OpenKick 1.0.1: everything read right, written up to 96 % full, deleted, the partition before untouched; 3.2.3 reads what OpenKick wrote.
- **Headers stay in memory (0.5):** with blocks larger than 512 bytes every header and list was fetched about six times, a whole block each time. Now it is kept, without the longest run of zeros in it: a few hundred bytes instead of
  16 KB. An eighth of the free memory at most, given back when it is needed elsewhere. The check of the partitions above on the A4000: 16 KB 38 to 14 s, 8 KB 19 to 7 s, 2 KB 5.3 to 2.9 s. 72 disks damaged in the same way: text, disk
  and undo file the same as from 0.4 (root and boot block not among the damage there).
- **Not tested on a real machine:** 4 and 32 KB; large blocks on a partition larger than 60 MB. The memory for large partitions is calculated.
### Beyond 4 GB

`bigtest.py`: a 5 GB disk on the emulated A4000's IDE, partitions of 295 MB over the border (`AX:`) and wholly beyond it (`BX:`). `tests/bigdrive.c`, a small device in front of scsi.device, knows only NSD, only TD64, both, or
neither, and counts. The front of the disk, where wrapped offsets would land, and the neighbours of the partitions hold random bytes: all outside of the partitions is compared before and after. A DiskRepair built
on purpose to write with wrapped offsets is found by it.

| | |
|---|---|
| damaged headers, checksums, lists and a block in two files, on both sides of the border, and three blocks of the map; NSD, TD64, both | repaired; every file that was not hit is right, for `fscheck.py` and copied by our file system; `RESTORE` gives the damaged partitions back bit for bit; nothing outside changed |
| the same under 3.2.3 (its scsi.device and file system) | right, but without damage to the map: with it 3.2.3 did not answer when the check began, probably its requester at mounting (see above; the screen was not looked at) |
| neither NSD nor TD64; also 3.1's own ROM with its scsi.device | refused, with REPAIR too, nothing written, no undo file left |
| a partition of 30 GB with 318 files, one of 295 MB behind it (at 30 GB), NSD | 32 MB of memory: the large one refused, disk unchanged. 1 GB: five wrong checksums and three damaged blocks of the map repaired, all files right (`hdfill VERIFY`, `fscheck.py`), nothing in the first 4 GB but the boot block. In one run 64 MB was enough for this repair, too |

Real A4000 (68060, 3.2.3 with its own scsi.device and file system, 32 GB CF card on the IDE port), one partition over the border and one at 30 GB: wrong checksums in five files' headers and a drawer's of each (`tests/hurt.c` on
the main branch) were found and repaired, the blocks are bit for bit as before; `RESTORE` brought the damage back exactly, a second repair removed it; all files of the five partitions right afterwards, also those at the front of the card, where wrapped offsets would
land. 3.2.3 puts up a requester when it meets the damage; Cancel, and the check goes on.

Not measured: SCSI drives and their drivers, a full large partition, on a real machine damage to the map of free blocks.

**Open:** a file from its OFS data blocks alone; sectors that cannot be read (handled, but not tried on a bad disk);
time on a large partition: every block is looked at several times, even if it is free (30 GB, almost empty, emulated 68030 at 100 MHz with JIT: 5 minutes for a repair).
