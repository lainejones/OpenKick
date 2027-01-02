# gadtools.library

Ours, `src/gadtools/`, 25,120 bytes (3.1's 40.4: 23,444), packed in the ROM 16,096. One module for every processor. It needs
intuition, graphics and utility.library 39, ours or 3.1's. Written from the RKM, the Autodocs, the NDK and from what 3.1's library does when it is called.

| File | |
|---|---|
| `entry.S` | the module's head, the vectors, formatting numbers, long division |
| `gadget.c` | all kinds of gadgets, their attributes, visual info |
| `listview.c` | rows of a list, scrolling, the palette |
| `image.c` | bevel boxes, arrows and the cycle sign |
| `message.c` | the message filter |
| `menu.c` | menus and their layout |

`make out/gadtools.library out/oktools.library`: the second is the same with another name, to run beside 3.1's.

## What was measured

- Palette: of the ways to share the colours out evenly, the one whose fields are nearest to a square on the display is taken (`(width - 3) / (height - 1)` against the shape of the
  mode's pixels), first among fields at least 7 wide and 2 high, then among smaller ones.
- Menu titles in a low-resolution mode are 2 wider than their text, else 8; the next title starts 8 after it in both.
- 3.1's class for sliders and lists answers `GM_HITTEST` with rubbish in the upper half of d0. See below.
- The library changes the mark of an MX button itself while it is held.

## Different from 3.1

- A string gadget's work buffer is as long as it says; 3.1 writes one character too many.
- `GT_FilterIMsg` hands back the message itself when there is nothing to change in it. 3.1 always copies.
- The signs in arrow and cycle buttons are our own drawings.
- Palettes of 40x12 or 100x12 pixels with many colours are shared out differently, in both cases into fields nobody can hit. A bevel box of 4x2 lacks one pixel.
- The bounds of the string gadget that belongs to a list are those of the gadget, not of the list.

`GTLV_ShowSelected` takes an `INTEGER_KIND` gadget as well as a `STRING_KIND`: the font requester has its size there, and did not open in 1.0. `tests/gtshow.c`. Different: with nothing selected when the list is made, 3.1 empties the string gadget, ours leaves its text.

## Tests

`python tests/gttest.py run TAG ROM LIBRARY [lores] [two]` runs `tests/gtcmp.c` in up to eight emulators (25 s) and keeps what it said in `out/gt/TAG.txt`; `diff TAG TAG [-v] [SCENE ...]` compares two of
them: gadget structures, pictures, messages, attributes. `SCENES="click drag,hold"` runs only these, a comma starts another emulator. 31 scenes, ours against 3.1's:

| | the same | not |
|---|---|---|
| 3.1's ROM, 68030, 16 colours, also 4 colours and low resolution | 26 of 31 | the points above |
| our ROM, 68030 | 27 | the same ones, and the 4x2 box |
| our intuition, graphics and layers, A1200 with a 68EC020 and A500+ with a 68000 | 27 | as before |
| a real A4000 with a 68060 and a ROM with our intuition and graphics, 25 scenes that need no clicks | 20 | as before |

No memory is lost (`run TAG ROM LIBRARY mem` runs each scene twice and says what is missing after the second time; in `vals` the test itself drops a gadget context, 240 bytes with ours and 160 with 3.1's). On a real A4000 the Palette and Time preferences were opened and their picture read from the screen's memory (`tests/grab.c`, `tests/grab.py`), which does not show what the monitor got: the monitor was grey at the time, because our intuition opened the Workbench past PrismD (fixed, see `intuition.md`); clicks there were scripted.

## What the test found in our intuition.library

Both libraries were also compared with 3.1's gadtools on our intuition, and three things were wrong there:

- Buttons without `RELVERIFY` (scene `plain`, 126 cases): intuition does not wait for the mouse button, the release is an ordinary `MOUSEBUTTONS` message. The mark is *turned round* whenever the
  pointer comes or goes, not set, so a program may change it meanwhile.
- Any answer of `GM_HITTEST` whose lower 16 bits are not 0 is a hit (scene `hits`). Ours asked for exactly `GMR_GADGETHIT`.
- The knob of a slider of the old look is shown inverted while it is held (scene `knob`).

A fourth fault came from the compiler: `v >> by` with two WORDs became `asr.l` on a register whose upper half had never been set. Now and then intuition found the screen *behind* the front one under the
pointer, and a click made the window inactive. `tools/halfcheck.py` finds this pattern now; of all modules only `input.c` and `pointer.c` had it.
Not tested: programs that patch gadtools, a real mouse.

## FreeMenus() and menus that a program changed

Programs hang items made by a second `CreateMenus()` into a menu, or take items out, and free each result by itself. 3.1 gives back exactly what the one `CreateMenus()` made, whatever the lists look like by then
(`tests/menufree.c`, eleven cases, the same with 3.1 and 3.2.3). Ours walked the lists instead: it freed the other call's items too, which the program then freed again, and lost the ones taken out. 3.2's TextEdit
stopped with an alert on closing. Now everything one call made is chained through the long word in front of each structure, and `FreeMenus()` follows that chain only.

## CreateMenus() and parts of a menu

A table may begin with `NM_SUB`: the result is the list of these subitems, and the first entry of another type ends it, without an error. Ours refused such a table. Lupe makes its list of screens that way,
and when it cleaned up after the refusal it freed a menu twice. An empty table is an error (`GTMENU_INVALID`). `python tests/menufrag.py REFERENCE.rom ROM`: 26 tables, with and without `GTMN_FullMenu`, the
same lists, errors and layout as 3.1.
