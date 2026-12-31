# strap: the insert-disk screen, the boot menu, and the start from a disk

Ours, `src/strap/`, 12,964 bytes for three modules in one file (3.1's: 3,956 and 5,932), C with a little assembler, 68000, one build for every
machine. The screens are our own drawings and look on purpose not like 3.1's. Written from the RKM, the NDK and what 3.1's modules do when they are watched
from a boot block and from the boot code of a board that does not exist (`tests/straptest.py`); nothing was disassembled.

![insert-disk screen](insert-disk.png) ![boot menu](boot-menu.png)

| File | |
|---|---|
| `entry.S` | the three ROMTags, the calls into boot blocks and boot code |
| `strap.c` | `romboot` (priority -40) and `strap` (-60) |
| `menu.c` | `bootmenu` (-50) |
| `screen.c`, `art.h` | the picture, with graphics.library alone. `art.h` is made by `tools/strapart.py`, which draws everything from arcs and lines |

## What it does

- **romboot** starts the drivers in the ROMs of boards (`CDF_CONFIGME`, a valid DiagArea, its first ROMTag with the board as the current binding; only the first, as in 3.1: the CyberStorm Mk3 has a second one for after DOS), then puts DF0 to DF3 on
  expansion's list, priority 5, -10, -20, -30. In this order: with the same priority the hard disk is in front of the floppy.
- **strap** goes through the list from the front. A node with a board: its `da_BootPoint` is called with the node at the head of the list and `EBF_SILENTSTART` set (without it the shell's window is
  open when Preferences want to reset the Workbench screen). A node without: boot blocks are read, "DOS" and the sum are looked at (the fourth letter may be anything), the block is called with the request in `a1`.
  Answer 0: on to the address in `a0`, with all of the stack.
- Nothing starts: the insert-disk screen. The drives are asked twice a second. A disk that is changed is tried, only that one. The screen says what is in the machine and which drives there are, so a
  hard disk that was not found can be seen, and "This disk does not start" when one did not.
- The drawn disk goes up in front of the drive and into its slot (`s_move()`); only its own lines are moved, with `ScrollRaster`.
- Sprites are off while the picture is there: on an NTSC machine the pointer stood in its corner, black.
- **The menu** comes with both mouse buttons held at the start. One page: the device to start from, devices off and on, Startup-Sequence, processor caches, PAL or NTSC, original, ECS or best graphics.
  A second page has the boards. By mouse, or the coloured letter, cursor keys, space (device off and on), Return, Esc (undo). `P` works blind when the monitor shows nothing.

What each choice changes was compared with 3.1's menu: boot list, flags, `GfxBase`, cache register, and the Workbench screen afterwards. The same in all of them, by mouse and by keyboard.

## Found on the way

- graphics.library: AGA's modes are off until `SetPatch` asks for them (`ChipRevBits0` $13), as in 3.1. Ours had them on from the beginning. The other default monitor (NTSC on a PAL machine) and
  `WantChips` are respected; with AGA off its modes are listed as "not with these chips".
- File system: a disk with "DOS" in its boot block and nothing else, as many games are, brought up "is damaged at block 880" when the machine started from the hard disk. Now it is "not a DOS disk" and quiet, as in 3.1.

## Different from 3.1

- 3.1 also has a module `syscheck` in the menu's file; ours has none. Boards that do not work are marked on the menu's second page.
- PAL/NTSC in the menu needs our graphics.library. With 3.1's the switch crashed; it is grey there.

## Tests

`tests/strapaids.sh` in WSL makes the boot blocks, then `python tests/straptest.py ROM SCENE ...`. In the emulator: 68030 with AGA (all scenes), 68000 with ECS and 68EC020 with AGA (the screens, start from floppy and hard disk,
the menu; there with 3.1's other modules). **Not tried yet:** a real Amiga, a real hard disk controller's boot code, CD drives, a real 68000 or OCS chips, disks with boot blocks of real games.
