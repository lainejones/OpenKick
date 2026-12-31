# OpenKick

A Kickstart for 68k Amigas, built by replacing the modules of a 3.1 ROM one by one. The same as 3.1 to old programs and games; modern only
where they cannot see it: memory use, speed, no crashes. What comes next: [docs/roadmap.md](docs/roadmap.md).

All modules in an OpenKick image are our own: no Kickstart 3.1 is needed to build or run one. Only the comparison tests need your 3.1 image. **None is
included, and none may be added:** no ROM images and no modules taken from them. Our own images do not go into the repository either.

**Make your ROM in the browser: [the ROM maker](https://lainejones.github.io/OpenKick/).** Pick your Amiga and what you want in it, and download the image.

**Want to use it?** [OpenKick 1.0.2](../../releases/tag/v1.0.2) has the ready images. How to start one, how to get back, what is tested, what to report: [docs/testing.md](docs/testing.md).

![The insert-disk screen](docs/insert-disk.png)

## Benchmarks

Ours against 3.1 unless it says otherwise. "Emulated" is Copperline. Tables in full, with the slower ones: the documents of each module.

| | 3.1 | ours | |
|---|---|---|---|
| **RAM:** write, 64 KB at a time | 6,243 KB/s | 17,655 KB/s | real A4000, 68060 |
| make 1,000 files in RAM: | 4,800 ms | 1,538 ms | real A4000, 68060 |
| **dos** `FGets` | 75 KB/s | 371 KB/s | emulated 68030 |
| `FRead`, 4096 bytes | 71 KB/s | 2,950 KB/s | emulated 68030 |
| `ReadArgs`, 4 options | 940 /s | 1,480 /s | emulated 68030 |
| `MatchPattern`, `~(#?.info)` | 6,140 /s | 3,220 /s | emulated 68030, **slower** |
| **layers** windows moved and sized | 465 | 211 | ticks, emulated 68030 |
| **graphics** `MakeVPort`, 100 times | 3,531 | 768 | raster lines, emulated 68030 |
| ellipse | 101,958 | 50,979 | clocks, emulated 68000 |
| 18 letters of text | 12,190 | 9,974 | clocks, emulated 68000 |
| triangle | 17,731 | 25,489 | clocks, emulated 68000, **slower** |
| **intuition** close gadget made and disposed of | 5,500 us | 345 us | emulated 68030 |
| window opened and closed | 34 ms | 12 ms | emulated 68030 |
| window opened and closed | 195 ms | 49 ms | emulated 68000 |
| window sized | 200 ms | 47 ms | emulated 68000, 3.1 also waits for the next frame |
| **maths** double sine | 6,620 | 738 | 7 MHz clocks, real A500, 68030 without FPU |
| double sine | 93 | 28 | 7 MHz clocks, real A4000, 68060 |
| double sine | 62 | 92 | 7 MHz clocks, real A1200, 68882, **slower**, but right to the last bit |
| **file system** 512 bytes at a time | 828 KB/s | 920 KB/s | emulated 68030 |
| 3 MB file on a 300 MB partition | 140 | 180 | ticks, emulated 68030, **slower** |

Graphics and intuition were timed in the emulator; the ROM with them runs on a real A4000. Not measured: a real 68000.

## State

Images for the A4000, A1200, A2000, A500/A600 and CD32. No module of 3.1 is left in them. About 4 KB in each are the same bytes as in 3.1, because programs rely on them: key tables, error texts, command templates, names, a few short list routines. **CD32:** our image is the 512 KB Kickstart only. The console's extended ROM, which plays the CDs, is still Commodore's; it stays in your CD32 and is not in our downloads. With SoftKick the image from the download runs as it is. An emulator needs your own copy of the extended ROM as a second file; the ROM maker puts both into one 1 MB image, for a replacement chip (not tried yet). Tried on a real A4000 (68060), A2000, A1200 and CD32 (68030); a real 68000 or 68040 not yet.

| Module | | Notes |
|---|---|---|
| strap, romboot, bootmenu | done | our own insert-disk screen and boot menu: [docs/strap.md](docs/strap.md) |
| utility.library | done | [docs/utility.md](docs/utility.md) |
| expansion.library | done | [docs/expansion.md](docs/expansion.md) |
| keymap.library | done | [docs/keymap.md](docs/keymap.md) |
| mathieeesingbas.library | done | the A4000's 3.1 one is broken, [docs/singbas.md](docs/singbas.md) |
| mathffp.library | done | in assembly; 3.1's crashes on a division by zero, [docs/mathffp.md](docs/mathffp.md) |
| mathtrans.library | done | on disk, in assembly, twice as quick on a 68000 and right to about the last bit, uses a 68881/68882, [docs/mathtrans.md](docs/mathtrans.md) |
| mathieeedoubbas.library | done | on disk, in assembly, rounds correctly (3.1 cuts off), any CPU, uses an FPU, [docs/doubbas.md](docs/doubbas.md) |
| mathieeedoubtrans.library | done | on disk, in assembly, IEEE answers to the last bit but a few hundredths, any CPU, own versions for the 68881/68882 and for the 68040/68060, [docs/doubtrans.md](docs/doubtrans.md) |
| mathieeesingtrans.library | done | on disk, in assembly, mathtrans' calculation with IEEE numbers, any CPU, own versions for the 68881/68882 and for the 68040/68060, [docs/singtrans.md](docs/singtrans.md) |
| ram-handler | done | up to three times as fast, [docs/ram.md](docs/ram.md) |
| icon.library, okicon.library | done | in the ROM: classic icons, GlowIcons, NewIcons and PNG, [docs/icon.md](docs/icon.md) |
| audio.device | done | in the ROM, [docs/audio.md](docs/audio.md) |
| timer.device | done | in the ROM, [docs/timer.md](docs/timer.md); testing with games: [docs/whdload.md](docs/whdload.md) |
| keyboard.device, gameport.device, input.device | done | in the ROM, [docs/input.md](docs/input.md) |
| console.device | done | in the ROM, [docs/console.md](docs/console.md) |
| con-handler (CON:, RAW:) | done | in the ROM, [docs/conhandler.md](docs/conhandler.md) |
| trackdisk.device | done | in the ROM, writes nearly twice as fast, [docs/trackdisk.md](docs/trackdisk.md) |
| Shell | done | in the ROM, more features if switched on (`&&`, pipes, line editor with Tab), [docs/shell.md](docs/shell.md) |
| misc, potgo, FileSystem, cia, disk, battclock and battmem.resource | done | in the ROM, [docs/resources.md](docs/resources.md) |
| file system (OFS, FFS, long names of 3.2) | done | in the ROM; ran from real hard disks, CF cards and floppies, [docs/filesystem.md](docs/filesystem.md) |
| DiskRepair | new | checks and repairs disks, with undo; a shell program, [docs/diskrepair.md](docs/diskrepair.md) |
| DiskDefrag | new | puts files in one piece, safe against power failures; a shell program, [docs/diskdefrag.md](docs/diskdefrag.md) |
| DiskSetup | AmiPart, changed | partitions and formats hard drives, and makes a drive ready for a system in one go; window and shell, [docs/disksetup.md](docs/disksetup.md) |
| graphics.library | done, runs on a real A4000 | regions, pens, bitmaps, blitter, lines and shapes, text and fonts, pixels and scaling, bobs and animation, colours and pens, copper lists of views, sprites, display modes and monitors, our own ROM font, [docs/graphics.md](docs/graphics.md) |
| layers.library | done | in the ROM, [docs/layers.md](docs/layers.md) |
| iffparse.library | done | in `LIBS:`, also without OpenKick, [docs/iffparse.md](docs/iffparse.md) |
| scsi.device | done, source in the IDESCSI project | [docs/scsi.md](docs/scsi.md) |
| openkick.boot | new | starts networking, RTG and CPU libraries from a list on disk, [docs/boot.md](docs/boot.md) |
| openkick.noclick | new | empty floppy drives do not click, [docs/resources.md](docs/resources.md) |
| openkick.diskretry | new | starts again when a TF4060 misses its disk, [docs/diskretry.md](docs/diskretry.md) |
| intuition.library | ours, runs on a real A4000 | classes, objects, images, screens, public screens, Preferences, windows, gadgets, input, menus, requesters, alerts; starts 3.1's Workbench, [docs/intuition.md](docs/intuition.md) |
| gadtools.library | done, runs on a real A4000 | gadgets, lists, palettes, menus, bevel boxes, [docs/gadtools.md](docs/gadtools.md) |
| ramlib | done, runs on a real A4000 | libraries and devices from disk, [docs/ramlib.md](docs/ramlib.md) |
| ramdrive.device | done, runs on a real A4000 | RAD:, the disk that is still there after a reset, [docs/ramdrive.md](docs/ramdrive.md) |
| workbench.library | ours | all of 3.1's menus and program calls, lists, translations, [docs/workbench.md](docs/workbench.md) |
| exec.library | done, runs on a real A4000 (68060), A2000 and CD32 (68030) | tasks, memory, messages, interrupts, reset, alerts, [docs/exec.md](docs/exec.md) |
| card.resource, carddisk.device | done, in the emulator so far | the card slot of the A600 and A1200, [docs/card.md](docs/card.md) |

On disk: okmmu.library ([docs/mmu.md](docs/mmu.md)), ok060.library ([docs/cpu060.md](docs/cpu060.md)) and ok040.library
([docs/cpu040.md](docs/cpu040.md), emulators only) in place of the 68060 and 68040 libraries, and SoftKick, which starts an image from disk
([docs/softkick.md](docs/softkick.md)).

Taking part: [CONTRIBUTING.md](CONTRIBUTING.md).

## Use

**Build the images:** Linux or WSL with [amiga-gcc](https://franke.ms/git/bebbo/amiga-gcc) in the PATH and Python 3, and the IDESCSI repository of the same owner next to this folder ([docs/scsi.md](docs/scsi.md)). Then

    bash tools/images.sh

makes all modules and the five images, in `out/images`. No 3.1 ROM is needed. The tests need more: see below.

`rommaker/Amiga ROM tool.pyw` opens any Amiga ROM, also an unknown one: split it, replace modules, write it for an emulator or EPROMs.
`RomTool` does the same on the Amiga.
`python rommaker/rommaker.py` opens the ROM maker: choose the modules, see what fits, write files for an EPROM, a KickSmash, SoftKick or an
emulator; `RomMaker` does the same on the Amiga ([rommaker/README.md](rommaker/README.md)). The same step by step, plain Python 3 as well:

    python tools/okrom.py split roms/A4000.40.68.rom modules/A4000.40.68
    python tools/okrom.py build modules/A4000.40.68/layout.txt out/same.rom
    python tools/okrom.py diff  roms/A4000.40.68.rom out/same.rom
    python tools/okrom.py build modules/A4000.40.68/layout.txt out/shuf1.rom --shuffle 1
    python tools/okrom.py check out/shuf1.rom
    python tools/okrom.py scan  modules/A4000.40.68/layout.txt
    python tests/boottest.py roms/A4000.40.68.rom out/shuf1.rom

`--swap NAME=FILE` puts a module of ours in place of an original one, `--pack`
closes the gaps if its size differs. A module is an Amiga executable with one
CODE hunk and no BSS.

`scan` lists places that might break when a module moves. For 3.1 / A4000
every hit was looked at: all are ordinary instructions or data.

## Tests

Most run in the Copperline emulator; `python tests/rig.py` shows what they need and what is missing. Some scripts that the documents name are for real
machines or WinUAE set-ups and not in this copy.

## Licence

[MPL-2.0](LICENSE), except:

- `third_party/m68060sp` and `third_party/m68040fpsp`: Motorola's packages, unchanged, under their own notices
  ([readme](third_party/m68060sp/readme), [copyright.s](third_party/m68040fpsp/copyright.s)). ok060.library and ok040.library contain them: whoever gets
  one of these libraries must get the notice too.
- `third_party/amipart`: AmiPart 1.0 by John Hertell, changed ([MIT](third_party/amipart/LICENSE)). It contains pfs3aio by Toni Wilen
  ([BSD, four clauses](third_party/amipart/support/pfs3aio/LICENSE)). This product includes software developed by Michiel Pelt.
  DiskSetup is built from both: whoever gets it must get the notices too.
- `src/cpu040/skel040.S`: a changed version of a Motorola file, under Motorola's notice, which stands in the file.

**If you pass on a ROM image, an EPROM or a card with OpenKick in it:** the image is a collection of separate modules, and one of them, `scsi.device`
from the IDESCSI project, is under GPL-3.0. Give these along with it:

- both licence texts, MPL-2.0 and GPL-3.0;
- where to get the source: this repository and IDESCSI, each at the version the image was built from;
- how to put a changed version in, if the ROM can be written again: [docs/testing.md](docs/testing.md) and [rommaker](rommaker/README.md);
- no terms of your own that forbid copying or changing `scsi.device`.

The few lines that unpack a packed module when it starts (`src/packed/entry.S`) come from IDESCSI too, but are under the MPL-2.0 here: an image
without `scsi.device` has nothing under the GPL in it. This is a summary, not legal advice; the licences count.

Not connected with or approved by the owners of the Amiga and Kickstart names.
