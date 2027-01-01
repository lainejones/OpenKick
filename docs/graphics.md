# graphics.library

Begun. By far the largest module so far: 106,652 bytes and 163 public functions in 3.1. `src/graphics/` holds all of them. It is a module of its own (part 8) in every image. Before that the calls were
tested beside 3.1's (`tests/gfxcmp.c`) and patched into a running 3.1 (`tests/gfxpatch.c`). Written from the NDK's headers, the autodocs and what 3.1's calls answer, not from its code.

| Part | Calls | State |
|---|---|---|
| 1 | regions, RastPorts, pens and attributes, bitmaps and rasters, `ScalerDiv` (34 calls) | done |
| 2 | blitter: `BltBitMap` and its kin, `ClipBlit`, `BltClear`, `SetRast`, `RectFill`, `BltPattern`, `BltTemplate`, `ScrollRaster`, queued blits, owning the blitter (18 calls) | done |
| 3 | `Draw`, `PolyDraw`, `DrawEllipse`, `AreaMove`, `AreaDraw`, `AreaEllipse`, `AreaEnd`, `Flood` (8 calls) | done |
| 4 | text and fonts: `Text`, `TextLength`, `TextExtent`, `TextFit`, `FontExtent`, `ClearEOL`, `ClearScreen`, soft styles, `SetFont`, `AskFont`, `OpenFont`, `CloseFont`, `AddFont`, `RemFont`, `ExtendFont`, `StripFont`, `WeighTAMatch` (18 calls) | done |
| 5 | `ReadPixel`, `WritePixel`, `ReadPixelLine8`, `WritePixelLine8`, `ReadPixelArray8`, `WritePixelArray8`, `WriteChunkyPixels`, `BitMapScale` (8 calls) | done |
| 6 | bobs, collisions, animation: `InitGels`, `AddBob`, `AddVSprite`, `RemVSprite`, `RemIBob`, `SortGList`, `DrawGList`, `DoCollision`, `SetCollision`, `InitMasks`, `InitGMasks`, `AddAnimOb`, `Animate`, `GetGBuffers`, `FreeGBuffers` (15 calls); VSprites are in the list, but `DrawGList` does not show them yet | done |
| 7 | a: colours, pens, layer locks, super bitmaps, user copper lists (26 calls); b: copper lists of a view, sprites, VSprites, `GfxNew`; c: display database, monitors, `VideoControl`, start and frame interrupt | done |
| 8 | speed, above all on a plain 68000 (done); ROM font, the whole module in a ROM | next |

## Part 1: different from 3.1

- Regions: with too little memory a region stays as it was (3.1 can leave it half done). An empty region has the bounds 0,0,0,0; 3.1 leaves odd numbers there, and sometimes too large a box around others. A rectangle with its
  corners the wrong way round is ignored.
- The rectangles of a region are in another order than 3.1's. Neighbours are not merged: 3.1's layers.library loses parts of windows then.
- `AllocBitMap` with depth 0 crashes 3.1; ours returns NULL. If the rows of all planes together are longer than 65,535 bytes, 3.1 returns a broken interleaved bitmap, ours one with separate planes.
- `InitBitMap` and `AllocRaster`: widths over 32,752 are right (3.1 calculates with a sign).
- `SetRPAttrsA` takes only the documented tags; to 3.1 a plain 5 is `RPTAG_OutLinePen`.

## Found out about 3.1

- `InitRastPort` clears 78 bytes, not the 22 reserved ones behind: programs for 1.2 may have none.
- A friend bitmap only decides whether the new one is interleaved, and only if both have the same depth. Interleaved ones are at most 4,092 bytes wide in a plane and 4,093 rows high.
- Rows of a displayable bitmap are a multiple of 2, 4 or 8 bytes, by `GfxBase->MemType`.
- `ScalerDiv` adds `d - 1 - n / 2` before the division when it makes smaller, `d / 2` when larger; a result over 65,535 is what a 16 bit division leaves.

## Part 2, the blitter: different from 3.1

- `BltPattern` with a mask, `BltMaskBitMapRastPort` and `ScrollRaster` never write outside the layer or super bitmap; 3.1 does (into the next window, in front of a super bitmap).
- `BltPattern` with a mask in a smart refresh window that is partly hidden: 3.1 leaves out some words at the edges of the hidden parts, ours does not.
- `ScrollRaster` further than the rectangle: 3.1 clears past it, ours only inside. Just as far as it is large: 3.1 adds a stray pixel to what must be drawn again, ours does not.
- `ScrollRaster` in a simple refresh layer with a rectangle that begins outside it, above or to the left: 3.1 adds what came from there to the damage, ours does not. The picture is the same.
- `BltMaskBitMapRastPort` from an interleaved bitmap stays as in 3.1: the mask has the source's `BytesPerRow`. The autodoc for 3.2 calls that a bug, but we say that we are version 40, and programs build their mask for that.
- With too little memory for its list, a copy between two windows cut into more than six pieces leaves pieces out.

## Found out about 3.1's blitter calls

- `BlitLock` is -1 when the blitter is free, else the number of those who want it less one. Tasks wait with a Node on their stack in `BlitWaitQ`, are woken with `SIGF_SINGLE`; the queue goes before them, but after each queued blit a
  waiting task gets its turn. `Flags`: 2 the queue has the blitter, 0x80 it waits for the beam. The four calls keep d0, d1, a0, a1. `QBSBlit` limits `beamsync` to the last line; that line is timed by CIA B's alarm.
- The CIA resource has a copy of the handler's address: a new one in `GfxBase->timsrv` alone is never called.
- Who calls whom (for programs that patch): `RectFill` `BltPattern`; `EraseRect`, `ClipBlit`, `BltBitMapRastPort`, `ScrollRaster`, `BltMaskBitMapRastPort` (three times) `BltBitMap`.
- `BltMaskBitMapRastPort` goes by all of the minterm: bits 7 and 6 say what comes inside the mask, bits 5 and 4 what comes outside; 0 the source inverted, 1 the background inverted, 2 the background, 3 the source.
  So `$E0` is the usual one. It is three `BltBitMap`: `$90`, the minterm with the mask as the source, `$90`. Ours does `$E0` in one blit for each plane, the others as 3.1 (all 256 values compared with `tests/drawprobe.c`).
- `BltBitMap` with minterm 0 clears all planes of an interleaved bitmap, also when the source has fewer. The result counts blits: 1 for an interleaved pair with mask 0xff.
- `BltPattern`: the mask's first bit belongs to the left edge. If the mask's rows are just as wide as the words that the rectangle touches, exactly the rectangle is drawn (found with part 3: `AreaEnd` calls it so). Else, if a visible part has the whole width, only whole words are drawn, as many as lie between the words of both edges.
- `ScrollRasterBF` calls the hook for each strip that became free, but not in super bitmap layers: they are cleared.

## Part 3, lines and shapes: different from 3.1

- A line that a layer cuts has the same pixels as when it is whole. 3.1 sometimes loses one at a cut, and with `ONE_DOT` it draws such lines wrongly.
- `FRST_DOT` is cleared after each line. 3.1 leaves it set when a line was cut, and then draws the corner of a `COMPLEMENT` polygon twice.
- `AreaMove` after an ellipse: 3.1 first adds a line to an old starting point and paints what that encloses, ours does not.
- `AreaEnd` uses only as much of the `TmpRas` as there is, in several strips if need be; 3.1 writes behind one that is too small. A shape wider than all of it in bits is not filled, the result is -1. A shape is only worked out as far as the layer or bitmap reaches.
- `Flood` never writes outside the picture, which 3.1 does sometimes, and it is right in super bitmap layers, where 3.1 paints everything. If the `TmpRas` is too small or memory is short, it returns FALSE.

## Found out about 3.1's lines and shapes

- `Draw`: the blitter's own rule from the starting point, never with the ends swapped: `e = 4 * min - 2 * max`; one step along the longer way each time, along the other one if `e >= 0`. The pattern goes on through a polygon:
  the bit is `linpatcnt & 15`, afterwards `linpatcnt -= max(dx, dy)`, so the last pixel of a line and the first of the next one share a bit. Only with `COMPLEMENT` and without `JAM2`, and when `FRST_DOT` is clear, the first pixel is drawn once more, as if the pattern were set there: so it stays as it was, but changes where the pattern has a gap.
- `DrawEllipse`: from the side to the top, of the three next points the one with the smallest `|b*b*x*x + a*a*y*y - a*a*b*b|`. No pattern, no change to position and counter. With `ONE_DOT` only the outermost pixel of each row, and none in
  the middle column.
- `AreaInfo` flags: 0 start, 3 line, 2 level line, 0x83 and 2 the box of an ellipse; plus 4 if `AREAOUTLINE` was on when the point was added. An outline needs both: that bit, and the flag at `AreaEnd`. It ignores the line pattern.
- `AreaEnd` in `JAM1` with `AreaPtSz` 2 and no outline leaves the edge of the shape out, with or without a pattern. As odd as it is, ours does the same.
- What `Flood` in mode 0 cannot see in a simple refresh layer counts as colour 0.

## Part 4, text and fonts: different from 3.1

- `Text` without a layer stops at the end of the row; 3.1 goes on in the next one.
- The table of letter widths that `ExtendFont` makes has an entry for the letter that stands for unknown ones. 3.1 forgets it, and such a letter gets a random width.
- `ClearEOL` and `ClearScreen` work in an interleaved picture with one plane, where 3.1 does nothing, and never write past the end of an interleaved picture without a layer. `ClearScreen` in a super bitmap layer clears the corner it should.
- `TextFit` backwards with a font that runs from right to left gives the real extent.
- Letters are put together in a small buffer and brought into the planes by the processor, not by the blitter (`textfast.S` has the inner loops). The blitter is owned meanwhile.

## Found out about 3.1's text calls

- Pen: for each letter `a = pen + kern`, the letter at `a`, then `pen = a + space` (or `tf_XSize`) `+ TxSpacing`. The extent has all places of the pen and all letters in it. Bold: `MaxX` plus `tf_BoldSmear`. Italic: `MaxX` plus `baseline >> 1`,
  `MinX` less `(YSize - baseline + 1) >> 1`. No letters: width and height 0, `MaxX` = `MaxY` = -1. Negative spacing in a font with equal widths: `MaxX` counts the last letter's full width.
- Drawing: a row `y` of an italic letter moves by `(baseline - y) >> 1`; bold is the letter over itself, moved by `tf_BoldSmear`. The line is in the row below `baseline`, over the whole extent, only where neither the pixel nor the one beside it is part of a letter.
- `TextFit`: a limit's `MaxX` is itself already too far. `te_Height` of the limit is not looked at, only `MinY` and `MaxY`. Backwards the box must have one pixel more than the text, unless the letter just added is as wide as that or has negative kerning.
  Fonts with equal widths are calculated: a box that is narrower than what the styles add is then no limit at all. If nothing fits because the limit's width is smaller than one letter, everything is 0, otherwise the font's height is there.
- Colour fonts: a pixel of colour 0 is transparent in `JAM1`; with `INVERSVID` it is the inverted colour that counts. With `CTF_MAPCOLOR`, and `ctf_FgColor` between `ctf_Low` and `ctf_High`, that colour becomes the pen; `PlanePick` and `PlaneOnOff` are ignored.
  Only planes that the picture has count, except when a colour is mapped. One oddity more: a mapped colour of nothing but zeros (inverted: ones) in the picture's planes, to a pen of the same kind, is transparent (inverted: is not). All 8,192 combinations of pen, colour and planes were tried.
- `ExtendFont` marks a font without tables and without wide letters in `tfe_Flags0` (4). `OpenFont` weighs without the DPI of the fonts, `WeighTAMatch` with it: `REVPATH` 0 (the names do not count); each line too large 128, too small 32; a style too many: underlined 2048, bold 512, italic 1024; one that is missing 4, 8, 16.
- `RemFont` refuses ROM fonts, lets the others go at the last `CloseFont`.

## Part 5, pixels and scaling: different from 3.1

- The arrays go straight into the picture by the processor, not through the temporary RastPort and a blit for each row. Only its number of planes counts. The array is left as it was, 3.1 destroys it, and nothing is read or written beyond its rows.
- `ReadPixel` and `WritePixel` without a layer give -1 outside the bitmap, 3.1 reads and writes whatever memory is there. (`Rows` 0: only the width is checked.)
- `BitMapScale` with the same factors sideways: if the source starts further right in its word than the target, 3.1 fills the whole row with one word. Ours copies.
- `WriteChunkyPixels`: 3.1 draws some small arrays wrong, on a 68000 and with the older chips' ROM (40.63). Ours does not, and it needs no memory for it.
- The result of the line calls is a proper LONG, 3.1 leaves garbage in its upper half. An array call whose end lies before its start does nothing.
- `BitMapScale` does nothing if there is no memory for a row or two.

## Found out about 3.1's pixel calls

- A row of the array is the width rounded up to 16, whatever the temporary bitmap's size. Hidden pixels that nobody keeps read as 0. Planes that the temporary bitmap has not are left alone when writing. 3.2.3 is different there: it writes them as well.
- `WritePixel` goes by the minterms: mode 5 (`JAM2` and `INVERSVID`) sets `BgPen`, 4 and 6 do nothing, 7 inverts. `Mask` counts for all of them.
- `BitMapScale`: pixel `i` of the result is source pixel `(i * s + r) / d`, `s:d` the factors, `r = d / 2` if it gets smaller, `(s - 1) / 2` if larger. Up and down the same.

## Part 6, bobs and animation: different from 3.1

- A bob without `SAVEBACK` gets no holes. 3.1 clears the old places of other bobs only when it comes to one that saves its background, so afterwards it restores background over what it has already drawn.
- In super bitmap layers 3.1 sometimes draws a bob's picture with wrong rows, 3.2.3 too. Ours is what the picture says.
- Bobs in a scrolled layer, or in a super bitmap that is larger than the screen, are drawn as far as they can be seen. 3.1 leaves out all that lie beyond the size of the screen's bitmap.
- Two buffers: if a bob is taken out with `RemIBob` or added again, 3.1 can go round in circles for ever through the paths of the other buffer. Ours ends.
- A component whose `NextSeq` is itself only starts its time again; 3.1 adds its bob a second time and the list is broken.
- A lower object that is further left, not by whole words, is compared at the wrong place by 3.1's `DoCollision`. Ours is right, also for masks without any pixel.
- Without `OVERLAY`, and with planes that `PlanePick` leaves out, 3.1 cuts these planes with a mask that is not moved to the bob's place in its word. Ours moves it.

## Found out about 3.1's bobs

- `SortGList` and `AddVSprite` compare y and x as one number of 32 bits, so an x below 0 comes after the others with the same y. `AddVSprite` puts an object before those with the same place, `SortGList` leaves their order.
- `DrawGList` takes one bob after the other in the order of the list, those with `After` later: restore what is in the way, save, draw. `ClearPath` afterwards is the order of drawing, and a bob is taken away after those that were drawn over it.
- `GELGONE`: the bob lies wholly outside a rectangle from 0,0 of the size of the bitmap, in layers too, whatever `GelsInfo` says. It is neither drawn nor in the paths.
- `BOBSAWAY`: gone after one pass (`BOBNIX`), with two buffers after two (`OUTSTEP` in between). With two buffers place, path and buffer change places with the `DBufPacket`, `SAVEPRESERVE` with `BACKSAVED`.
- `SaveBuffer` is as wide as the bob, for all planes of the bitmap, with no word more as some books say.
- `InitMasks`: `BorderLine` comes from the first plane only (3.2.3 too). `AddAnimOb` leaves `Clock` alone.
- `Animate`: the next picture takes over place, flags and the links `Before` and `After`. A place is `(object + component + 32) >> 6`.
- `DoCollision`: with the borders, above by the object's Y, below by the last row with pixels, at the sides by `BorderLine`; then with all lower ones, by the lower one's `HitMask` and the upper one's `MeMask`, bit 0 left out; the lowest common bit says which routine.

## Faults of the compiler

gcc 6.5 (amiga-gcc) loads a WORD into the lower half of a data register and then uses all 32 bits as an index, if the upper half is garbage: `planes[i]` read a wrong plane pointer, by chance, depending on what the caller had left
there. `tools/halfcheck.py FILE.s` finds such places in the assembler output; all modules were checked, only this one was wrong. The tests now call with garbage in the upper halves of all 16 bit parameters.

In `Flood` it forgot to load the constant of `0xffff << (15 - n)` and shifted what was left in the register. No checker finds that, only the comparison did. Written as `0xffff0000UL >> n + 1` it is right.

A function that returns `UWORD` or `WORD` leaves anything in the upper half of d0. Callers of a library read all 32 bits (Intuition does with `CalcIVG`: screens vanished behind others), so library calls return `ULONG` or `LONG`.

## Tests

`tests/blittest.py`: `rnd FROM TO` (random calls of all 15 kinds, plain bitmaps and the three kinds of layers, both pictures, damage and results compared), `rnd1 FROM TO KIND`, `blitcmp large FROM TO` (more than one blit of the first Amigas),
`blitcmp speed`, `PATCH=1 blittest.py blitown [beam|speed|crowd]` (owning and queued blits, ours in the running library). `MODEL="A500Plus 68030" ROM=...` for the older chips.

Results of part 2 in the emulator: with the final version no differences in 1,644 comparisons (mostly `BltBitMap`, whose last fix came after the rest), before that none in 1,620 of all kinds on AGA; on ECS one in 900, that last fix; 230 large pictures; the owning and queue tests the same line for line,
130,000 turns of four tasks at once without a lost one; windows the same. Real A4000 (68060, under 3.2.3): 528 random copies and fills and 36 large ones the same with the final version. The other random calls differ from 3.2.3 in some cases (super bitmap layers, masks with interleaved bitmaps, damage);
the emulator with 3.2.3's ROM shows the same ones, with 3.1's ROM none: they are changes in 3.2.
Not tried on a real machine: our own `OwnBlitter`, `WaitBlit` and queue; they can only be tested in the running library.

Speed of part 2 (1/50 s, 3.1's or 3.2.3's first), layers in brackets:

| | copy | small copy | fill | small fill | pattern | template | masked | ClipBlit | scroll |
|---|---|---|---|---|---|---|---|---|---|
| A4000 68060, 3.2.3 | 23 24 (20 20) | 9 9 (11 11) | 52 52 (71 68) | 19 17 (28 25) | 43 41 (82 74) | 26 25 (46 46) | 50 18 (89 31) | 25 28 (91 127) | 34 34 (60 67) |
| emulated 68030, 3.1 | 23 23 (18 17) | 12 21 (11 21) | 49 53 (67 75) | 27 37 (49 49) | 60 52 (139 104) | 25 39 (57 88) | 55 21 (88 73) | 36 28 (124 159) | 35 46 (148 227) |

"Masked" is from part 6: one blit for each plane (mask, picture and background together) instead of three.

To do: small copies on a 68030, `ClipBlit` and scrolling in windows.

## Tests of part 3

`tests/linecmp.c`: `tests/blittest.py linecmp rnd FROM TO [0-8]` (random lines, polygons, ellipses, areas, `Flood`; plain and in layers; a software model of lines and of `Flood` says which side is right if they differ), `linecmp speed plain|layer`.
`tests/linemap.c` measures 3.1 alone. `tests/gfxworld.h` is what blitcmp and linecmp share.

Results in the emulator: AGA none different in about 1,700 comparisons apart from the points above, 498 on the older chips none; 588 areas drawn in strips with a small `TmpRas` the same as whole ones; windows the same with ours in the running library; blitter comparison repeated, none in about 2,300. Real A4000 (68060, under 3.2.3):
over 1,000, different only in super bitmap layers, as 3.2.3 in the emulator is too.

Speed (1/50 s, 3.1's or 3.2.3's first), in windows in brackets:

| | short line | long | level | upright | ellipse | triangle | Flood |
|---|---|---|---|---|---|---|---|
| A4000 68060, 3.2.3 | 18 20 (18 19) | 50 50 (63 67) | 100 14 (100 15) | 37 37 (55 58) | 9 7 (12 9) | 48 54 (77 61) | 72 17 (24 15) |
| emulated 68030, 3.1 | 18 26 (30 32) | 48 48 (106 94) | 95 30 (96 42) | 33 35 (121 108) | 28 33 (50 61) | 46 55 (57 68) | 76 30 (24 17) |

## Tests of part 4

`tests/textcmp.c`: `tests/blittest.py textcmp rnd FROM TO [KIND]` (made-up fonts of `tests/fonts.h`: proportional, kerning, right to left, colour, empty letters; all kinds of layers), `textcmp fonts` (849 answers of the font list), `textcmp speed plain|layer`.
`tests/textmap.c` measures 3.1 alone.

Results of the final version in the emulator: none different in 770 comparisons on AGA and 546 on the older chips, besides several thousand on the way there; a plain 68000 none in 84; windows the same with ours in the running library. Real A4000 (68060, under 3.2.3): over 1,900, two different, both `ClearEOL` in super bitmap layers.

Speed (1/50 s, 3.1's or 3.2.3's first), in windows in brackets:

| | one letter | 18 letters `JAM1` | `JAM2`, on a byte | bold | italic | underlined | proportional |
|---|---|---|---|---|---|---|---|
| A4000 68060, 3.2.3 | 20 13 (22 16) | 33 24 (34 25) | 33 16 (34 17) | 43 15 (44 16) | 39 14 (39 13) | 28 12 (28 14) | 64 33 (65 33) |
| emulated 68030, 3.1 | 39 59 (63 71) | 41 54 (49 59) | 41 42 (49 47) | 46 70 (52 74) | 42 54 (47 57) | 34 49 (39 52) | 67 92 (72 96) |

On a 68030 ordinary text is a little slower than 3.1's, bold and proportional text by about half.

## Tests of part 5

`tests/pixcmp.c`: `tests/blittest.py pixcmp rnd FROM TO [KIND]`, `pixcmp speed plain|layer`. `tests/pixmap.c` measures 3.1 alone.

Results in the emulator: over 2,600 comparisons on AGA, about 300 on the older chips and a plain 68000, none different apart from 3.1's faults above; windows the same with ours in the running library. Real A4000 (68060, under 3.2.3): over 1,100, different only with too few planes in the temporary bitmap (above).

Speed (1/50 s, 3.1's or 3.2.3's first), 8 planes:

| | read a pixel | write | read a line | write | read 16x16 | write | array | chunky | to a half | doubled |
|---|---|---|---|---|---|---|---|---|---|---|
| A4000 68060, 3.2.3 | 2 2 | 3 4 | 6 3 | 2 2 | 25 2 | 1 3 | 3 2 | 3 2 | 11 3 | 12 6 |
| emulated 68030, 3.1 | 5 7 | 7 10 | 17 14 | 37 14 | 50 13 | 63 12 | 50 12 | 51 12 | 46 23 | 48 33 |

## Part 7a, colours, pens, copper lists: different from 3.1

`src/graphics/color.c`, `view.c`, `lock.S`: 26 calls. Part 7 is done in three pieces: a (this), b copper lists of a view, sprites, VSprites, `SetRGB4/32`, `LoadRGB4/32`, `GfxNew` and what belongs to it, c display database, monitors, start.

- `AttachPalExtra` with a map of fewer colours than the bitmap has: 3.1 writes behind its memory and later gives out pens that do not exist. Ours shares only the pens the map has.
- `SetRGB32CM` takes the lower half of blue from its first byte; 3.1 from the wrong place (0x12345678 becomes 0x14 instead of 0x12).
- `GetRGB32` with 0 colours does nothing (3.1 writes 65,536 of them over memory); beyond the end of the map it stops.
- `GetColorMap` with more than 256 colours: the rest is black, 3.1 reads on behind its table. `GetRGB4` with a negative number gives -1.
- `ReleasePen` of a pen nobody has does nothing; 3.1 counts below zero and the pen is lost.
- `SetRGB4CM` does not mind what is in the upper bits of its arguments. Values over 15 run into the next colour, as in 3.1.

As in 3.1, measured (`tests/colmap.c`): the colours of a new map; the top bit of an entry stays (genlock); the distance of two colours is 4 times the largest difference, twice the middle one and the smallest one;
`FindColor` counts in sixteenths, of equally near ones the last wins; `ObtainBestPenA` takes a shared colour up to the distance (k / 2)^2, k = 8 * (highest shared pen + precision) / free pens, at most 100, else a new pen;
`OBP_FailIfBad` lets through up to 256 with precision 0, up to 1024 with 1, everything above. A full user copper list goes on in a block of 16; the last instruction moves there.
`SyncSBitMap` and `CopySBitMap` also copy the kept hidden parts of the layer.

## Part 7b, copper lists of a view, sprites: different from 3.1

`src/graphics/vport.c` (one viewport: `MakeVPort`, `ScrollVPort`, `SetRGB4/32`, `LoadRGB4/32`, `CalcIVG`), `merge.c` (`MrgCop`), `frame.c` (`LoadView`, `WaitTOF`, `ChangeVPBitMap` and its buffers), `sprite.c` (sprites, `GfxNew` and what belongs to it), VSprites in `gel.c`.

- A viewport that is hidden or was taken out of the view still knows where its instructions stood. 3.1 looks at the hidden bit only: colours set or scrolling done for one that was taken out change whatever stands there now. Ours forgets the place.
- `GetSprite` with a number that does not exist gives -1; 3.1 gives 0 for 8. `MoveSprite` with number -1 changes no pointer.
- Soft extended sprites: if the width of all sprites changes, 3.1 forbids moving the soft ones (`SprMoveDisable`) until they get a new picture, but also the one just asked for, and it keeps the bit after `FreeSprite`: the next program gets that sprite and cannot move it. Ours forbids only the others and clears the bit, `ScanDoubledSprites` too. 3.1 moves a sprite of another width if the pointer was changed before; ours never.
- `AllocSpriteDataA` with an output height above the picture's leaves the rest empty; 3.1 reads on behind the bitmap.
- `AllocSpriteDataA` refuses more than 64 pixels; 3.1 takes 80 and builds data no sprite can show. The data of a `FreeSpriteData` is found at the address `AllocMem` gave, whatever the alignment.
- `GfxAssociate` twice moves the node; 3.1 leaves it in both chains, and leaves entries behind after `GfxFree`.
- `DrawGList` with VSprites works without `nextLine` and `lastColor` (3.1 crashes) and clears `VSOVERFLOW` first, 3.1 never.
- Line doubling is refused on chips that cannot do it.
- For some laced views on the older chips 3.1 gets into an endless loop with VSprites; ours does not.

## An old Denise (OCS)

3.1 writes other lists for it, and ours do too: the display window is as high as the monitor allows, and the bit planes are switched on and off by `BPLCON0` after a `WAIT` for the first and the last line. Seven instructions
without effect stand in the first copper list where the others set the window. With the lists of the newer chips a line of old picture showed below a screen. 42 displays with `viewmap` and `viewcmp` on an A500 and an A500 Plus: the same but for addresses.

## Found out about 3.1's copper lists and sprites

All measured with `tests/viewmap.c`, `loadmap.c`, `sprmap.c`, `vsmap.c`, and done the same unless it says so above.

- Limits come from the default monitor (PAL: 312 lines, first line 29, columns 93 to 455, 226 clocks a line). The view's offsets move everything. A display clip cuts; the right edge is at most the view's offset + 332. Clamping at the first line does not move the picture if there are extras.
- Superhires fetches 32 bits on a grid of 8 clocks, the first one 32 pixels early; the older chips fetch pairs and fours of words. Too many planes for the mode: `MVP_NO_DISPLAY`. Dual playfield loads colours 0 to 2^d1 - 1 and 8 to 8 + 2^d2 - 1.
- `MrgCop`: a laced viewport's line n is (offset + n + 1) / 2, a doubled one's (offset + n) * 2; before the display starts there are as many lines as the colours take; lines are clamped to 5 (the user's to 0) and to the last one; `ffdf,fffe` before the first line over 255.
- The lines above the picture: `GfxBase->copinit` has colour 0 of the topmost viewport that is not hidden, both halves (words 7 and 11). `LoadView` and every call that sets colour 0 of something shown keep it up to date, `MakeVPort` and `MrgCop` do not. `LoadView` also puts the view's modes into `GfxBase->Modes`.
- `SetRGB4` with values over 15: the upper half of the colour becomes as if the bits were or'ed together, not carried on.
- `ChangeVPBitMap`: the old picture may be used at once if the beam has not reached the viewport's list or is below it, else in the next frame; the new one is displayed after one or two frames.
- Simple sprites count from the view's offset plus the viewport's, x in the viewport's resolution, y halved in a laced one, doubled in a doubled one. Extended ones lie one lores pixel further left relative to a viewport. The first line is at least 29. Hidden if below the viewport's end or wholly above it; without a viewport never. The attach bit stays.
- The width of all sprites is one: another one is only possible if nobody else has a sprite; the soft ones (free for the system) are hidden then until they get a picture of the new width. A move with another width does nothing.
- VSprites: position from the active view's offset, the viewport's is ignored; x scaled to lores, y not. A sprite is free again two lines after its last one. First choice is one whose neighbour (same colours) is busy with equal colours or not allowed, then any with a free neighbour. The three colours are always written, one line before.

## Part 7c, display modes, monitors, start: different from 3.1

`src/graphics/modes.c` (display database, `BestModeIDA`, `CoerceMode`, `SetChipRev`), `video.c` (`OpenMonitor`, `CloseMonitor`, `VideoControl`, the routines of a `MonitorSpec`), `start.c` (the beginning: chips, lists, monitor, first copper list, interrupts).

The records of a monitor in the database keep 3.1's form, because the monitor files (DblPAL, Multiscan, Super72 and so on) link their own ones in themselves. What belongs to a single mode of PAL and NTSC is calculated when somebody asks instead of being stored.

- `CoerceMode` has a rule of its own: the best mode of the wanted monitor that keeps the size and the colours. Where 3.1 gives no mode at all for halfbrite with too many planes, ours falls back to another one.
- `VideoControl` ignores values that make no sense (3.1 gives an unknown tag the answer of the next one and lets a chroma pen beyond the colours through). `VTAG_BATCH_ITEMS_ADD` without a list, and tag 0x80000038 without data, do nothing; the latter crashes 3.1.
- A viewport further left than its view, with a display clip or without: 3.1 leaves the right edge where it was and shows a strip that does not belong to the picture; ours cuts it.
- Halfbrite on monitors with their own frequencies: 3.1 sets a bit of `BPLCON0` that means something else there, ours does not.
- `CalcIVG` with `VTAG_FULLPALETTE`: 3.1 says 667 lines, ours 10.
- The wait that brings the copper below line 255 stands at the end of the monitor's own line; 3.1 takes a place that monitors with short lines never reach.
- Laced views with VSprites: in 3.1's merged list the beginning is sometimes missing, the bitplanes with it. Ours is complete.
- Not tried: A2024. Its monitor file brings its own `ms_MrgCop` and `ms_LoadView`; ours call them for every monitor (see below, graphics cards).

Found out, and done the same:

- Not the number of a mode says what the hardware does but its record: DblPAL's "lores" (0xa1000) has pixels of 70 ns and doubled lines, its laced hires is not laced. Copper lists, sprites, offsets all follow the record.
- `LoadView` programs `BEAMCON0` and the sync registers at once, not in the next frame; without a view the default monitor's. Rows and clocks of the monitor go into `GfxBase` (`current_tot_rows`, `current_tot_cclks`, `MaxDisplayRow`, `MonitorVBlank`), `SpecialCounter` counts every `MakeVPort`, `MrgCop` and `LoadView`.
- The first copper list has the resolution of the topmost viewport in `BPLCON0`, sprite scan doubling in `FMODE`, and switches `BPLCON3` for the colour of the border.
- Sprites: the first line is the one of the view's monitor. On monitors with doubled sprites (AGA) a sprite whose bit in `ScanDoubledSprites` is set is twice as many lines high, and bit 7 of its position says so. `GetSprite` always sets the bit, `GetExtSprite` with `GSTAG_SCANDOUBLED`; `ChangeExtSprite` sets or clears it by its own tags. 3.1 leaves the bit behind for the next sprite of that number, ours clears it in `FreeSprite`.
- A server of the frame interrupt at priority 10 writes `COP2LC`: in a laced view the list of the field that begins now. CIA B counts the lines of a frame, its alarm is the one for `QBSBlit`; the counter is set to 0 there.
- The database is the same byte for byte, private pointers left out (`dbcmp db`): on AGA, on ECS and as on the very first chips, with DblPAL, DblNTSC, Multiscan, Euro36, Euro72, Super72, A2024, NTSC and VGAOnly added.

## What the driver of a graphics card needs (Picasso96)

Picasso96 patches the public calls, but it also lives on what 3.1 does inside. All of this was found out by watching 3.1 from outside (`tests/vechook.c`, `monhook.c`, `gfxinner.c`, `gfxmem.c`, `cprlife.c`):

- `LoadView` and `MrgCop` only call the monitor's own `ms_LoadView` and `ms_MrgCop`, for every monitor; the work itself is what these point to at first. The view is on the stack, GfxBase in a6, nothing is locked. `ms_KillView` gets the monitor that is left in a0, under `ActiViewCprSemaphore`.
- A mode's `DTAG_VEC` record (`struct VecInfo`) leads to five entries: move a sprite; `ChangeSprite`; `ScrollVPort`; **a list, ended by 0,** of functions that `MakeVPort` calls with view, viewport, its extra and `Data` on the stack (the first and the last always, those between until one returns an error); colours have changed. The record is taken from `NormalDisplayInfo`, without one from `CoerceDisplayInfo`. The one for colours is called also if the colour stays the same.
- Copper lists, `CopIns`, `cprlist` and `DBufInfo` come from `AllocMem` with 3.1's sizes: a driver frees or makes some itself.
- `DBList`: each `DBufInfo` has two entries, link and counter in front of each message. Picasso96 has its own frame interrupt that reads this list, so the form counts. `FreeDBufInfo` takes the entries out.
- `DrawEllipse` in a window is left to the ROM. 3.1 draws with the public `WritePixel`, ours does so if that is patched; else our dots would land in the card's bitmap as if it had planes, or in somebody else's memory.
- `PATCHED(lvo)` in `graphics.h` asks whether a call still leads into the ROM; the fast ways inside are taken only then. `FAR(bitmap)`: not in chip memory.

`tests/rtgscr.c` draws with every call in a partly covered window, in 8, 16 and 24 bit and in native modes, with two and three buffers, and prints sums. In WinUAE with its own card and Picasso96: the same as with 3.1. In native modes `Flood` leaves gaps by chance while Picasso96 is active, with 3.1 as well.
At 16 and 24 bit `ReadPixel` gives random values with Picasso96, with 3.1 too, so the test reads the card's memory.

## Tests of part 7a

`tests/colcmp.c`: `tests/blittest.py colcmp rnd FROM TO [KIND]` (0 colour maps and pens, 1 user copper lists, 2 super bitmaps and layer locks), `colcmp speed`.

Results of the final version in the emulator: over 90,000 comparisons of colour maps, over 230,000 steps with copper lists, over 600 with super bitmaps, on AGA, older chips and a plain 68000: no differences besides the ones above.
Windows the same with ours in the running library. Real A4000 (68060, under 3.2.3): over 16,000, one difference: 3.2.3 rounds in `FindColor` differently from 3.1 for two nearly equal colours, as it does in the emulator.

Speed (1/50 s, 3.1's or 3.2.3's first), 256 colours:

| | 300 new maps | 300 `FindColor` | 300 `ObtainBestPenA` | 5,000 `SetRGB32CM` | 200 `GetRGB32` of all | 100 lists of 90 copper moves |
|---|---|---|---|---|---|---|
| A4000 68060, 3.2.3 | 1 2 | 8 3 | 4 2 | 1 0 | 2 2 | 1 0 |
| emulated 68030, 3.1 | 9 22 | 56 17 | 27 15 | 2 3 | 15 19 | 12 5 |

## Tests of part 7b

- `viewmap`/`viewcmp` (one viewport with everything `MakeVPort` depends on, and the merged list; `@FILE` for many), `loadmap`/`loadcmp` (`LoadView`, scrolling, colours, hidden and removed viewports, buffers; `s`: speed), `sprmap`/`sprcmp` (`simple`, `ext`, `data`, `nodes` FROM TO), `vsmap`/`vscmp` (FROM TO [s] [a]): the first one with the calls of the ROM, the second with ours. Each reports chip memory that is not given back.
- `tests/scrlook.py`: 14 real screens (lores to superhires laced, HAM, halfbrite, NTSC, 8 planes, pulled down, scrolled, sprites, VSprites, a user copper list), photographed with 3.1's calls and with ours in the running library.

Results of the final version in the emulator: all 14 pictures are the same, pixel by pixel, on AGA with 3.1 and 3.2.3, on the older chips with a 68030 and with a plain 68000, and as much chip memory is free afterwards. Windows (2 x 73 lines) the same.
Random viewports: 146 of 150 on AGA, 117 of 130 on the older chips, 72 of 77 merged lists are the same; the others start the fetch one step earlier or later or are faults of 3.1 looked at one by one. Sprites (129 sequences of extended ones, 44 of simple ones, 4,032 single moves, 88 pictures) and VSprites (over 70 scenes) are the same.
Real A4000 (68060, under 3.2.3), in a private copy of the library: 40 viewports, 24 sprite sequences, 8 VSprite scenes, `loadcmp`: the same lists as in the emulator, all chip memory back. There `MoveSprite`, `MakeVPort`, `MrgCop`, `LoadView` and the colour calls are taken over by the graphics card's driver, so compare with the emulator, not with the calls on the machine.

Speed, 100 calls in raster lines (64 us), 3.1's first, lores 4 planes:

| | `MakeVPort` | `MrgCop` | `LoadView` | `ScrollVPort` | `SetRGB4` | `LoadRGB4` | `LoadRGB32` | `MoveSprite` |
|---|---|---|---|---|---|---|---|---|
| emulated 68030, AGA | 3531 768 | 560 547 | 260 68 | 2103 481 | 505 311 | 490 367 | 767 724 | 102 112 |
| emulated 68000, older chips | 19678 3597 | 3099 2883 | 1430 365 | 11489 2835 | 2147 1276 | 1986 1636 | 4092 4021 | 538 593 |

## Tests of part 7c

`modemap`/`dbcmp` (`db`, `ids BASE`, `size`, `rev N`: the database), `modecall`/`modecmp` (best mode, coercing, `VideoControl`), `viewmap`/`viewcmp` (now with modes of any monitor and `VideoControl` tags), `monmap`/`moncmp` (a mode of any monitor shown, and what `LoadView` changes in `GfxBase` and in the first copper list), `sprmap`/`sprcmp mon ID...` (sprites there),
`startcmp` (what our beginning makes, against 3.1's), `startcmp run ID...` (ours takes over display and interrupts, 3.1's rest meanwhile). `modespy MONITOR "PROGRAM"` runs a test after a monitor file.

Results in the emulator: `LoadView` with DblPAL, Multiscan, NTSC, PAL and Super72 changes the same, sync registers included; sprites on four monitors the same; 72 combinations of `VideoControl` tags the same on AGA, 75 on the older chips; viewports on six monitors the same apart from the points above and from fetches that begin a step earlier or later.
Run by our own beginning PAL, laced PAL and NTSC come up and 3.1 takes the machine back afterwards. Everything from parts 2 to 7b that this touches repeated: viewports, loading, sprites, VSprites, colours, bobs, windows (2 x 73 steps); the 14 real screens the same pixel by pixel on AGA, on the older chips with a 68030 and with a plain 68000.
Real A4000 (68060, under 3.2.3), private copy: 24 viewports and 5 sprite sequences, the same lists as in the emulator.

The emulator shows a plain colour with DblPAL's laced mode, with 3.1 as well: the pictures of special monitors were compared by registers and lists, not by eye, and no real monitor has shown them yet. Our beginning has not run on a real machine either; that comes with the first ROM.

## Speed, and a plain 68000 (part 8, first step)

Found only with part 7b, with fast memory in the machine (`FASTMEM=8M`; without it our test code runs in chip memory and 3.1's in the ROM): on a plain 68000 our small calls took up to 2.6 times as long as 3.1's. The compiler's
better levels brought next to nothing, so the everyday cases are now written by hand, `src/graphics/blitfast.S`; whatever is not everyday goes on to the C version (`g_BlitAny`, `g_TextAny`, `g_DrawAny`, ...), which does everything.

- copies, templates, fills, clears: one source and one target blit, set up without a table of jobs.
- text in letters of 8 pixels, without styles, up to 80 of them and 12 rows: put side by side in a small piece of chip memory first, then one blit for each plane. The memory (988 bytes, taken once) is in `GfxBase->nreserved[3]`. Faster on a 68030, too.
- lines of up to 999 steps that lie in one visible piece; level ones without a pattern are filled. Polygon sides, the parts of clipped lines, the four symmetrical dots of an ellipse.
- ellipses with radii up to 400 are calculated in 32 bits; `WritePixel` without a layer has a way of its own.

Clocks for each call, `gfxbench` (3.1's calls and ours in the same machine), ours divided by 3.1's in brackets. The A4000 is a 68060 under 3.2.3, only the ratio is given:

| | plain 68000 before | plain 68000 | 68030, emulated | A4000 |
|---|---|---|---|---|
| one letter | (2.33) | 4987 3878 (0.78) | (0.82) | (0.89) |
| 18 letters | (2.55) | 12190 9974 (0.82) | (0.96) | (1.00) |
| short line | (1.78) | 1870 2424 (1.30) | (1.19) | (1.00) |
| long line | (1.00) | 8588 8588 (1.00) | (1.00) | |
| level line | (1.44) | 3463 2424 (0.70) | (0.24) | (0.12) |
| upright line | (1.51) | 2562 3047 (1.19) | (1.00) | (1.00) |
| triangle | (2.50) | 17731 25489 (1.44) | (1.09) | (1.20) |
| ellipse | (1.39) | 101958 50979 (0.50) | (0.53) | (0.60) |
| small copy | (2.57) | 2909 2909 (1.00) | (1.04) | (1.00) |
| small rectangle | (1.69) | 2701 2008 (0.74) | (0.77) | (1.00) |
| template | (2.50) | 2770 2909 (1.05) | (1.00) | (0.83) |
| scrolling | (1.76) | 11636 11636 (1.00) | (1.07) | (1.00) |
| pattern | (1.63) | 2632 2562 (0.97) | (0.92) | (1.00) |
| `WritePixel` | (1.67) | 831 1142 (1.37) | (1.35) | (1.60) |

`tests/gamebench.py ROM...` measures the same from a boot block, as a game would (it starts under 1.3, too), in an A500, 3.1 = 100: masked blits 189, `BltBitMapRastPort` 133, bobs 133, text in Topaz 9 116, `SetRGB4` 115, `RectFill` 109,
`BltBitMap` and `BltClear` 102, what is left of the processor beside the interrupts 98, `VBeamPos` and `LoadRGB4` 93, long diagonal lines 85. Small clears, letters of other fixed widths up to 16 pixels, `VBeamPos` and `LoadRGB4` were much slower until this was written.

Still slower: single pixels, short lines, triangles. Not measured: proportional fonts on a 68000, whose letters the processor draws.

Tests: `blittest.py gfxbench ours|rom LOOPS WHAT`, `gfxpatch -NAME...` (all calls but these, to find the one that breaks a running system). All comparisons of parts 2 to 7 were repeated on the 68030, the older chips and the plain 68000, the
14 real screens and the windows, too: nothing new is different. `textcmp` had never drawn a font like topaz (letters on byte boundaries), so nothing but the real screens found that the short way for fonts of another width than 192 bytes wrote
past its memory; kind 20 of `textcmp` does that now, with a zone behind the memory that must stay as it is, and kind 20 of `blitcmp` copies whole words and constant source planes. Which instructions the tests reach was counted: all of the
short ways but the branches for bitmaps of more than 8 planes, a blitter that is in use, and what is too long for one blit (that was compared with `blitcmp large`, not counted).

## Part 8, the module

`make out/graphics.raw`: `entry.S` (resident tag, start), `vectors.c` (the table of all calls), `start.c`, `font.c`, `muldi.S`, `end.S`. The ROM font is our own drawing in the size of Topaz 8 and 9: `topaz.txt` holds the pictures as text, `tools/mkfont.py` makes the data. `tools/a4000rom.sh` puts the module into the test ROM.

Runs in the emulator as the only exchanged module of 3.1's ROM (A4000, A1200 with a 68EC020, a 68000 with the older chips) and together with all our other modules: Workbench, drawers, moving, sizing and zooming windows, menus, Execute, screens in NTSC, DblPAL and DblNTSC.

Found only by running as the ROM's own library:

- Long horizontal lines (`blitfast.S`) destroyed a4, so `Draw` unlocked a layer that was none: the machine stood still after a drawer was opened. `tests/gfxkeep.c` now checks after every drawing call that registers, stack, layer locks and blitter are as they should be.
- `WeighTAMatch` does not look at the names (3.1 neither, `tests/weighname.c`). Ours did, and diskfont.library, which asks for sizes without a name, then found nothing for a request with `FPF_DESIGNED`: a font chosen in Prefs/Font did not load.
- `WaitTOF`: the node in `TOF_WaitQ` has the task as its name and the signal's number as its priority; the interrupt only signals, who waited takes the node out (`tests/tofwait.c`). Picasso96 replaces the frame interrupt by one of its own that expects this: with ours it hung at the first `WaitTOF`.
- PAL or NTSC: the ID in VPOSR, but where it gives no ECS chip and no NTSC the lines of a frame are counted, as an Agnus of the A1000 has no ID. Before that an NTSC A500 with OCS (Copperline's) got screens of 256 lines, cut off at the bottom. timer.device takes its clock from the same answer.
- The monitor files (DblPAL, DblNTSC, NTSC, PAL) use the start's own `MonitorSpec`, `REQUEST_SPECIAL` and the fields of a display record more closely than any test had: first values of a `SpecialMonitor`, record sizes, bits per colour, overscan limits.
- A dual playfield without its second half (no second `RasInfo`, or one without a bitmap) was refused by `MakeVPort`. 3.1 shows the first half and leaves the dual bit set; that is how a screen in such a mode is opened. Now the same.
- Doubled sprite lines went by the monitor alone; see `ScanDoubledSprites` above.

Different from 3.1: NTSC superhires overscan is 32 pixels wider, as with PAL; `total_rows`, `total_colorclocks` and `MaxDisplayRow` have real values where 3.1 has 0; `EraseRect` keeps d2 and d3.

It runs on a real A4000 (Workbench, preferences, `gfxkeep` 20 rounds, 0 wrong). Not tested: Multiscan, VGA, Euro and Super72 monitor files with this module.

Known differences of `BestModeIDA` and `CoerceMode`: for a desired size far from the nominal one, or random wishes, ours sometimes picks another mode (`modecmp grid`, `coerce`, `best`). For the usual sizes (320, 640, 1280 by 200 to 512) the answers are the same.

## Tests of part 8

`gfxkeep [ROUNDS] [SEED]` (above), `gfxlook` and `gfxspy` (what the start leaves in `GfxBase`; every call of a running system with its arguments), `copinit` (the first copper list), `msinit` (`OpenMonitor` and special monitors), `spralloc` (`AllocSpriteData`), `sprdbl MODE...` (which sprites are doubled), `dualpf` (half a dual playfield), `shifts`, `omcall`, `dilook`.

## Tests of part 6

`tests/gelcmp.c`: `tests/blittest.py gelcmp rnd FROM TO [KIND [TELL]]` (0 list, sorting, collisions; 1 masks; 2 bobs; 3 bobs in two buffers; 4 animation; 5 buffers), `gelcmp speed`. With kind 3 use TELL 128: no `RemIBob`, 3.1 hangs. `tests/gelmap.c` measures 3.1 alone.

Results of the final version in the emulator: about 12,700 comparisons on AGA, 2,600 on the older chips, 200 on a plain 68000, different in six, all in super bitmap layers (above); the blitter and text comparisons repeated, windows the same with ours in the running library.
Real A4000 (68060, under 3.2.3): over 3,400, different only in super bitmap layers, as the emulator with 3.2.3's ROM is too.

Speed (1/50 s, 3.1's or 3.2.3's first), 200 times 7 bobs of 3 planes, in windows in brackets:

| | saved, with mask | saved, no mask | mask only | picture only | 1,000 `InitMasks` |
|---|---|---|---|---|---|
| A4000 68060, 3.2.3 | 39 31 (45 37) | 39 31 (45 38) | 14 10 (16 12) | 13 10 (16 12) | 5 3 |
| emulated 68030, 3.1 | 76 74 (109 101) | 75 85 (108 119) | 27 23 (39 31) | 27 34 (38 50) | 5 5 |

## Tests of part 1

`tests/gfxtest.py` (Copperline): `rnd 0 16` (random input to both, regions also with memory requests that fail), `show [SCENE...]`, `speed`. `GFX=1 tests/laytest.py win ROM ROM 40 4`: windows under 3.1, the second machine with our calls
patched in, the same pictures.

Results: no differences apart from the ones above; over 18,000 refused memory requests without damage. Real A4000 (68060): the same, and the window test gives the emulator's pictures. There `AllocBitMap`, `FreeBitMap` and `GetBitMapAttr`
stay PrismD's: never patch those over a graphics card's driver.

Speed (1/50 s, A4000 68060): regions 19 against 52, pens 3 and 3, bitmaps 25 and 25. Emulated 68030: 69 against 229, 19 against 17, 24 and 24.

## Sprites and a covered viewport

- `ChangeExtSprite()` hides a sprite of a viewport that is hidden (`VP_HIDE`), as 3.1 does.
- The attached second half moves with the first one, once it was placed itself.
- `tests/logotest.py ROM`: the calls of a start picture with sprites and a quiet screen, 233 lines. Two differences are left: `GetExtSprite()` with `GSTAG_ATTACHED` gives 3.1's -1 a pair here,
  and the lines of a hidden title bar over a backdrop window are filled differently.
