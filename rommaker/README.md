# ROM maker

A project of its own inside OpenKick: everything it needs is in this drawer, except the ROM tools it shares with OpenKick's own builds (`../tools`: `okrom.py`, `packrom.py`,
`check060.py` and their tables) and the modules OpenKick's Makefile builds (`../out`). Run the commands here, in `rommaker/`.

**On a PC, the short way:** double-click `OpenKick ROM maker.pyw` (needs Python 3). Say which Amiga, how you will use the ROM, press "Make the
ROM"; it says what to do with the files. "All settings" opens the window with every module. `mkpcfolder.py FOLDER` puts the program and the built
modules into one folder that runs on any PC with Python: no sources, no compiler. `mkexe.py FOLDER` makes one Windows program of it that needs
no Python either (PyInstaller makes it; it is not signed, so Windows may ask before the first start).

![The first page](../docs/rommaker.png)

Puts a Kickstart together from OpenKick's modules, checks it, and writes it for an EPROM, a KickSmash, SoftKick or an emulator.

    python rommaker.py                          the window
    python rommaker.py new A1200 my.json        a recipe with everything of ours, as in a release (A4000, A1200, CD32, A2000; A500 and A600 use the A2000's)
    python rommaker.py show my.json             modules, sizes, what is left, what the checks say
    python rommaker.py make my.json DRAWER      check, write, read back
    python rommaker.py formats

**No old Kickstart ROM is needed.** A 3.1 ROM of your own (`--rom FILE`, or in OpenKick's `roms/`) is only for using some of its modules in place of ours, for example to find a fault.
`--parts DRAWER`: the modules `make` built, else OpenKick's `out/`.

It needs Python 3 (with tkinter, which the Windows installer brings) and nothing else: no amitools, no objdump. Only packing a module also needs IDESCSI's
`tools/pack.py` (IDESCSI next to OpenKick, or `IDESCSI` in the environment).

**No part of a ROM is in the program, in a recipe or in this repository.** Files it writes with modules of 3.1 inside are for the owner of
the ROM, not to be handed on; `NAME.txt` says whether there are any. The recipes here have none. `scsi.device` is IDESCSI, GPL-3.0: who gets an image with it must be able to get its source.

## The ROM tool: open, split and change any ROM

`Amiga ROM tool.pyw` (double-click it, or drop a ROM on it; also "Take a ROM apart..." on the ROM maker's first page; `mkexe.py` makes `Amiga-ROM-tool.exe`, which needs
nothing else). It opens any Amiga ROM image, also one nobody has seen before, and lists its modules: name, version, place, size, and how sure that is.

- **Reads** plain, byte-swapped and doubled images, one or both files of a pair of chips, 1 MB files with two ROMs, KickIt files, extended ROMs, card ROMs and
  Amiga Forever files (with your own `rom.key` next to them).
- **Saves** one module or all of them, as Amiga executables with relocations, with a `layout.txt` that `../tools/okrom.py build` takes.
- **Changes**: replace, take out, add. What is not changed stays at its place, to the byte, unless you let the modules move together. The check sum is made anew.
  A driver for IDE is refused in the A3000's ROMs: that machine has SCSI and would lose its disks. It is known by its id, "IDESCSI" or "IDE_scsidisk"; 3.1's own drivers all
  call themselves "scsidisk", so those are not told apart.
- **Writes** the ROM for an emulator, one EPROM or two, once or twice in the file, a 1 MB file also in its parts, and reads it back.
- **Compares** two ROMs module by module.

The same without a window: `python romsplit.py show FILE`, `split FILE DRAWER`, `compare FILE FILE`.

**How an unknown ROM is split.** The modules' ROMTags hold their own address: that gives the ROM's address and the modules. Nothing in a ROM says where a module ends or which longs are
addresses. `modtable.json` knows that for the modules that turned up at two addresses in the ROMs it was made from (names, lengths and check sums only, nothing of a ROM; made by
`mkmodtable.py`): "known". For all others it is worked out: a module never ends before the place its ROMTag names, and hardly anything jumps from one module into the next. Modules that jump into
each other were linked as one piece and stay one. "Not sure" means that the signs were weak. That matters only if such a module is moved or used elsewhere: try the ROM in an emulator first.

## On the Amiga

`amiga/` is the same program in C, for AmigaOS 2.04 and up, any processor, a screen of 640x200 or more. It reads the same recipes and writes the same files. `make`
under WSL, then `python mkromdrawer.py DRAWER` collects what goes to the Amiga: program, icon, modules, recipes. A 3.1 ROM, if you want modules of it, goes into its drawer `roms`; `DEVS:Kickstarts`
is searched too, and a machine that runs one of the known 3.1 ROMs can take it out of itself ("This Amiga").

    RomMaker                                  the window, also by its icon; a recipe can be named
    RomMaker my.json NEW A1200
    RomMaker my.json SHOW
    RomMaker my.json MAKE DRAWER [ANYWAY]
    ROM file, PARTS drawer                    instead of the recipe's; FORMATS lists what can be written

- It packs by itself (`amiga/pack.c`, our own packer, MPL-2.0), without IDESCSI, and also modules over 64 KB. Same size as IDESCSI's packer or up to 56 bytes more. A packed module
  can differ in its bytes from the PC's; both unpack to the same.
- "Use" goes on to the next thing the module can be; "Own file" asks for the file, cancelling goes on.
- Memory: about 1.3 MB, packing up to 2.8 MB more for the largest (24 bytes for each byte). A plain A1200 with 2 MB is not enough, and it says so; with 4 MB of fast RAM it works. Times in Copperline, A4000 with a 68030 at 25 MHz: start 7 s, an image with two files 8 s, packing icon 5 s,
  workbench 20 s, graphics 28 s.
- File names have 30 letters at most, because a disk may cut longer ones.
- It does not write to flash or start SoftKick itself: `smash` and `SoftKick` take its files.

The tables (ROMs, our modules, formats) come from the PC program: `mkromtab.py` writes them out for the C program at each build.

### RomTool: the ROM tool on the Amiga

`RomTool` opens, splits, changes, writes and compares ROMs like the PC's ROM tool, with the same answers and the same files; `make` builds it too, `python mkromdrawer.py DRAWER tool` collects
it alone, with its icon. AmigaOS 2.04 and up, any processor, a screen of 640x200 or more. Start it by its icon, also with one ROM's icon or both chips' icons selected with it. "This Amiga" takes the
ROM the machine runs. "Take out", "Replace" and "Add" change the ROM in memory only; "Save ROM" writes a new file and reads it back.

    RomTool                                              the window; a ROM can be named, or both chips' files
    RomTool my.rom SHOW                                  its modules; UNKNOWN: without the table
    RomTool my.rom SPLIT DRAWER
    RomTool my.rom COMPARE other.rom
    RomTool my.rom REMOVE scsi.device ADD my.device TOGETHER SAVE new.rom FOR plain|eprom|eproms [TWICE] [PART n]

- Opening a 512 KB ROM takes 5 s on a 68030 at 25 MHz (Copperline).
- Module files have 28 letters at most, on the PC too, because an old disk may cut names over 30.
- `mkmodtab.py` writes `modtable.json` out for the C program at each build.

| | |
|---|---|
| `rommaker.py`, `rommaker_gui.py` | the PC program and its window |
| `romsplit.py`, `romtool_gui.py`, `modtable.json` | the ROM tool, its window, the modules it knows; `mkmodtable.py DRAWER...` makes the table (needs numpy) |
| `rompicture.py` | the programs' picture |
| `amiga/`, `Makefile` | the Amiga programs: RomMaker, and RomTool (`toolmain.c`, `toolgui.c`, `split.c`, `edit.c`) |
| `mkromtab.py`, `mkmodtab.py`, `mkromdrawer.py` | tables for the Amiga programs; the drawer to copy to an Amiga |
| `recipes/` | the images of a release: `a4000`, `a1200`, `a2000` (A500 and A600 with a 68020 or better too), `a500` (A500, A600 and A2000 with any processor), `cd32` |
| `tests/` | `python tests/rommakertest.py ../roms ../out [../modules]`, `tests/guitest.py ../roms ../out`; under WSL `make test`, `python3 tests/romamitest.py ../roms ../out out/rommaker-pc 60` |

## Choosing

Each module is 3.1's, ours, a file of your own (an executable with one hunk) or left out, each as it is or packed, in the lower or the upper 256 KB. No module crosses
the middle of the ROM, so both halves must have room; the two bars show it at every click. "Make it fit" moves as few modules as possible (up to three) to the
other half. More modules can be added. For a 68000, choose that processor: modules built for a 68020 are then not offered.

| Known ROM | |
|---|---|
| 40.68 A4000, 40.68 A1200, 40.63 A500/A600/A2000, 40.60 CD32 | taken as a plain image, byte-swapped, or twice in one file |
| other 3.1 ROMs (A3000, A4000T), other versions, images that are changed already | refused. A 3.1 ROM can be added: `../tools/romtable.py` |

A recipe is a small JSON file: names, choices and paths, relative to the recipe. `scsi.device` is built from IDESCSI, see [scsi.md](../docs/scsi.md).

**Packed modules** take RAM of their full size ([packrom.md](../docs/packrom.md)). Possible for modules with one ROMTag that `InitResident()` starts once there is memory.
Saved bytes, 3.1's modules: graphics 41,460, workbench 28,452, gadtools 7,816, console 4,948, layers 4,428, icon 4,276, scsi 3,132, trackdisk 2,108. Ours: okicon 2,964, trackdisk 1,776.
On the PC intuition cannot be packed: IDESCSI's packer writes the distance 65,281-65,536 with the bits that mark the end of the data, and only modules over 64 KB have such distances. The Amiga program can.

## Taking a ROM apart

`../tools/kickroms.py` says where the modules of the four ROMs begin. `../tools/romtable.py` works that table out from the ROMs alone, by comparing where the same module
lies in each of them. Every long in a module that holds an address inside the same module is a relocation, except the few places in the table that stay the
same when the module lies elsewhere, and the start of the ROM itself.

## What is checked before anything is written

- Errors, nothing is written: it does not fit; exec is not first; ROM header, size, checksum, ROMTags (`okrom.py check`); a module of ours without a ROMTag or with another
  module's name; a module that cannot be packed but is; a module that is in the image other than it should be (every byte, every address, compared again).
- Warnings, written only with `--anyway` or a yes: jumps out of a module (`okrom.py scan`), instructions a 68060 lacks (`check060.py`), an older version, another priority or start time than
  3.1's, a module left out that 3.1 is not known to start without, packing something not tried yet.
- Notes: modules of the same priority that start in another order than in 3.1; bytes free.

Only ours and your own files are searched for 68060 trouble; 3.1's modules have a few such instructions of their own. Our scsi.device is a packed driver, whose inside is not looked at here.
A few places in our modules look like a jump out of the module and are pictures or fonts; they are counted (`SEEN`), one more is a warning.

After writing, every file is read again and turned back, through the chips' address and data lines, into what the CPU sees. If that is not the image, the file is deleted. `NAME.txt`
has the CRC32 and the sum of bytes of every file, to compare with what the programmer shows, and the place of every module.

## What is written

| Format | Size | Byte order | Where that comes from |
|---|---|---|---|
| emulator | 512 KB, 1 MB | as the CPU sees it: `11 14 4E F9` first | WinUAE `memory.cpp`, `load_kickstart()` [1] |
| kicksmash | a bank of 512 KB, or two merged | the same: `smash` and `hostsmash` take such a file and do what the board needs | KickSmash documents [2] |
| softkick | 512 KB only | the same | our own program: `../docs/softkick.md`, `../src/softkick/softkick.c` |
| eprom: one 16-bit chip, A500, A600, A2000 | 512 KB (27C400), 1 MB (27C800) | the two bytes of every word exchanged | [3] |
| eproms: two chips on 32 bits, A1200, A3000, A4000 | 256 KB each, by default twice in 512 KB (27C400); 1 MB: 512 KB each | words 0, 2, 4... are the high chip (D31-D16), 1, 3, 5... the low one; bytes exchanged | the real chips [5] |
| cd32: its one 16-bit chip on 32 bits | 1 MB (27C800) | all high words, then all low ones; bytes exchanged | the real chip, see "A 1 MB ROM for the CD32" |
| custom | 512 KB, 1 MB | any of these | |

- Why exchanged: PC programmers put a file's first byte on D0-D7, a 68000 has it on D8-D15. **If the programmer's own "swap bytes" is on, switch it off**, or use the emulator file with it.
- Sockets: A1200 U6A high, U6B low; A4000 U175 high, U176 low; A3000 U181 high, U180 low [5].
- [4]: made from the plain 3.1 images, our two halves have the CRC32 of the dumps of Commodore's own chips in WinUAE's list: A1200 `08DBF275` (391773-01) and `16C07BF8` (391774-01),
  A4000 `B2AF34F8` and `E65636A3`. That proves split, order and swap at once; `tests/rommakertest.py` compares them each time.
- A half twice: the 27C400 has one address line more than the image needs. With two copies its level does not matter.

**1 MB**: the image is the *second* half of the file, the first is what the CPU sees at $E00000-$E7FFFF. The address line A19 is 0 there and 1 at $F80000, and WinUAE reads such a file the
same way [1]. In front you can have the image again (default), nothing ($FF) or a 512 KB file of your own. KickSmash: two merged banks, the lower one first; by the same address
line (the documents do not say it in words). The A3000 and A4000 need a Romy board as well, their Gary does not decode $E00000 [2].

**A 1 MB ROM gives no more room for modules yet.** 3.1's exec does not look at $E00000. Ours does and starts what lies there, but this program does not put modules into that half yet.

Sources:

1. WinUAE, `memory.cpp` and `rommgr.cpp`, github.com/tonioni/WinUAE
2. KickSmash, github.com/cdhooper/kicksmash32, `doc/sw_smash.txt`, `doc/sw_hostsmash.txt`, `doc/WHICH.md`
3. System11, blog.system11.org/?p=2666: swap emulator images, not dumps of chips
4. The ROM list in WinUAE's `rommgr.cpp`
5. pureamiga.co.uk/?p=195 (A1200, A4000); forum.hyperion-entertainment.com/viewtopic.php?p=46181 (also A3000)

## Checked

| Test | Result |
|---|---|
| `tests/rommakertest.py`, no emulator | the ROMs split and rebuilt: identical; 113 files (modules and layouts) the same as amitools' |
| | the five recipes: identical to the images of `../tools/release.sh`, the same without a 3.1 ROM; also after saving and reading the recipe |
| | 53 kinds of output with random contents turned back into the image; one changed bit is noticed in each |
| | wrong ROM, wrong machine, missing or wrong modules, too much, the ROM as the output file: refused |
| `tests/guitest.py` | the window's handlers but for the file dialogs; window and command line write the same files |
| `../tests/boottest.py`, Copperline | images for the A4000 (68030), A1200 (68EC020) and A2000 (in an A500 Plus, 68030) against 3.1. The A2000's has two residents less than 3.1, card.resource and carddisk.device, as chosen; boottest calls that a failure |
| | graphics, gadtools, workbench, layers, console and icon packed, 90 KB free: Workbench opens, A4000 and A1200, 68030 |
| | the byte-swapped file for one EPROM, as it is |
| `tests/e0test.py`, Copperline | 1 MB, A1200: the image again in front, or another ROM: starts. The file is given in its two halves, Copperline takes no 1 MB |
| `../tests/softtest.py`, Copperline | an image without scsi.device, started by SoftKick on a 68030 and a 68040 |
| `../tests/lencmp.py` | the instruction lengths against objdump, 605,000 instructions: the same findings as the old `check060.py` |

| `tests/simpletest.py`, no emulator | the first page in a folder made by `mkpcfolder.py`: every Amiga with every use, 18 in all: the release's image each time |
| `tests/splittest.py DRAWER...`, no emulator | the ROM tool on 99 different ROMs with 2,544 modules: parts together are the image, modules taken out and put back, moved together, all output formats, 150 damaged files; an IDE driver into 47 of them: refused by the nine for the A3000, by no other |
| `mkmodtable.py DRAWER... --blind` | without the table, on 1,134 borders that are certain: "worked out" 852 right, none wrong; "not sure" 256 right, 26 wrong. The rules were made with these same ROMs |
| `tests/splitboot.py A4000.rom`, Copperline | 3.1 taken apart as unknown, 35 of 36 modules at another address: starts, same answers as the original. 3.2.3 for the A1200 the same way, three random orders |
| `tests/tooltest.py ROM ROM2`, opens a window | the ROM tool's window but for the file dialogs |
| `tests/toolamitest.py PROGRAM DRAWER...`, no emulator | RomTool against the PC's ROM tool, with the compiler's memory checks: 338 files: the same lists with and without the table, the same modules, changed ROMs and comparisons; an IDE driver into every ROM; 150 damaged ROMs, 200 damaged modules: the same answers, no crash |
| | the same with the 68000 program itself in vamos, 68 of the files |
| RomTool's window in Copperline, clicked by script | OS 3.1 and 3.2.3, also NTSC (200 lines) on 3.1: this Amiga, all modules, one module, take out, replace, add, move together, compare, size, start by icon with two chips' files; the ROMs saved for an emulator, one EPROM and two are the PC's; no memory lost |
| `tests/exetest.py`, Windows | the .exe away from the sources, no Python in reach: the five images; its button pressed; both windows |
| `tests/romamitest.py`, no emulator | the Amiga program against the PC's: the five recipes, all formats, random recipes: the same text, the same files. 2,000 damaged recipes and modules, with the compiler's memory checks: no crash |
| | the same with the 68000 program itself in vamos, 4 KB stack, 20 random recipes |
| `tests/emutest.py`, Copperline | RomMaker on an A4000 (68030) without any 3.1 ROM: all five images the same as the PC's, about 76 s each, no memory lost; under 3.1 and under OpenKick. Two of them started: the same as those from the PC |
| RomMaker on a real 68060 machine, under 3.2.3 and under OpenKick | the five images: the same as the PC's, 10 to 15 s each; the window: packing, writing. The image it made was flashed with a KickSmash and starts |
| RomMaker's window under OpenKick, clicked by script | no old ROM: choosing, packing, another machine, checking, writing the A4000's and the A1200's image, saving, closing |
| RomMaker's window in Copperline, clicked by script | OS 3.1 and 3.2, also NTSC (200 lines) on 3.1: choosing, packing, leaving out, own file, one more module, checking, output window, machine, open and save, size, start by icon, "This Amiga"; the files written through the window are the PC's |
| `../tests/boottest.py`, Copperline | A4000: graphics, gadtools, workbench, layers, console, intuition, trackdisk and icon packed by our packer, 145 KB free: starts, same answers as 3.1 |

**Not checked:** RomMaker and RomTool on OS 2 and on a real 68000; RomTool's window on a real Amiga (its command line: a 68030 and a 68060, 3.2.3). No EPROM was burnt. No programmer was used, so the names of the chips and the sockets are from the sources only. The single
EPROM's byte order rests on [3] and Copperline accepting it, not on a dump of a real chip. 1 MB as one file in WinUAE, in a KickSmash with Romy, or in chips. Recipes for a 68000 were built but not started. The window
on Linux or a Mac. The program's rule for packing says what is possible; programs that run with those libraries packed were not tried beyond the start.

## A 1 MB ROM for the CD32

Size "1 MB" with a file in front: your own dump of the CD32's extended ROM (512 KB). The result is laid out like the original, extended ROM first, Kickstart second. It holds Commodore's code, so it is for yourself only.

- One chip in U6A, the console as it was built: "One EPROM for a CD32" writes one file of 1 MB for a 27C800 (42 pins): all the high words first, then all the low ones, bytes exchanged. Commodore's own two parts written that way have the CRC32 of a dump of their chip 391640-03 in WinUAE's list, `A4FBC94A`, so layout and byte order are the original's. By the board's schematic a 27C800 has the pins of that chip and nothing on the board needs a change.
- Two chips, only for a CD32 with the second ROM socket (U6B) added: "Two EPROMs, high and low" with 1 MB writes two files of 512 KB for 27C400. By what others report the high half belongs in U6A; the board also needs a few parts for this.
- [The web page](https://lainejones.github.io/OpenKick/) writes both too. It takes the extended ROM out of your file, also when that is the whole ROM of a CD32.

Nobody has tried either in a CD32.
