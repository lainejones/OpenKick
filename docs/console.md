# console.device

`src/console/entry.S`, `console.c`, `end.S`, version 40.100, 14.1 KB (3.1's: 15.7 KB), one build for every 68k: `out/console.raw`, `okrom.py build ... --swap console.device=out/console.raw`.

Sources: the NDK's headers and `console_lib.sfd`, the autodocs, and what 3.1's device answers and draws in the tests below. Not its code.

## How it works

- A write is drawn in the caller's own task, holding the unit's semaphore. There is no task of the device's own.
- The handler in input.device's list (name "console.device", priority 0) never waits for a unit. If a program is just writing, it notes what is to be done (size, refresh, cursor,
  marking, copying) and the writer does it before it lets go.
- Units 1 and 3 in a simple refresh window keep their text (the text map): characters, colours, and which line goes on in the next. It is wrapped anew when the window changes its size,
  and 24 lines above the page come back when it gets higher.

## As in 3.1, where the documents are silent or say something else

Device: units -1, 0, 1 and 3; `CMD_READ` with length 0 and a short keymap buffer give -4; after a write `io_Length` is 0 and `io_Data` has moved on; a read takes what is there.

Text:

- a character in the last column wraps at once. A line feed, IND or NEL right after that wrap is swallowed; CR, colours, EL, SO/SI and DSR do not end this, a tab and cursor moves do (but `E` counts it as one line)
- cursor left and right go on over the ends of lines, and scroll. A tab from the last column does too, and a tab backwards from the first
- a parameter of 0 counts as 1 everywhere. J and K clear to the end whatever the parameter is, except `2J`
- `CSI >n m`: the colour behind everything; what comes after it in the same sequence does not count
- while the colours are swapped (`7m`), an area that is cleared as a whole gets the background's own colour, but what scrolls in gets the one of `>n`. That includes `M`: one line of many scrolls, all lines are cleared
- 2 (faint) is pen 2, 22 takes back the default pen, `CSI SP s` makes the colours of now the default ones
- the mask of planes grows with each colour asked for, FF and ESC c set it back
- 7F is shown as a character, but swallowed in a sequence. An unknown ESC with 20-3F is skipped up to its final byte
- the upper half of the character set by SO is drawn one letter at a time, which shows where slanted letters touch

Input: raw events are reported as `CSI class;sub;code;qualifier;x;y;seconds;micros|`; window events go to the unit of their window, preferences and disk events to all, the others to the active one.
Right-Amiga-V gives `CSI 0 SP v` when somebody has hung in a hook (ConClip), otherwise the text itself. Marking only with unit 3; writing takes it off, a key does not.

## Different, on purpose

| | 3.1 | ours |
|---|---|---|
| keys that wait for a read | 252 bytes | up to 8 KB |
| `CMD_FLUSH` | gives error 4 | no error |
| a simple refresh window made smaller, then bigger | parts of old text stay in the picture | drawn anew |
| after `CSI n x` (text further right) the last column | one row of points is left when clearing | cleared |
| ESC c after another font was set in the window | old letters in cells of the new size | the new letters |
| history above the page | fewer lines | 24 |
| handlers in input.device's list | one, priority 0 | a second one, priority 51: ten times a second it looks where the mouse is, while something is marked (Intuition keeps the mouse's moves) |

## Tests

`python tests/contest.py WHAT 3.1.rom OURS.rom` runs `tests/concmp.c` in Copperline under both ROMs. OURS is 3.1's ROM with our console only (`okrom.py build ... --swap console.device=out/console.raw --pack`): it adds up the points of the letters, and a whole OpenKick image has a font of its own, so there every text differs. It reads the window back as text with its colours, and the unit's fields. 68030:

| | the same as 3.1's |
|---|---|
| `fixed`, 211 texts | 209 of 211 cells and fields; two differ by points outside the text |
| `fixed4` (16 colours), `split` (byte by byte) | as `fixed` |
| `rand SEED COUNT`, 420 random texts | 416; two are replies read in two pieces, one is slanted text at the right edge, one the last column of the table above |
| `keys` | 26 of 26 |
| `calls`, `resize`, `rest`, `snip` | all but the table above, and points beside the text |

Parts of them on 68000 (A500 Plus) and 68EC020 (A1200): the same. "Cells" means the text area: beside it 3.1 leaves bits of characters that were scrolled (seen with `MARGINS=1`).

A4000 (68060): starts in 26 s; `fixed 0 60`, `keys` and `snip` give the same as in the emulator (but for one "window active" report: the 68060 is done with it before the test asks for such events); the Shell works, also typing, marking, copying and resizing by hand. `out/conspeed` on a 16 bit Workbench on a graphics card, smart refresh:

| per second | 3.1 | ours |
|---|---|---|
| lines of 70 with scrolling | 294 | 357 |
| lines of 70 without scrolling | 363 | 380 |
| single characters | 2142 | 2439 |

The input task's stack: 2236 of 4096 bytes never used, as with 3.1's.

A fault of the compiler was found here: with -Os it counted a 16 bit loop in an address register whose upper half was garbage, and the loop never ended. `-fno-ivopts` avoids it,
`tools/regcheck.py FILE.s ...` looks for it in the assembler output (a hit has to be read: real 32 bit values are reported too). The other modules were looked through: none has it.
