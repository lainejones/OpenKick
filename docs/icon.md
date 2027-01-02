# icon.library 40.100

Our replacement for 3.1's icon.library 40.1: `src/icon/`. Written from the NDK headers, the autodocs and tests against the original, which was
not disassembled. One 68000 build for every machine: `out/icon.raw`, 7,444 bytes against 9,588.

It does what 3.1's does with classic icons. With `okicon.library` 3.1's Workbench also shows colour icons, see below. It is in the ROM.

## Colour icons

| Kind | Where the colours are |
|---|---|
| GlowIcons (OS 3.5) | IFF `FORM ICON` behind the classic icon: `FACE`, `IMAG` |
| ARGB | a chunk in that FORM: true colour, zlib. Used only if there is no `IMAG` |
| NewIcons | the tool types `IM1=` and `IM2=` |
| PNG | the file is a PNG, a second one behind it is the selected state; position, type, tool types and the like in the chunk `icOn` |

The ROM part keeps what follows the classic icon in the file, and writes it back when the icon is saved. A program that reads and writes an icon no longer
loses its colours (3.1 does that); one that puts a picture of its own into the icon does, as it should. If the caller is Workbench (vector -42, or a process of that name),
`okicon.library` turns the pictures into images for the Workbench screen. When Workbench saves the icon, the file gets its classic images and sizes back.
Other programs still get the classic images, and a PNG icon in the screen's colours. Without okicon.library everything looks as in 3.1.

`okicon.library` lies packed in the ROM (9,520 bytes for 12,484), nothing has to be copied to `LIBS:`. Exec prefers what is in the ROM, a file of an older
version in `LIBS:` does nothing and can go. RAM is taken only once a colour icon is shown. It is built for size (-Os): 24 icons at 256 colours, 362 ticks of 1/50 s on the emulated 68030.

- 16 colours or more; with 4 or 8 the classic image is shown, unless it only stands there for the other one (up to 400 pixels and less than half of the colour picture: many NewIcons have a dot). Those and PNG icons are drawn with the pens that are there, dithered.
- Pens: pictures with a palette get exact ones, up to 5 of 8 of the screen's (216 on a screen of more than 8 bits), less exact as they run out, so that one icon does not take them all; true colour is dithered. In 16 and 32 colours all icons share one fixed set. The pens stay taken until the screen closes.
- With 64 colours and more the last four pens are never taken: they are the inverse of the first four and have their colours from Prefs.
- On a graphics card's screen the Workbench's pictures, the classic ones too, are in fast memory (when there is some); on a native screen, and for other programs, in chip memory.
  A Picasso96 Workbench with 60 icons: 3 KB of chip memory in use in the whole system, 114 KB before the classic pictures went too.
- When the Workbench screen opens again, its colour map often lies where the old one was. So the colours of the pens are looked at for every icon: if they are others, the pens are asked for anew.
  Before that, all colour icons had wrong colours after a change of the screen mode (`python tests/iconscr.py ROM ICONDRAWER`, a picture before and after).
- Without a selected picture the icon gets a darker one.
- A NewIcon's picture lines are hidden from Workbench's information window and written back behind the others.
- Partly transparent pixels are mixed with the colour of pen 0, not with a backdrop picture.
- Limits: 256 pixels a side, 1 MB a file, no interlaced PNG.
- gcc 6.5.0b made `jsr (30,a6)` out of a call through a pointer to base - 30: such calls are in assembler here.

The formats are from public knowledge and real files; `tools/iconref.py` (Python) is the reference decoder, `src/okicon/decode.c` the Amiga's.

Tests (with okicon.library in the ROM: `ROMONLY=1` before the two Copperline ones, 24 icons and 52 files right):

- `python tests/icondec.py DRAWER ...` on the PC: 5,252 different icons, the same pixels from both decoders. `fuzz 60`: damaged files under the address sanitizer, no bad access;
  PNG pixels of 300 files as Pillow's.
- `python tests/icontest2.py ROM DRAWER [DEPTH]` in Copperline: what Workbench gets, saved and read again. 102 icons at 256 colours (off by 0.3 to 6.5 of 255 on average), 78 at 16 colours (12 to 15);
  no memory lost.
- `python tests/iconcolw.py ROM DRAWER`: 24 icons snapshotted and copied in Workbench, information window with Save: every file kept its colours.
- A4000 (68060, 16 bit screen): 102 icons, 133 ticks of 1/50 s. The icon.library 51.4 of its 3.2.3 (138 ticks) gives the same types, positions, tool types and sizes, except:
  a default stack of 0 for PNG (ours 4096), window data for files that are not drawers, ours one line higher (3.1's gap above the name), and two old icons without GFLG_GADGIMAGE,
  which 3.1 refuses and so do we. Types and the like were compared, the pictures of the two libraries were not.
- 68030/25 (emulated): 20 to 100 ms for GlowIcons and NewIcons, 0.3 to 0.8 s for true colour. A 68000 will be several times slower: not measured.

## What 3.1 does and the autodocs do not say

- **A drawer's data is 472 bytes, not 62.** Workbench reads its icons through this library, so the rest is taken to be room for its own notes. It is 0,
  with an empty list at offset 434 when the icon came from a file; a built-in icon has no list there. Ours does the same. A library that
  allocates `sizeof(struct DrawerData)` would probably have Workbench write into somebody else's memory.
- 3.1's Workbench reads and writes through -42 and -48, 1.x's `GetIcon(name, object, freelist)` and `PutIcon(name, object)`; the list must have been
  made with NewList. -30, -36, -60 and -66 were never called while opening, copying, snapshotting and showing information: ours answer 0.
- An icon is refused if its version is not 1, a part is cut short (error 0), its gadget has no GFLG_GADGIMAGE (212), or an image or string has no bytes (103).
  The 6 bytes with dd_Flags and dd_ViewModes are read only if the low byte of UserData is 1, but always written. A file that stops before or in them is taken all the same (refuse it, and a drawer with such an icon is not to be seen).
- `PutDiskObject()` and `DeleteDiskObject()` tell the Workbench with `UpdateWorkbench()`, so that an open window shows it at once: after a save that worked, after every delete, not after
  `PutDefDiskObject()`. Ours does the same (`python tests/iconwb.py ROM...`: line by line as 3.1, before and after `LoadWB`).
- Default icons from disk: only `ENV:sys/def_NAME`. A volume is a drawer without a parent: RAM: calls its root a drawer.
- `BumpRevision` cuts at 30 characters; the table is in `tests/iconcmp.c` (run with `show`).

- **The image data is in the file even if the image's pointer to it is 0.** There are such icons, made by other tools; a library that skips it makes Workbench draw what is at address 0.

## Different on purpose

| 3.1 | Ours |
|---|---|
| An icon with a tool window is written so that nobody can read it, not even 3.1 (a length lands in front of the file) | Written right |
| `FreeDiskObject(NULL)`, freeing a list twice: the machine goes down | Nothing happens |
| A list not made with NewList: GetIcon loses the memory | The list is made |
| A file cut inside the count of tool types: goes on with what was in memory | Refused |
| Writing fails half way: half an icon stays | It is deleted (not tested: needs a full disk) |
| A string without its 0 at the end | Gets one |

The Ram Disk has a picture of its own, a memory chip: our Workbench asks for it with `GetDefDiskObject(0x52414D44)`, which gives `ENV:sys/def_ram`, `ENV:sys/def_disk` or the built-in one. Other icon libraries answer NULL, then it is the disk's.

The built-in icons have 3.1's sizes, flags and drawer windows, but the pictures are our own: lists of rectangles, drawn when asked for.

## Tests

- `python tests/icontest.py` (`tests/iconcmp.c`, Copperline, 80 s): the same calls to 3.1's and ours, 878 tests: real icons, cut and altered ones,
  every function. `SEED=` gives other damaged icons, `orig` compares 3.1 with itself. Seeds 5, 77 and 102 no difference; 101 and 103 three each, all
  the cut tool type count above. With images without a pointer (new): 890 tests, seed 5, no difference. With drawers that stop in their last 6 bytes: 914 tests, no difference. The two tool window cases are counted as "known".
- `python tests/iconwork.py ROM ROM`: opens, selects, snapshots, copies and shows information in Workbench by mouse and keyboard on both, then compares
  the icon files: the same.
- `python tests/iconwatch.py ROM`: which vectors Workbench calls. `tests/iconlist.py`: what a FreeList and a drawer's data look like. `tests/icondefs.py`: pictures of the built-in icons.
- On a real A4000 (68060): up in 26 s, 876 tests, no difference. 100 times GetDiskObject and FreeDiskObject: 0.30 s, 3.1's 0.48 s; built-in icons
  the same speed (0.16 and 0.14 s).

## Not tested

Colour icons on a 68000, or with little memory. Formatting, leaving out, icons bigger than 20 KB, little memory, a full disk.
