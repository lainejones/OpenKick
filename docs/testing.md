# OpenKick: using and testing the ROM images

OpenKick is a new Kickstart ROM for 68k Amigas. It is meant to behave like Kickstart 3.1. **Keep a backup of anything you would miss, and keep your own ROM.**

## Which image

| File | For |
|---|---|
| `OpenKick-a500.rom` | A500, A500+, A600, A2000 with any processor |
| `OpenKick-a2000.rom` | the same machines with a 68020 or better |
| `OpenKick-a1200.rom` | A1200 |
| `OpenKick-a4000.rom` | A4000 |
| `OpenKick-cd32.rom` | CD32. Works together with the console's own extended ROM (Commodore's, plays the CDs), which is not included; an emulator needs your own copy |

There is no image for the A1000, A3000, A4000T or CDTV.

**You need a Workbench 3.1 disk or hard disk.** It is not included. A hard disk with AmigaOS 3.2 stops in its startup with "LoadModule failed", as it does with a 3.1 ROM: see "A disk with
AmigaOS 3.2" below. AmigaOS 3.5 has not been tried, of 3.9 only parts on a 3.1 disk.

**Action Replay:** a Mk III needs version 3.17 (or Kickstart 1.3).

## In an emulator

The easiest way, and no risk to a real machine. Choose the `.rom` file as the main or Kickstart ROM (512 KB) in WinUAE, FS-UAE or Copperline. The emulator does not know the file; that is
expected. Without a disk you see OpenKick's own insert-disk screen; both mouse buttons held during the start give the boot menu.

## On a real Amiga, from the hard disk (SoftKick)

Nothing is burnt or flashed, and switching the Amiga off brings your own ROM back. **Needed:** a 68030 with an MMU (not an EC type; a GVP A530 is an exception), 2 MB of chip RAM (1 MB is possible but not preferred, see below), 700 KB of free fast RAM, Workbench 3.1 on the
disk you start from. OpenKick then takes 528 KB of the chip RAM. A 68040 or 68060 works as well but needs more care: read `docs/softkick.md` in the repository first.

1. Copy the drawer `OpenKick` of this archive to your hard disk, and the image for your machine into it. In a Shell, for the A1200:

       Copy SYS:OpenKick/okmmu.library LIBS:
       SYS:OpenKick/SoftKick SYS:OpenKick/OpenKick-a1200.rom CHECK

   `CHECK` only looks whether it would work, and says why not.
2. Close everything that writes to a disk. Without `CHECK` the Amiga restarts in OpenKick:

       SYS:OpenKick/SoftKick SYS:OpenKick/OpenKick-a1200.rom

3. **Do not leave this out:** until then every instruction of the ROM comes from slow chip RAM, and everything is slower, moving windows on a graphics card two to three
   times. Put these lines at the top of `S:Startup-Sequence`. They move the image from chip RAM to fast RAM, and do nothing when your own ROM runs:

       SYS:OpenKick/SoftKick >NIL: STATUS
       If NOT WARN
         SYS:OpenKick/OkMMU >NIL: ON
       EndIf

   `SYS:OpenKick/OkMMU` must then say `tables ours`. If something seems slow, look there first.

**Back to your own ROM:** `SYS:OpenKick/SoftKick OFF`, or Ctrl-Amiga-Amiga, or hold the left mouse button during a reset, or switch the Amiga off.

Do not load another MMU library (`mmu.library` and its tools, for example MuFastRom) while OpenKick runs this way: the image would be gone at once and the Amiga stops.

### With 1 MB of chip RAM (not preferred)

It works, but the image takes more than half of the chip RAM: about 490 KB are left with a 68030, less with a 68040 or 68060, and `OkMMU ON` gives none of it back. A plain Workbench should fit; screens with many
colours, games and demos may run out of memory, however much fast RAM there is. **Prefer 2 MB of chip RAM, or OpenKick in a ROM, where you can.** SoftKick refuses such a machine until you add `LOWMEM`:

    SYS:OpenKick/SoftKick SYS:OpenKick/OpenKick-a2000.rom LOWMEM CHECK
    SYS:OpenKick/SoftKick SYS:OpenKick/OpenKick-a2000.rom LOWMEM

512 KB of chip RAM are not enough. "Slow" RAM (at $C00000) does not count: `Avail CHIP TOTAL` must say about 1,000,000. When you report something, say that you used `LOWMEM`.

### A disk with AmigaOS 3.2

OpenKick then starts Workbench 3.1 from a drawer, and your own ROM starts 3.2 as before. The names below are for a start partition called `DH0:`; with another name, change them, in `DualBoot` too.

1. Copy the drawer `OpenKick` to `DH0:`, with your image in it, and all of a Workbench 3.1 into a drawer `DH0:OS3.1` (so that there is a `DH0:OS3.1/S/Startup-Sequence`).
2. `Copy DH0:OpenKick/okmmu.library DH0:OS3.1/Libs`
3. Put the contents of `OpenKick/DualBoot` on top of `DH0:S/Startup-Sequence`. Keep a copy of the original.
4. Put the lines of step 3 above on top of `DH0:OS3.1/S/Startup-Sequence`, with `DH0:` in place of `SYS:`.
5. `DH0:OpenKick/SoftKick DH0:OpenKick/OpenKick-a1200.rom`

## KickSmash and EPROMs

A KickSmash takes the `.rom` file as it is. Keep a bank with a ROM you trust. For EPROMs the bytes must be in another order: the ROM maker writes those files. **No EPROM has been burnt with OpenKick yet**, so you
would be the first.

## What has been tried

- Real machines, these images: A4000 (68060), A2000, A1200 and CD32 (68030); an A500 (68030) with an earlier build. With 1 MB of chip RAM (`LOWMEM`): one A2000.
- Another language: Workbench, Shell and MultiView with "deutsch", on a real A1200, A2000 and CD32.
- Emulators: 68000 to 68060. Also 60 set-ups with emulated accelerators and disk controllers (Blizzard, CyberStorm, Apollo, GVP, A2091 and others), not the real boards.
- Not yet: a real 68000, 68020 or 68040, a real A600, an EPROM.
- Memory boards without a CFGIN wire (GottaGoFastRAM with the `snoopy` firmware): found. LIV2 tried a test build with this change on real hardware.
- Small machines from a floppy, PAL and NTSC, 68000 with 512 KB up: as much memory free as with 3.1, or a few KB more (an A600: up to 8 KB less).
- Some old games, and Workbench 1.0 to 2.1 from their floppies: the same as with 3.1.
- A large ready-made system on an emulated A1200 (68030, two hard disks with PFS3; Picasso96, NewIcons, FullPalette, MagicMenu, a dock and more): the same picture as with 3.1, also a Shell in it.
- Picasso96 on WinUAE's own graphics card, on that system: screens in 8, 16 and 24 bit, every drawing call, windows, two and three buffers: the same as with 3.1.
- Twelve games with WHDLoad on a real A4000.
- Eleven CD32 discs with the CD32 image and the extended ROM, in the emulator, for 200 seconds with button presses, so that the games were being played: nine run as with 3.1. One stops with 3.1 as well, one restarts the CD32 for each game and does not come back in the emulator. Not tried: a real CD32 with a disc.
- The programs of a Workbench 3.1 disk (Utilities, Tools, Commodities, Prefs, System, and some of C:, 56 in all): each opens, closes and gives its memory back as with 3.1, in the emulator; the same programs on a real A1200 all started.
- BetterWB, a Workbench 3.1 with a good number of patches and tools (PatchWB, PatchRAM, TagLiFE, MagicMenu, FullPalette, MultiHelp and more): it starts with all its patches, and its 91 programs do the same as with 3.1, in the emulator.
- BestWB, another such package: its tools and settings, in the emulator. Five faults of ours came out and are repaired (links from RAM:, requesters, scroll gadgets, icon fonts); what still differs is what needs the 3.2 versions of the libraries.
- The programs of AmigaOS 3.2 mostly need its own ROM ("Requires gadtools.library V47+"): they stop with that message, as on any 3.1 ROM. Its Workbench is not for this ROM either. Use a Workbench 3.1.
- This archive: all images in Copperline and WinUAE; SoftKick on a 68030 in both and on a real A2000, A1200, CD32 and A500. Not tried: FS-UAE.
- **Images older than this archive** crash in WinUAE with its automatic Zorro III mapping and much Zorro III memory, and Picasso96's card screens did not work. Please use the new ones.
- SoftKick on an emulated 68030 without an FPU stops at a black screen in Copperline 1.1.0 (it looks for FPU instructions past the MMU); it works in WinUAE.

## What to report

What you did, what happened, and whether **the same thing works with a 3.1 ROM**: that last one helps most. Then:

- the Amiga, processor, memory, cards; or the emulator and its settings
- which image, and how it was started (emulator, SoftKick, KickSmash, EPROM)
- the version of the test archive
- for a guru, all of its numbers, or a photo; the lines at the bottom of the insert-disk screen help too
- if SoftKick stops: the colour of the screen, and after the next start what `SoftKick LOG` prints

"It works" is worth reporting too, with the machine and the programs or games you tried.

## Games with WHDLoad

They need the game's own files and, for many, an original Kickstart file in `DEVS:Kickstarts`, as on any Amiga. If one of those files is missing and `NoReq` is given, WHDLoad tries for ever, with 3.1 as well. Tell us the name of the game, the
version of WHDLoad, and whether disks, network and keyboard still work after you quit it.

## Licences

OpenKick is under the MPL 2.0 (`LICENSE-MPL-2.0.txt`), source: this repository. The images contain `scsi.device` from IDESCSI, GPL-3.0 (`LICENSE-GPL-3.0.txt`), source: the IDESCSI project.
No part comes with any warranty. Not connected with or approved by the owners of the Amiga and Kickstart names.

## Disks with a trainer

`tests/disktry.py ROM,ROM DISK.adf` shows what each ROM makes of a game disk, side by side. R-Type II with Legend's trainers (the +6 preview and the "AGA fixed" +17) gets as far in an emulated A500 as with 3.1.
In an A1200 the +17 one hangs at its first picture, with 3.1 in the same loop: it changes the address in an instruction and runs it again at once, which the 68020's instruction cache does not see.
