# DiskSetup: partitions and formats hard drives (begun)

`make out/DiskSetup`, 583 KB, 68000, needs Kickstart 2.04 or later; for OpenBench, on disk, not in the ROM. It has a window (start it without arguments) and a command line.

It is AmiPart by John Hertell, version 1.1 Beta1 (`third_party/amipart`, MIT; `UPSTREAM.txt` says what was taken) with a new name and an **Install** of ours: a whole drive made ready for a system in one go.
Everything else AmiPart can do is still there: single partitions, growing, shrinking, moving, copying, saving the table, scripts (`third_party/amipart/cmdline.txt`, `FEATURES.txt`).
pfs3aio 19.2 by Toni Wilen is inside the program. This product includes software developed by Michiel Pelt.

    DiskSetup                                                the window: driver, drive, then Install...
    DiskSetup DEV=scsi.device:0 PREPARE                      says what would be lost and what would come; writes nothing
    DiskSetup DEV=scsi.device:0 PREPARE FORCE                does it, FFS
    DiskSetup DEV=scsi.device:0 PREPARE TYPE=PFS3 SYSSIZE=500 FORCE
    DiskSetup DEV=scsi.device:0 PREPARE TYPE=SFS FILE=L:SmartFilesystem FORCE

| | |
|---|---|
| `TYPE` | `FFS` (`DOS\3`, the default), `OFS`, `PFS3`, `SFS`, `SFS2`, or `DOS0` to `DOS7`. `DOS4` and `DOS5` need version 39 of the file system, `DOS6` and `DOS7` version 46 |
| `FILE` | the file system's file. SFS needs it, it is not part of the program; for FFS a newer version than the ROM's can be given. It goes into the partition table |
| `SYSSIZE`, `WORKSIZE` | megabytes, or `500M`, `2G`, `MAX`. `WORKSIZE=0`: one partition |
| `NAME`, `WORKDEV` | the partitions' names; else `DH0` and `DH1`, or the next two that no other drive has |
| `SYSVOL`, `WORKVOL` | the volumes' names; else `System` and `Work` |
| `BLOCKSIZE` | of a file system block; else 512, and more for FFS above 4 GB |

The layout if nothing is said: a drive under 300 MB gets one partition. Else the system gets a quarter, 100 to 1000 MB, and `Work` the rest. The system's partition boots and always ends below 4 GB.
SFS partitions have at most 124 GB.

**Quick Setup** is AmiPart's own short way, a button in the window of a drive that has no partition table (nor a PC one with entries, nor a FAT file system). One click writes a table with one bootable FFS partition
and formats it, just under 2 GB with Kickstart 3.1 or OpenKick, the whole drive with a newer Kickstart. On a blank drive it asks nothing. The first 68 KB are read before: if they are not one and the same byte throughout, or cannot be read,
a question comes first, because the drive may hold data of another computer, a Macintosh for example; `Cancel` writes nothing. Data that begins only behind the 68 KB is not noticed. `Install...` shows first what is lost, takes other file systems, and makes two partitions.

Return codes: 0 done, 5 nothing written because `FORCE` is missing or the line is wrong, 10 it cannot be done.

## How it is safe

- **It says what is lost**: the drive, its size, every partition with the name of its volume, PC partitions, what DOS has mounted. In the window this comes again as a question of its own; Return, Esc and closing the
  window mean Cancel. In the shell nothing happens without `FORCE`.
- **A drive in use is refused**: when `SYS:` or another assign leads to it, or when a drawer or file on it is open. The file systems do not show their locks from outside (and pfs3aio ends in spite of a locked
  drawer), so all volumes of the drive are inhibited first: one with locks then stays in the DOS list. If there is one, all of them work on. All are away before anything is written.
  A volume that is inhibited already, as after `GROW ... NOUNMOUNT`, does not show its locks any more: it counts as in use until the next restart.
- **Beyond 4 GB** only when the driver has commands for it (NSD with both `NSCMD_TD_READ64` and `WRITE64`, or TD64), does not show the front of the drive again at 4 GB, and the file system can do it (FFS from version
  44, OpenKick's, PFS3, SFS). Otherwise the rest stays free, and the list says why. After the table is written block 0 is compared with the one at 4 GB.
- **A boot partition too far out**: with Kickstart 3.1 and older, and with OpenKick, Add, Edit, Move, `ADDPART`, `GROW` and `CHECK` warn when a bootable partition ends beyond 4 GB (PFS3: 7.87 GB). It is only a warning.
- **Too little memory** to read the drive's table completely: the drive is not opened, and nothing is written, also not by Install.
- After each format the volume's name is read back and the partition table compared.
- **Another start disk**: when the machine started from another hard disk and that one's boot priority is 0 or less, the list says that the machine may start from the new drive instead. The new drive's priority is 0 all the same. Nothing is said when the system came from a floppy disk or a CD.
- **PC disks**: a new table (`INIT`) says first when the disk has PC partitions, a GPT or a FAT file system. `ADDMBR` and Edit also work on a PC disk without an RDB; they refuse a GPT disk and one whose RDB is damaged.
- A file that is not the chosen file system is refused, so SFS cannot get into the table as FFS.

FFS of Kickstart 3.1 and of OpenKick does not know the packet that ends a file system. Its process stays, without a disk, until the next restart. That is harmless.

## How it is built

No C library: `start.S`, `mem.c` and `math.S` in `src/disksetup` have what is needed. `prepare.c` plans and writes, `prepwin.c` is the window. The same source also builds as a PC program for disk images
(`third_party/amipart/host`), which the tests use.

**The compiler: `-fbbb=-` is needed.** With Bebbo's late optimizer gcc 6.5.0b wrote `move.w d0,(a2)+` and then went on using `a2` as if it had not moved: the list of drivers was empty.
`-fno-auto-inc-dec` and `-fno-ivopts` do not help against this, and `regcheck.py` and `halfcheck.py` do not find it.

**Ctrl-C** cannot end the program halfway: libnix, which does that, is not in it. AmiPart asks for Ctrl-C itself where stopping is safe (images, long scans). `PREPARE` goes on to its end (tried once, with `Break` while it ran).

Changes to AmiPart itself: its name and the About text; `PREPARE`; the button `Install...`; the question before Quick Setup erases a drive that is not blank; a volume whose file system knows no `ACTION_DIE` can be taken away when nobody holds it (AmiPart could not do this with
FFS 3.1); the ROM's FFS is filled in when a partition is mounted, which OpenKick's DOS does only at the start.
The window with the drives is as wide as its longest line, and the lists of drivers, drives and copy targets cut a line that is wider than the screen; before, it was drawn over the scroller (`tests/setupwide.py`).

**PFS3 and Inhibit.** pfs3aio 19.2 starts its timer again after an inhibit has ended, also when the old request is still under way. OpenKick's timer.device up to 40.100 then lost a request of another volume or program,
which waited forever. Repaired in 40.101 (`timer.md`, "Requests that are sent again too early"). ROMs made before that still have it, and with 3.1's ROM the last thing written can stay off the disk. DiskSetup therefore
takes the volumes away without letting them go in between, and when it has to refuse it lets PFS3 go after 3 seconds.

## AmiPart's review, checked again

`REVIEW-*.md` in `third_party/amipart` is upstream's own review. Its critical and major points were compared with the source we took:

| | What it was | Now |
|---|---|---|
| F-1 critical | moving a partition wrote beyond 4 GB with wrapped offsets | fixed upstream |
| F-2 critical | the PC program wrote SFS bitmaps with the bytes in the wrong order | fixed upstream; `difftest.py` with our build: all the same |
| F-3 | `BLOCKSIZE` made partitions that overlap | fixed upstream |
| F-4 | the window grew FFS but did not write the table | fixed upstream |
| F-5 | copying a partition called a progress function of another kind | fixed upstream |
| F-6, F-10 | texts longer than their buffers | fixed upstream |
| F-7 | a move that failed after the copy left no valid table entry | fixed upstream |
| F-8 | the table could not be written after growing or shrinking: not handled | fixed upstream |
| F-9 | a damaged table was written back shorter | fixed upstream: refused |
| F-11 | the PC program made empty image files | fixed upstream |

Upstream says that the smaller points F-42, F-46, F-50 and F-52 are unchanged; so they are here.
Beyond 4 GB its reads and writes go through NSD or TD64; with neither, `CMD_READ` and `CMD_WRITE` are refused there, not wrapped.

## Tests

    python tests/setuptest.py [NAME...]          prepare, copy a system, start from it, copy back; SFS=FILE
    python tests/setupcase.py [NAME...]          what must be refused; drives beyond 4 GB
    python tests/setupwin.py [HEIGHT...]         the window, with mouse and keyboard; pictures in out/shots
    python tests/setupmbr.py [NAME...]           PC disks: Edit in the window, ADDMBR, INIT, PREPARE
    python tests/setupadd.py [NAME...]           the windows Add and Edit for one partition; pictures in out/shots
    third_party/amipart/test                     AmiPart's own (WSL, vamos)

All in Copperline, on drive images made for the test, with the final program. A4000 means a 68030, run faster than a real one; ROM 3.1 unless it says OpenKick.

| `setuptest.py`: three starts each; the system copied to the new first partition and started from it, 361 files copied and compared, the file systems checked on the PC | |
|---|---|
| A4000, 400 MB: OFS, FFS, FFS with drawer cache (`DOS5`), PFS3, SFS 1.279 | ok |
| the same with OpenKick's ROM: OFS, FFS, PFS3, SFS | ok |
| A1200 (68EC020, 8 MB): FFS, PFS3 | ok |
| A4000, 20 GB: FFS and PFS3 with OpenKick; FFS with 3.1, which stops below 4 GB | ok |
| A600 (68000, ROM 3.1), 400 MB: FFS, PFS3 | ok |

| `setupcase.py` | |
|---|---|
| `inuse`: refused when the system runs from the drive, an assign or a current drawer is on it, or a file is open (3.1 and OpenKick) | ok |
| `held`: the same for PFS3 and SFS; afterwards the volume can be written to, and once it is free the drive is prepared (3.1 and OpenKick) | ok |
| `workbench`: Workbench is running and shows the drive's disks, none of them open: prepared all the same, FFS and PFS3 (3.1 and OpenKick) | ok |
| `grown`: a volume grown with `NOUNMOUNT` while a drawer on it is somebody's current one: `PREPARE` and `DELPART` refuse (3.1, OpenKick, 3.2.3; and on the A4000 with 3.1 and 3.2) | ok |
| `startdisk`: the warning with a start disk of priority 0 and -5; none with 5, and none when the system did not come from a hard disk | ok |
| `startfloppy`: no such warning either with the system on a floppy in DF1: (priority -10) | ok |
| `length`: a wrong length (9, 0, 200) in front of the driver's name in the values of drives that are in use, as the ROM of the Blizzard 1230-II's SCSI kit makes it: refused, nothing written. Before, `PREPARE FORCE` erased the drive the system was running from | ok |
| `again`: a drive with five mounted partitions, prepared with PFS3, then FFS twice, with files copied in between and no restart; the last files are right (3.1 and OpenKick) | ok |
| `wrong`: 14 wrong orders, each refused with nothing written | ok |
| 20 GB drives whose driver has NSD, TD64, both, or neither; FFS and PFS3 | ok. With neither the partitions end at 4096 MB; no write went beyond the drive |

`setupmbr.py`: Edit of a PC partition of type 0x07, 0x76 or 0x83 keeps type and blocks, without an RDB and (0x07) with one; before this, 0x07 beside an RDB became FAT32. On a GPT disk Edit, `ADDMBR`, and `INIT` and `PREPARE` without `FORCE` write nothing.

`setupadd.py` (AmiPart up to fe30b8b, ROM 3.1, a 3 GB drive): Add with PFS3 gets blocks of 512 bytes and is formatted and mounted; before this the window suggested 2048 there, and PFS3 was not formatted. An End typed without Return counts.
Edit: `Bootable` off asks for no restart, another name does. AmiPart's `guitest.py` with our source, without the Install window: 43 of 43; with our source before these changes 12 fail.
Once, with three emulators started together, all three failed; the picture looked at (pfs) stood still at "Testing unit 1...", before the drive's window. It did not come back in 13 later runs; the cause is not known.
On the command line `ADDPART TYPE=PFS3 BLOCKSIZE=1024` still writes the table before it says that it cannot format that; without `BLOCKSIZE` it is 512. `ADDFS TYPE=PFS3` without `FILE` enters only the name, not the file system.

`setupquick.py`: Quick Setup on an empty 3 GB drive, with the ROMs of 3.1 and OpenKick: one partition, usable at once, a file copied to it and back is the same, and the button is gone afterwards; a drive with partitions has no such button. A drive that starts like a Macintosh's is asked about: `Cancel` leaves it as it was (3.1), `Erase` sets it up (3.1 and OpenKick). The boot limit's warning on a 10 GB drive with 3.1: right in 5 of 5 cases.
All of the tests here were run again with AmiPart 1.1 Beta1. AmiPart's own then: `guitest` 55 of 55 (without the Install window), `enginetest`, `rescuetest` and `reviewtest` pass. With the question of Quick Setup `guitest` has 71 checks, all pass; without it 12 of them fail. `enginetest` and `rescuetest` were run again. Not tried: running out of memory.

`setupwin.py`, screens of 640x200, 640x256 and 640x512 with topaz 8: Return, Esc and Cancel write nothing, `Erase the drive` does it. The pictures were looked at; nothing is cut off.

AmiPart's own tests with our build: `enginetest`, `rescuetest`, `difftest` and `testloop` (40 of 40) pass; `fmttest` 10 pass, 8 skipped (amifuse is not installed); `reviewtest` 364 pass, 7 fail, all seven because its
SDL window program was not built (with the newer source: 8 fail, for the same reason). `regcheck.py` and `halfcheck.py` name places, all looked at, all harmless.

**The first PFS3 copy on the A1200 failed** with "not enough memory" on the 9 MB file: `Copy` reads as much of a file as fits into memory, and pfs3aio found none left. With `Copy BUF=200` it works, and the test does that now.

`Info` of 3.1 shows wrong (negative) sizes for partitions of about 4 GB and more. The partitions are right.

## The real A4000

68060, 3.2.3 with its own scsi.device, 32 GB CF card (29.8 GB) on the motherboard's IDE, through the command line:

- The card had five mounted FFS partitions; shown rightly, taken away, and the card prepared with FFS, then SFS, then PFS3: each time a system of 1000 MB and `Work` of 28.8 GB, usable at once without a restart. Files written, changed and
  compared on both FFS partitions, on both of SFS, and on `Work` of PFS3 (`hdfill`): 0 wrong. SFScheck and DiskRepair found the disks in order.
- With an assign on `Work` it refused, nothing written.
- Then single partitions with `DELPART`, `ADDFS`, `ADDPART`: 60 MB each of OFS at 100 MB, FFS over the 4 GB border, PFS3 at 8 GB, SFS at 28 GB; mounted at once, filled, and used for DiskRepair and DiskDefrag.

- The windows on its own Workbench (800x600, graphics card): the drivers, the drives of scsi.device (the card and the CD drive), and Install, which showed the four partitions to be erased and the two new ones; then Cancel. The writing was done from the command line only.

## Not tested

- Quick Setup's question with a whole Macintosh or Linux drive, and with one that cannot be read.
- Starting a real Amiga from a drive it prepared (in Copperline it was).

- Other controllers and drives, SCSI, and real Amigas other than the A4000.
- Kickstart 2.04 and 2.05.
- AmiPart's own windows for growing, shrinking and moving, except by its own tests on images; its catalogs.
- Install with fonts other than topaz 8, with the file requester for SFS, and drives with more partitions than fit in the list.
- A drive that fails or is pulled out while it is being prepared.

The version with AmiPart's changes up to c5fec9d, 3.2.3, the same card with a PC partition table written to it for the test (type 0x07, 48.8 MB):

- Without an RDB: `ADDMBR` added an Emu68 partition and refused one that overlapped; `DELMBR` removed it; `INIT=NEW` and `PREPARE` without `FORCE` said what would be lost. With the card's old partitions still mounted `INIT` refused.
- With a GPT: `ADDMBR` refused, `PREPARE` named the GPT.
- In the window: Edit kept type 0x07 and the cylinders, without an RDB and with one; `Add MBR Partition...` from the menu offered the free part, 102 to 62040, and added it as Emu68.
- Then the card's own table was put back with `RESTOREEXT`: the same as before, and DiskRepair found all four partitions in order.

**Install in the window to its end, and a start from the drive** (3.2.3, the same card, four mounted partitions on it):

- `Install...`, `Erase the drive`: both partitions could be used after about 20 seconds, FFS, 1000 MB and 28.8 GB (2 KB blocks).
- The machine's whole system copied to the first partition, 4302 files, 95 MB; compared with `tests/treecmp.c`: all the same.
- After a restart (without switching off) the A4000 started from the card, with network and Workbench. `PREPARE FORCE` then refused: the running system is on it.
- Its own disk has the same boot priority, 0; the card was asked first. **A drive prepared this way can take over the start of a machine that has another boot disk.** Install and `PREPARE` say so since then. Seen on the same machine in the window and in `PREPARE`, up to the question; nothing was erased for it.

**Add and Edit in the window**, AmiPart's changes up to fe30b8b (3.2.3, the same card, three PFS3 partitions on it that had to stay):

- Add: 4096 bytes suggested for FFS on 29.5 GB, 1024 after an End was typed without Return (1.6 GB), 512 with PFS3. A second one, FFS: End typed, then OK at once: kept, 492 MB, 512 bytes. Write formatted and mounted both without a restart.
- A file of 592 KB copied to both and back: the same. DiskRepair found both in order.
- Edit: `Bootable` on, Write: no question. Another name: "Reboot now"; `Later`, and the old name written back.

**AmiPart 1.1 Beta1** (3.2.3, the same card):

- `DELPART` took five mounted partitions away, `CLEARRDB` the table. Then **Quick Setup** in the window: one partition over the whole card, 29.8 GB, FFS with larger blocks, named `DH3` because `DH0` to `DH2` belong to another drive; no restart. 21 files copied to it: the same. The button was gone afterwards.
- `ADDFS` for PFS3 and SFS, `ADDPART` for OFS, FFS over the 4 GB border, PFS3 and SFS: formatted and mounted at once. With `BOOTABLE` on the FFS one no warning, as it should be with 3.2.3.
- **Quick Setup's question** (added later): the first 68 KB of a Mac OS 8 hard disk, of a CD with a Macintosh partition map and of an ext4 file system written to the card, one after the other: asked each time, and after `Cancel` the first 1008 blocks were the same.
  `Erase` set the card up, 19 files copied to it were the same. After `CLEARRDB` it asked because of what was left behind the table; with 68 KB of zeros one click, no question.
