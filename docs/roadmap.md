# What comes next

OpenKick is the ROM: what a machine needs to start, nothing else. To old programs and games it is the same as 3.1; anything they could notice is a setting, off by default.
No module of 3.1 is left in the images for the A4000, A1200, A2000, A500/A600 and CD32.

**Before 1.0:** the comparisons with 3.1 once more on every image, and starts on real machines that have not run it: a plain 68000, a 68040, an A600.

**Known gaps**

- PCMCIA cards are tested in an emulator only. No real DMA card has been tried with `CachePreDMA()` and `CachePostDMA()`.
- `SER:`, `PAR:` and `PRT:` need a Port-Handler from disk; the one of 3.1 does not work (`dos.md`).
- What each module's document lists under "Not tested".

**Later, two sets of images:** a classic one, which stays what 3.1 was to every program, and one with 3.2's functions for newer programs. What does not change 3.1's behaviour, such as the faster disk driver, is in both. The ROM maker will ask which one you want first, then for the machine and the extras as now; the web page below too.

**Later, in the ROM:** what programs of AmigaOS 3.2 need. Most of them ask for version 47 of `gadtools.library` or `intuition.library` and stop, on a 3.1 ROM as on ours. `tests/want47.c` tells them "47" and writes down the calls that are missing: Find, Mounter and Clock then run without one; the Preferences programs want `VSNPrintf()` and `Strncpy()` of `utility.library` and more that has not been found out yet. The icon calls that came with V44; graphics card bitmaps handled inside graphics.library instead of by patches; an A3000 and an A4000T image.

**Later, the extended ROM of the CD32:** OpenKick replaces the 512 KB Kickstart only; the CD32 goes on using Commodore's extended ROM, so a complete 1 MB image cannot be handed out. Its 17 modules, in the order that makes sense:

- to start games from CD: `cd.device`, `cdfs.library`, `cdstrap` with `checkdisk` (start from CD, start picture), `lowlevel.library`, `nonvolatile.library`, `kludges` (unknown so far), `debox.library`, `freeanim.library`
- the CD player: `cdui.library`, `cdg.library`, `player.library`, `playerprefs.library`
- for CDTV titles: `cdtv.device`, `bookmark.device`, and `reqzapper`

**Later, on the web:** a page where you pick your Amiga and what you want in the ROM, and download the image. GitHub Pages can host it: the image is put together in the browser with the code of the ROM maker, so no server is needed. It would offer our own modules only; a module from your own Kickstart is read from your disk and never sent anywhere.

**On disk: OpenBench.** The C: commands (`ccmd.md`), the math libraries, iffparse.library and the disk tools (`disksetup.md`, `diskrepair.md`, `diskdefrag.md`) are its beginning. They are in this repository for now and are meant to get one of
their own. Still missing for a disk without Commodore's files: most of `LIBS:` (asl, diskfont, locale, commodities, datatypes), the printer, serial, parallel and clipboard devices, Preferences, the tools, and the start-up commands.
It will look like the Workbench of 3.1 by default; other looks and habits are for the user to switch on.
