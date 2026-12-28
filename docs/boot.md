# openkick.boot 40.2 - the parts that do not fit in the ROM

A ROM module (1.6 KB, 68000 code, `src/boot`) that AmigaDOS starts itself (RTF_AFTERDOS, priority
-110, just after ramlib) when the boot disk is mounted, before the Startup-Sequence. No reset, no
file system in the ROM. It reads `SYS:OpenKick/Boot`:

    ; comment
    MODULE file        load the file and start every ROMTag in it (libraries, devices ...)
    RUN command        start a program in the background
    WAIT command       start a program and wait for it
    CLICK              empty floppy drives click again (openkick.noclick made them quiet, resources.md)

- File names are relative to `SYS:OpenKick`.
- A library or device that is there already with the same or a higher version is left alone.
- `RAM:OpenKick.log` says what became of each line.
- No list, or the left mouse button held down: nothing happens.
- What it starts never shows "insert volume" requesters: at this point `ENV:` and `T:` do not exist.
- `WAIT` with a program that never ends stops the boot. The way out is the mouse button or another ROM.

Tests: `python tests/extest.py ROM` (three machines in Copperline).

## A list that starts network and graphics card

`disk/Boot.example`.

PrismNet and PrismRTG start from the ROM's list, on a disk that also boots 3.2 (`SYS:` is the 3.2
disk at that moment). Found on the way:

- PrismNet takes interfaces from `ENVARC:` if there is no `ENV:`, but host name, routes and DNS only
  from `ENV:`. The list makes one, in `RAM:BootEnv`: with `RAM:ENV` the Startup-Sequence's MakeDir
  fails, and its message opens the Workbench screen too early.

- PrismNet comes from where its installer puts it on the 3.2 side (`SYS:C`, `SYS:Libs`), so its
  updates count here too. Its two libraries are copied to `RAM:BootLibs`: 3.2's whole `Libs` must not be in `LIBS:` (next point).
- PrismD 1.5 beta 10 has 31 instructions a 68060 lacks (`tools/check060.py`): SetPatch and
  68060.library must come before it. The build from PrismRTG cb2d110 has none and may come first (`mmu.md`). With
  ok060.library before it, either works (`cpu060.md`).
- 3.1's SetPatch opens `68040.library`. The one in the 3.2 `Libs` never returns on a 68060, so that
  drawer must not be in `LIBS:` then. The card drivers are therefore also in `DH0:OS3.1/Libs/Prism`.
- PrismD's replacement for a missing Workbench mode works on `ENV:Sys/screenmode.prefs`, which does
  not exist yet: the saved mode must be one that is there.
