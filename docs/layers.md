# layers.library

`src/layers/` (`entry.S`, `layers.c`), 10,036 bytes against 3.1's 12,832. All 32 functions of 3.1's library, version 40.100. Tried on a real A4000. The V45 functions of 3.2 (`LayerOccluded`, `HideLayer`, `ShowLayer`, `SetLayerInfoBounds`) are not there.

## How it works

- A layer has a list of ClipRects that covers its bounds: the visible ones first, then the hidden ones (`obscured` set to the frontmost layer that covers them), which have a bitmap of their own in smart and super bitmap layers. The bitmap starts at a multiple of 16 pixels, as graphics.library expects.
- Creating, deleting, moving, sizing and changing the order all go through `change()`. It works out the new lists of all layers concerned and takes all the memory first; only then the picture is touched: into the stores, on the screen, out of the stores, backfill, uncovered ground. With too little memory the call returns FALSE and nothing has changed.
- Neighbouring rectangles become one, so there are fewer ClipRects than with 3.1.
- With a clip region or between `BeginUpdate` and `EndUpdate` the list is a cut-out with stores of its own; the whole list waits in `Undamaged`.
- `DoHookClipRects` also serves the parts of a super bitmap outside the window. graphics.library 3.1 draws `RectFill` through it. Without a rectangle it does the whole layer, as in 3.1: Picasso96 creates each layer at the back without filling, brings it to the front and fills it so. `tests/nullrect.c`.
- graphics.library reaches this library through `gb_LayersBase`, and opening graphics.library while that is empty starts layers.library again. So the start only enters itself there; graphics.library is opened when something is first drawn.

## Order of the cuts

When a layer moves, the ones below are cut up anew. The changed layer is cut last: what the other layers hide keeps its shape, and the store with its picture stays as it is.
Before, nearly every store was asked for and copied again. A window moved over 12 smart ones (`tests/dragtime.c`): 16 to 24 stores a move became 8 to 12, as many as
with 3.2.3; on a 68030 with a Zorro II graphics card 66 ms instead of 138, on a 68060 8.5 instead of 11.1. Layers without stores keep the simple order.

With `SoftKick` and without `OkMMU ON` the same move takes 265 ms on that 68030, and each step of the outline 7.1 ms instead of 2.9.

## Different from 3.1

- With a clip region 3.1 moves, sizes and scrolls only what is inside the region; the rest of the window is then wrong (super bitmap) or not cleared. Ours handles the whole window.
- 3.1 now and then loses contents when a layer is moved (a cleared strip that is not in the damage list either). Ours keeps them; `laycmp` checks against the state before the step.
- 3.1 sets the refresh flags for a simple layer whose damage is all hidden: a refresh message for nothing. Ours does not.
- A new simple layer behind others, over a backdrop: 3.1 has the overlap in the damage list, without the flags. Ours has no damage in new layers.
- What lies outside the bitmap counts as covered. 3.1 writes past the bitmap there.
- `priority`, `OnScreen`, `OffScreen`, `Backup`, `Undamaged` hold other things. Hooks for the uncovered ground get a RastPort without a layer.

## Tests

`tests/laytest.py` (Copperline):

| | |
|---|---|
| `show [SCENE...]` | fixed scenes, printed by 3.1's library and ours |
| `rnd FROM TO [STEPS]` | random work on two bitmaps, compared after every step: order, bounds, flags, ClipRects, pixels, hidden contents, damage, super bitmaps, results. About 700 cases with 40 to 50 steps: no difference apart from the ones above |
| `nomem FROM TO [STEPS]` | every request for memory fails once: over 1000 refused calls, everything as before each time, no memory lost |
| `win ROM ROM [STEPS [COUNT]]` | `laywin`: seven windows of all kinds through intuition; the screen after every step is the same with both ROMs. `SPEED=1`: only the time |

Speed (`laywin SEED 100 s`, ticks, emulated A4000/030): 211, 207, 334 against 3.1's 465, 358, 588.

Real A4000: `laywin 5 40` gives the pictures of 3.1 in the emulator, windows on the RTG Workbench right.

Not tested: a real A2000 and A1200, games and programs that build their own layers, months of daily use.
