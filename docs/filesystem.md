# The disk file system (`filesystem`, OFS and FFS), begun

Our replacement for 3.1's `fs 40.1` (24,480 bytes): `src/filesystem/`. Written from the NDK headers, the published disk format and tests against the original, which was not disassembled.
**Reads and writes, on a real floppy too. In test ROMs of its own, tried on hard disks in the emulator and on a CF card in a real A4000: still only for disks that may be lost.**

| Part | |
|---|---|
| all kinds, `DOS\0` to `DOS\7`: OFS, FFS, international names, directory cache, long names (3.2's, up to 106 letters); hard and soft links | done |
| disk changes, `ACTION_INHIBIT`, locks and files of a disk that is not in the drive | done |
| writing, making, deleting, renaming, links, attributes, relabel, format | done |
| a disk that was not finished (power off, reset): its bitmap is made anew | done |
| partitions over and beyond 4 GB, with a driver that has NSD or TD64 | done |
| notify, record locks | done |

33.6 KB with relocations (3.1: 24.5 KB), one 68000 build. As a segment it begins with its length, so it starts with `dn_GlobalVec` -1 like `L:FastFileSystem` and with 0 like the one in the ROM.
`ffs.mod` is the file; `ffsrom.mod`, for a ROM, has one more long word in front: `rt_Init` has to point at the word for the next segment (0). Our dos.library starts it without that word, 3.1's does not.


**No `-msmall-code` for this module:** it is longer than 32 KB. For a call that is too far amiga-gcc's linker makes a stub, and for a `static` function the stub goes to the start of the object file instead: `held()` became
a copy routine, address 4 was overwritten and the machine hung as soon as files were deleted. `tools/cc.sh` now stops the build then; `tests/radfill.py` shows it.

## Long names: `DOS\6` and `DOS\7`

3.2's disks with long names, OFS and FFS. The layout was read from disks that 3.2's file system made. The root block is as always; in all other headers:

| Long word from the end | |
|---|---|
| 46 | 112 bytes: name and comment, one BSTR behind the other. 106 letters for the name at most |
| 18 | a comment that does not fit there: the number of its own block. Type 64, own number, the header's number, 0, 0, checksum, then the comment |
| 15 | the date (at 23 on other disks) |

The names are hashed as on international disks. As 3.2, and only on these disks: a comment for a link belongs to the link, not to the file.

Tests: `python tests/fstest.py make 6 7`, then `python tests/fstest.py ours 6 7 :GROUP`. They compare with 3.2's `L:FastFileSystem`, which has to be in `roms/FastFileSystem47`. Names from 1 to 120 letters
and comments that grow and shrink past what fits are the same. What differs is the same on `DOS\3` (3.1 and 3.2 are not alike there), and `ExAll()`: 3.2 has "(0)" for a comment in its own block, ours has the comment.
A disk that was filled by 3.2 on a real A1200, 1,124 entries, was listed the same.

3.1's `C:Info` calls such a drive unreadable, because it does not know the type; the drive works. DiskRepair and DiskDefrag do not know long names yet and say so.

## Inside

- **Listing** reads each header once: of all hash chains the block with the lowest number comes next, then its follower takes its place, so the heads go one way. 3.1's order is the same. With a directory cache
  the cache's order, without reading headers.
- **A checksum is taken when a block comes from the disk**, not at every use.
- **Files read in small pieces** (under 4 blocks, one after the other): 8 blocks at once (on a floppy up to the end of the track) into memory that is given back two seconds later, with the motor. 3.1 asks the device for each block.
- **Jumps in large files**: an open file remembers up to 32 of its list blocks, spread evenly; 3.1's way was not measured with large files.
- Locks and open files hang on their volume. When a disk goes, they stay in `dol_LockList`; the drive that gets the disk next takes them all.

## How it writes

- Changed blocks stay in the buffers. They go to the disk when the drive has had nothing to do for a second, after 5 seconds without a rest (15 on a floppy: the way to the root and back takes two), with `ACTION_FLUSH` or `ACTION_INHIBIT`, or when a buffer is needed.
  Order: new blocks first, then what points to them, each time from the front to the back with neighbours in one request. Whole blocks of an FFS file (4 or more) go straight from the program's memory.
- **Floppies are written in whole tracks**: when a buffer is needed, first an old one that need not be written; else the full tracks of new blocks go out, the last one waits until it is full. Requests end where a track ends.
  A list block goes to the disk when it is complete: the next one is taken a step early, so the drive need not come back. Data that are on the disk make room first, headers stay for the next `List`.
- **A freed block gets nothing new while the disk still has its old use** (`gone`): before that, a power failure could leave a drawer whose entry was a data block; beyond repair.
- **The first change takes the word "bitmap valid" out of the root on the disk, the last write puts it back.** So a disk that lost its power says so.
- **Repair**: such a disk is gone through when it is mounted, a block at a time between the packets. Reading works meanwhile; a program that writes waits until it is done (3.1 finishes it first, too). Made
  anew: the bitmap, all directory caches; a file that was being written gets the length of its blocks. A block that two entries claim, or a damaged header: nothing is changed, the disk stays "validating",
  writes give error 213; `DiskRepair` (`diskrepair.md`) is for those. On OFS disks the last blocks of the one file that was being written may never have reached the disk: then that file gives a read error behind them, everything else is right.
- **Another disk is never written to.** Before each write the news of a disk change is looked at; if something was not on the disk yet, the user is asked for the disk until its root is the one that we left.
  Whoever answers `Cancel` loses what was changed in the last second (up to 5 without a rest, 15 on a floppy), a file that was just closed included.
  3.1 wrote the rest onto the new disk in the test (`swap`: a simulated device that, unlike a real drive, has no error for it).
- A deleted file with hard links: it takes the name and place of the newest link, its blocks stay where they are.

## In the ROM, and hard disks

It is in every image (`tools/release.sh`).

- A partition uses the file system in the ROM only if the disk's partition table (RDB) has no newer one for its type. PFS3 partitions, and FFS partitions with 3.2's FFS in the RDB, keep their own (tried).
- **New flash cards**: memory nobody has written to reads as `$FFFFFFFF`, which is also AmigaDOS's word for "no disk present". 3.1 passes it on, and `Format` then refuses the card. Ours says "not a DOS disk".
- The driver's name is read up to its 0, not by the length in front of it, as in 3.1: the ROM of the Blizzard 1230-II's SCSI kit counts wrong. The same when it looks for trackdisk.device and carddisk.device, whose disks change size (`python tests/devname.py ROM...`).
- **Beyond 4 GB** ours asks the driver once (NSD, then TD64), and only for partitions that end there. If it has neither, the partition is write protected: what lies before 4 GB can be read, `Format` and writing say "write-protected".
  3.1 starts again at the front in this case and writes into the partitions there (seen in the test).
- 3.1's scsi.device damages files over 128 KB on IDE if the RDB does not limit `MaxTransfer` (`RAW=1`); ours does not.

`python tests/hdtest.py ROM`: an emulated A4000 with a 512 MB disk, partitions `DOS\1`, `DOS\3`, `DOS\5`: format, copy the system there (466 entries), start from it with no other system disk, copy, delete, rename, join:

| | |
|---|---|
| ours installs and starts; 3.1 installs, ours starts; ours installs, 3.1 starts; 3.1 alone | all partitions whole, all files right, the same contents in all four |
| `cut`: the machine stopped dead at a random point, started again from the same disk | 87 times, at least 46 with a disk that was not finished: whole each time, the system's files right, writing goes on |
| `BIG=1`: a partition over the 4 GB border and one beyond it, NSD and TD64, 3.1's dos.library as well | right, nothing at the front of the disk touched |
| real 32 GB CF card in the PC's reader (Copperline `--host-disk`): partitions below, across and beyond 4 GB and at the end of the card (30 GB) | all four formatted; `hdfill` 0 wrong on the first three. The one at the end failed that day (the same in two readers): single runs of sectors come back with every second byte `$FF`, no error reported, and the card sometimes stops answering. A raw test through scsi.device alone, without a file system, shows the same on the card and nothing on an image file. After a full format in Windows and a write-and-compare of all 62,537,328 sectors without an error the card is right; why it was not before is unknown |
| the same card again: five partitions, `DOS\3` and `DOS\5`, from 491 MB to 10 GB, one over the 4 GB border, the last one ending on the last sector (30 GB) | formatted and filled by ours, 0 wrong; read again after a restart by ours and by 3.2.3, 0 wrong; checked from the PC, no fault; 38,301,984 sectors outside the partitions unchanged |
| real CF card, 447 MB `DOS\3`, in the PC's reader (Copperline `--host-disk`) | formatted, 407 files copied and read back right |

### CF card in a real A4000

68060, a 512 MB CF card on the motherboard's IDE: `CF0` 40 MB `DOS\1`, `CF1` 447 MB `DOS\3`, neither bootable. The hard disk stayed on its own PFS3. `hdfill` writes files whose contents can be
computed again, deletes, renames, overwrites and compares everything.

- Written by 3.2.3, read by ours: right, both partitions. Written by ours, one after the other and both at once: 0 wrong, `DiskRepair`: in order.
- **Reset while ours was writing on both partitions** (`hdreset.py`; after 7, 12, 17 and 25 s): both in order each time, files finished earlier unharmed.
- **Power cut while ours was writing**, once, 6 s into it: 3.2.3 started afterwards, both partitions in order, files finished earlier right.

Resets after 2, 4 and 14 s: the same. After 2 and 4 s nothing of the new files was there yet: what was written in the last seconds before a reset can be gone, the disk stays whole.

| CF1, seconds | 3.2.3 | ours |
|---|---|---|
| 240 small files written | 4.7 to 5.9 | **3.5 to 6.5** |
| 8 MB in 64 KB pieces | 10.1 to 11.3 | **5.0 to 8.3** |
| 1 MB in 500 byte pieces | 4.6 to 5.1 | 2.4 to 2.5 |
| 80 deleted and written anew, 80 renamed | 8.1 to 10.3 | 6.4 |

Two runs with 3.2.3, five with ours, each with its own scsi.device: a rough comparison. All partitions with 30 buffers.

### Small files in one request

`fsreal SPY file scsi.device` on the real card showed why small files were slow: ours sent the contents of many files first and went back for their headers, and the card then stopped for 50 to 140 ms. 3.2.3 needs almost twice
as many requests in all (9196 to 5408), but goes from the front to the back. Now, on hard disks, pieces of up to 32 KB wait in 64 KB of memory (given back when the drive rests; not used if less than 512 KB are free) and go to
the disk together with the headers and file ends between them (`stagein`, `stageout`). The order stays: new blocks first, then what points to them. Floppies: as before, whole tracks.

`python tests/hdspeed.py REFERENCE.rom OURS.rom` counts the requests in the emulator. Writes for the 240 small files: 3.1 596, ours 68 (465 before this change).
The first version counted a list block twice when a large piece came after small ones, and forgot the last changes; `fsbig.py` and `hdtest.py` found it. Since then: 72 power cuts (`hdtest.py ... cut`), `fstest.py`, `fscrash.py`,
`fswrite.py`, `fsbig.py`: right.

### Large files

The traces of the real card showed single blocks written late, about 100 ms each: list blocks (one for every 72 blocks of data) that had gone out before they were full and had to be written again. Now a list block, and the header
of a file that is still open, wait until they are complete (`full`, `later`), and large pieces join the waiting ones up to 128 blocks. Late single writes for 8 MB in the emulator: 31 before, 4 now.
Right again: 90 power cuts, `fstest.py`, `fswrite.py`, `fsbig.py`, `hdtest.py`; on the real card two resets while writing (6 and 13 s) and one power cut during a start.

### The real A4000 starts from it

`CF0` (`DOS\1`) made bootable, priority 1, with a 3.2.3 and an OS 3.1 system: 3.2.3 starts from it with its own file system, OpenKick with ours, to Workbench, about 27 s. Two things were in the way, neither in the file system:
`scsi.device` did not know the bootable flag (`scsi.md`), and the card first had no `OpenKick` drawer. Without that boot list there is no 68060 support; the machine came up slowly, counted 214,000 level 6 interrupts in 14 s when the
network started, and froze soon after. **A disk that is to start OpenKick on the A4000 needs `OpenKick/Boot`, `OpenKick/Libs` and `OkMMU`.** Why the interrupts did not end without it was not looked into.

### Notify and record locks

Asked first: 3.1's file system and 3.2.3's (47.115), with the same packets. Where 3.2.3 goes further than 3.1 ours does as 3.2.3; what both do wrong is right in ours. **Who hears of what:**

| | file | its drawer |
|---|---|---|
| closed after writing (also 0 bytes, also through a link), once per file handle that wrote | yes | yes |
| closed after it only became shorter (3.1, 3.2.3: no) | yes | yes |
| opened, read | no | no |
| new drawer, new link, deleted (3.1: only the deleted file itself) | yes | yes |
| protection, comment, date, owner (3.1: no) | yes | yes |
| renamed: old name, new name, both drawers; one message each (3.1, 3.2.3: two for the drawer when it stays there, none if only capitals change) | yes | yes |
| a drawer above it is renamed (3.1, 3.2.3 go on reporting changes of the file under its new name) | yes | |

- A request knows the block that its name stands for, and is looked up again after every change of names: so a name in a drawer that is made later works (3.1: never). It belongs to its disk: another disk in the drive is silent, and with the first one back it goes on.
- `NRF_WAIT_REPLY`: one message at a time; if something happens meanwhile, one more after the reply. `nr_MsgCount` counts down with each reply (3.1, 3.2.3: only with `NRF_WAIT_REPLY`). `nm_Code` and `mn_Length` are filled in.
- Removing a request that was never added: error 205. 3.1 does not come back from that.
- **Record locks** belong to the open file and go when it is closed; 3.1 and 3.2.3 keep them after that, so that others with the file open are kept out for good. Offset and length have no sign, as in 3.2.3, and a lock that would go past 4 GB ends there: with length ~0 it is the whole file (3.1: keeps nobody out).
  All that can be granted is granted, in the order they came; 3.1 wakes one per release. Whoever waits has a timer of its own. A length of 0 locks nothing.
- Tests: `:notify :notdisk :notkind :records :lost` (memory after 120 rounds) against `tests/fsnotify/`, which was looked through line by line against both systems (`LEARN=1` writes it anew); `:watched_N` 400 random operations with 12 requests: the disk as without them.
  `out/notereal DRAWER` (`tests/notereal.c`) through dos.library: on a real A4000's CF card 0 wrong with ours, 2 with 3.2.3 (a lock that outlives its file).

## Where ours differs on purpose

- Blocks in use: 3.1 counts one or two more or less by two unused bits at the end of a floppy's bitmap (they are set by its own Format, not by 1.3's); ours counts what the bitmap says and the root block, as 3.2 does.
- **OFS files that get longer in a second go**: 3.1 starts to count the data blocks at 1 again, does not link the last old one with the first new one, and after overwriting had up to 77 blocks in use marked as
  free. Ours are in order. FFS disks of 3.1 were whole in all these tests.
- `Open(softlink, MODE_NEWFILE)`: error 233 on all disks, so that dos.library follows the link. 3.1 has 203 on FFS disks and nothing can be saved through a link.
- `ACTION_FORMAT` with a type that is none of `DOS\0` to `DOS\7`: error 210. 3.1 writes it, and has no disk afterwards.
- A disk that cannot be repaired: 3.1 shows another number of used blocks. A file whose blocks also belong to another one gives a read error in ours on OFS disks.
- A disk that ours has formatted: "used" is one less than after 3.1's format.
- A damaged block: a requester with the volume and the block, `Retry` or `Cancel`, in our own words.
- A file whose disk is gone can be closed. 3.1 says error 218 and keeps volume and memory.
- `ExAll()` fills the buffer. 3.1 keeps room for the largest entry possible (over 100 bytes) and with a smaller buffer answers "nothing, go on" for ever; ours error 303 when not even one entry fits.
- `ReadLink()` through a drawer link: the right length (3.1: one short). Buffer too small: -2, 3.1 writes past its end or cuts, not looked into.
- A name of 255 characters is not found. 3.1 gives a lock on the root.
- `ACTION_FLUSH`: answers yes; 3.1's answer is what was in the register.
- The same disk, name and date, in two drives: the second one's volume is not in the list until the first is gone.

## Kept as it is

A file without `r` opens, the first `Read()` gives error 224; block counts are size / 512 + 1, on OFS too; "used" is one short, as with disks that 3.1 has formatted; names cut at 30 characters; a colon in a packet's name only
cuts off what stands before it; a foreign disk has the state "validating" and its first long word as the type.

## Speed

Copperline, 68030, a disk in memory, so only the file system's own time counts (`:speed`):

| `DOS\1` | 3.1 | ours | requests to the device, 3.1 / ours |
|---|---|---|---|
| read 100,000 bytes at once, KB/s | 5175 | 4882 | 4 / 4 |
| 8192 at a time | 3906 | 3924 | 15 / 14 |
| 512 at a time | 828 | 920 | 195 / 27 |
| 100 at a time | 208 | 251 | 198 / 27 |
| `Lock` and `UnLock`, a second | 764 | 738 | 0 |
| entries listed a second | 1358 | 1333 | one each |
| jump and read 100 bytes, a second | 789 | 834 | about one each |

Writing, after which the disk is complete ("steps": cylinders that the heads move, simulated; two files of 100,000 bytes):

| `DOS\1` | 3.1: requests, steps | ours |
|---|---|---|
| all at once | 23, 116 | 19, 62 |
| 8192 at a time | 45, 118 | 39, 91 |
| 512 at a time | 407, 134 | 96, 283 |
| 100 at a time | 422, 186 | 98, 294 |
| 40 small files with protection bits | 237, 2324 | 76, 784 |
| delete them | 41, 262 | 54, 304 |
| 20 drawers | 32, 218 | 13, 197 |

On `DOS\0` 1587 requests against 102 with 512 bytes at a time. The processor time for small pieces is up to half as much again as 3.1's on FFS (22 against 15 ticks for 400 pieces), less on OFS.

**Slower than 3.1 with large files**, a partition of 300 MB (`DOS\1`, processor time only, ticks of 1/50 s, 3.1 / ours): 150 small files 47 / 64, a file of 3 MB 140 / 180, jumps and reading 240 / 236, 3 MB cut
to 1 MB 2 / 22, `SetFileSize` to 25 MB 32 / 54, cut to 20 MB 18 / 54. Ours frees and takes blocks one by one there; to be done in runs.

Reading, OFS: 100,000 bytes at once 1052 against 1722 KB/s, 205 requests against 26. Not measured on a real drive.

When a disk or a memory card comes in, the drive's size is asked for (`TD_GETGEOMETRY`, trackdisk.device and carddisk.device only) and written into the drive's values, where Format finds it.

## Tests

    tests/fsbuild.sh (WSL), make out/ffs.mod
    python tests/fstest.py make              3.1 formats and fills a disk of each kind: out/fs/DOSn.adf
    python tests/fstest.py ref [TYPE...]     3.1 twice: does it agree with itself?
    python tests/fstest.py [TYPE...] [:GROUP...]    3.1 against ours, packet for packet; three kinds a minute. :rnd_7, :speed, :small (ours only), :start (what the device is asked for)
    python tests/fsmount.py [TYPE...]        a floppy in DF0:, mounted again as XX: with ours: List and Copy; MODEL="A500Plus 68000"

    python tests/fstest.py [TYPE...] :write   writing: the same work, then the disk read back, and tests/fscheck.py goes through both images
    python tests/fsspeed.py [TYPE...]       seconds for the same work on the emulated floppy drive, 3.1 and ours; SPY=1: each request to the drive
    python tests/fscheck.py IMAGE...         is a disk whole? Independent of src/filesystem: tree, sums, chains, tables, links, cache, bitmap
    python tests/fscrash.py [TYPE...] [@SEED] [N...]   the power fails after N writes; mounted again, is the disk whole?
    python tests/fscrash.py back [TYPE...]   3.1 reads what ours has written
    python tests/fsbig.py [TYPE...]          a partition of 300 MB
    python tests/fswrite.py [TYPE...]        a floppy through trackdisk.device: 3.1's Format, Copy, Rename, Delete... on ours, then read by 3.1

All in Copperline:

- 144 groups, 24 on each of the six disks: the same as 3.1's but for the points above, and `fscheck.py` finds every disk of ours whole, except the one that is damaged on purpose (`repair 2`: 3.1 cannot repair it either).
  Random work with links (`:rndl_N`, three seeds on `DOS\0`, `1`, `5`): ours whole nine times; 3.1 hung in two of the nine.
- 3.1 reads what ours has written: the four kinds tried (0, 1, 4, 5) the same but for the number of used blocks after a relabel.
- Power failure: 20 points on five kinds of disk. 16 whole after the repair; the other 4 are OFS with the one file that was being written cut short on the disk, see "Repair".
- `fswrite`: all six; 68000: 0, 1 and 5; `DOS\1` with all tracks formatted. `fsmount`: 68030, all six. `fsbig`: 1 and 5 whole, contents the same; 4 did not finish in time on either side.

- **Real floppy, A4000, file system in the ROM** (`fsreal.py 1 0 5 theirs`): `DOS\1`, `0`, `5` formatted, written, renamed, deleted: 34 files each, all right, disks whole. 3.1 leaves the output of `Execute >file` empty, so the script writes its times itself now.
- **Real floppy, A4000 (68060, 3.2.3), DD disk** (`fsreal.py`): mounted as `XX:` with ours; formatted, written, renamed, deleted as `DOS\0`, `1` and `5`. 34 files each, all right, no bad track;
  3.2.3's file system lists the same. The same work with 3.2.3's own file system, seconds (3.2.3 / ours):

  | | `DOS\0` | `DOS\1` | `DOS\5` |
  |---|---|---|---|
  | quick format | 4.3 / 4.9 | 4.3 / 4.9 | 4.3 / 4.3 |
  | a file of 200,000 bytes | 16.4 / 17.4 | 17.8 / 16.4 | 17.3 / 16.9 |
  | 30 small files | 37.6 / 7.2 | 35.3 / 8.2 | 36.6 / 8.5 |
  | copies, rename, delete, links | 51.7 / 40.5 | 50.3 / 42.4 | 54.9 / 39.7 |
  | read 200,000 bytes | 9.4 / 10.4 | 8.9 / 9.1 | 8.9 / 8.7 |
  | list all, after reading | 0.8 / 4.8 | 0.8 / 4.3 | 0.4 / 1.1 |

  Before the whole tracks the first file took 31.9, 21.4 and 20.2 seconds, the small ones 16 to 18. Part of the time for the list is the last writing of the copies before it.
- **Emulated drive** (`fsspeed.py`, 3.1 / ours, seconds until the drive rests after the same work): 90.5 / 78.4, 96.1 / 72.4, 93.8 / 71.4 for `DOS\0`, `1`, `5`. After the last command ours writes for 2 to 4 seconds more: wait for the light.
- Power failure again with the whole tracks: 48 points on `DOS\0`, `1`, `3`, `5`: 45 whole after the repair, 3 OFS with only the file that was being written cut short.
- Once, after two runs of `fsreal.py` on the drive at the same time, the A4000 no longer answered the harness (pings were answered). Probably a requester: the same confusion in Copperline ends in "Not a DOS disk
  in device XX", which is right. Not proven. `fsreal.py` starts only once now, and mounts `XX:` anew each time (before, an old mount kept the old code).

**Blocks larger than 512 bytes** (`tests/fsblk.py`): 1 to 32 KB with all six types formatted and filled, whole for `fscheck.py`, every byte right, and 3.1 reads and writes the disks that ours has made. **A fault up to 1.0:** if a cylinder is
not a whole number of blocks (1008 sectors and blocks of 16 KB, 63 sectors and blocks of 1 KB), the partition began too early on the drive, inside the one before it. Now, as with 3.1 and 3.2.3, it begins at its sector, and only its size is
rounded down. Disks that the old version formatted that way have to be copied off with the old version first.
**A second fault, in the build:** with the long names the module became larger than 32 KB, while it was still compiled with `-msmall-code`; loaded from disk it answered every `Delete` with "object is in use".

**Not tested:** other real drives and machines, starting a real Amiga from a partition with ours, partitions of many GB filled up, the requester for a missing disk answered by hand, `DOS\2` in the power failure test.

## A disk goes, a disk comes

When the disk in the drive is changed, the file system sends an input event through `input.device`: `IECLASS_DISKREMOVED` when the old one is gone, `IECLASS_DISKINSERTED` once the
new one has been read (its volume is in the list then), also for a disk without a file system. Nothing for `Inhibit()`, `Format()`, `Relabel()` or a drive that is mounted later, as in 3.1.
It does not wait for the event: whoever handles it may want something from the file system. If two of our file systems share one drive, both send; with 3.1's the test saw one event.

    python tests/diskev.py ROM ROM      events and messages beside each other, and the Workbench with a disk, without, and with a blank one (out/diskev.png). BOOT=KICK: what the blank one starts with
    python tests/fsreq.py ROM           the requesters when a disk is taken out while it is read, and for a damaged block

## Stack

The process has 3,500 bytes (the deepest way needs 1.8 KB). A requester ("Please insert volume ...") goes through intuition and whatever is patched into it, so it runs on 6 KB that are allocated for that time only.
