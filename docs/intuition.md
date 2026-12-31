# intuition.library

Begun. It is done in parts, like graphics.library: each call is compared with 3.1's in a running 3.1 until all are there, and only then it becomes a module for the ROM.
**It runs in the emulator and, on a real A4000: Workbench, the Palette and Time preferences. Real mouse clicks and everyday programs are still to be tried there.**

## Calls through the library's own table

3.1's intuition makes some of its calls through its own jump table, so a program that patches them sees those too. Ours has to do the same (`tests/wbcalls.c` lists them, for two ROMs side by side):

- The Workbench is opened with `OpenScreenTagList(NULL, SA_LikeWorkbench, SA_Type WBENCHSCREEN, SA_Title, SA_PubName)`, whoever asked for it: `OpenWorkBench`, `LockPubScreen`, `GetScreenData`, `OpenWindow`.
- `OpenScreen` calls `OpenScreenTagList`; `CloseScreen` of the last screen calls `OpenWorkBench`.

**No bitmap for the Workbench** (`tests/wbfail.c`, `tests/wbfail.py ROM31 ROM`). When there is no bitmap for a screen with `SA_LikeWorkbench`, 3.1 opens it once more inside the same call: Hires, four colours, standard size in place of the settings. What the program asks for itself stays (its `SA_Depth`, `SA_DisplayID`), and `SA_ErrorCode` keeps the error although the screen opens.
Ours gave up. PrismRTG says a mode has up to 24 bits, takes the setting, and then refuses a screen bitmap deeper than 8: with 3.1 a small Workbench on the card, with ours no screen and a black display (issue 3). Now the outcome is the same as with 3.1 in six modes and depths, and with PrismRTG in an emulator, in a 16-bit and a 32-bit mode.
Not the same: which bitmaps are tried on the way. Ours asks for one plane by plane before it falls back.

At first ours called itself directly. PrismD patches `OpenScreenTagList` and never heard of the Workbench: the screen had the card's mode, everything ran, and the monitor stayed grey. Now it calls through its library table, PrismD has the screen, and the card's memory shows the Workbench.
A picture made with `ReadPixel` cannot show this fault. PrismRTG's `prismgrab` reads the card and says "the front screen isn't a Prism screen".

| Part | |
|---|---|
| 1. classes and objects; images, borders, texts; small calls | **done**, 20 calls, 7 classes |
| 2. system images (`sysiclass`), `pointerclass` | **done**, 2 classes |
| 3. screens with their DrawInfo, public screens, Preferences | **done**, 40 calls |
| 4. windows, their borders, IDCMP messages | **done**, 25 calls |
| 5. gadgets and their classes, the input handler, menus | **done** |
| 6. requesters, alerts, the module, the ROM | **done** in the emulator |

## Part 1

`src/intuition`: `class.c`, `image.c`, `misc.c`; `calls.h` lists the calls. 6.2 KB, C, no global data.

- `MakeClass`, `AddClass`, `RemoveClass`, `FreeClass`, `NewObjectA`, `DisposeObject`, `SetAttrsA`, `GetAttr`, `NextObject`
- `DrawImage`, `DrawImageState`, `EraseImage`, `PointInImage`, `DrawBorder`, `PrintIText`, `IntuiTextLength`
- `CurrentTime`, `DoubleClick`, `AllocRemember`, `FreeRemember`
- `rootclass`, `imageclass`, `frameiclass`, `fillrectclass`, `itexticlass`, `icclass`, `modelclass`. The instances are as large as 3.1's.

What 3.1 does and the documentation does not say, found by trying; ours does the same:

- The caller's write mask (`rp->Mask`) does not count for images, borders and texts. In a frame drawn by `IM_DRAW` itself it counts for the edges, not for the inside.
- `EraseImage` erases all images of the chain. A border keeps the caller's line pattern. `PrintIText` leaves the RastPort's position at the end of the text, the others leave everything as it was.
- `DoubleClick`: a gap of exactly the Preferences' time is no double click.
- `MakeClass`: the name of the class above counts more than the pointer. `FreeClass` takes the class out of the public list even if it cannot be freed.
- An `icclass` object's map changes the sender's tag list; `modelclass` gives every member, and its own target, a fresh copy. A counter stops messages that go round in a circle. A model takes a member out before it disposes of it.

Different on purpose:

- **Frames that are too small, and unknown frame types:** 3.1 draws lines all over the picture. Ours draw what fits, or a frame of the default type.
- A class without a dispatcher of its own does what the class above it does. An object pointer of 0 is refused by `SetAttrsA` and `GetAttr`.

## Part 2

`src/intuition/sysimage.c`, 7.1 KB.

**`sysiclass`**, the pictures of a window's and a screen's gadgets, arrows, check mark, round button and the menu's two signs. Sizes, attributes, edges and the pens for every state are 3.1's; **the symbols are our own drawings**, made from boxes in the size that is asked for. 3.1 keeps bitmaps.

- A picture is made the first time an object is drawn in a state (normal, clicked, inactive) and kept in chip memory, only in the planes in which its pens differ. After that it is one blit. At most six are kept per object, `OM_SET` drops them; without memory, or above 128x128, it is drawn directly.
- `Which` 0, 1, 3 and 5 (depth, zoom, close, screen depth) take a height and no width; the size gadget and the arrows take neither; check box, round button, check mark and Amiga key take both. The last two follow the baseline of the font.
- Without `DRIF_NEWLOOK`, and on screens with one plane, 3.1 draws the gadgets in the old way: filled while active, the other way round when clicked or inactive. With one plane light and shadow are the same pen, so shading would give a solid block. Ours does the same.

**`pointerclass`** keeps what `NewObject` is given. The sprite is made when a window gets the pointer (part 4).

Different on purpose:

- `SYSIA_Size` above 2: 3.1 reads past its table and uses what is there. Ours makes no object.
- Without `SYSIA_DrawInfo` the test with 3.1 ended without a result; ours draws, with the pens from `IA_Pens` or default ones.
- `ImageData` is 0: there is no bitmap of 3.1's kind to read.

`GetScreenDrawInfo` and `FreeScreenDrawInfo` moved to part 3: what they return belongs to the screen.

To do: `ICTARGET_IDCMP` (a message to the window) comes with the windows; until then nothing is sent.

## Part 3

`src/intuition`: `screen.c` (opening, closing, pens, title), `display.c` (who is seen, moving, order, buffers, beep), `pubscreen.c` (public screens, Preferences). 40 calls, 10.5 KB. One semaphore guards everything.

What 3.1 does and the documentation does not say, found by trying; ours does the same:

- **Pens.** `SA_Pens` empty: the new look with 3.1's defaults, on one plane the black and white set. 1 to 9 pens: the bar gets detail and block pen; from 10 on what is missing comes from the defaults. Pens are cut to the colours there are (halfbrite depth - 1, HAM depth - 2). No `SA_Pens`: the old look.
- **`SA_FullPalette`** sets the last four colours of a screen with three planes or more, of a HAM screen with two real colours only the last two.
- **Place.** Without width and height a screen starts at the corner of its display clip. The clip is the text overscan, made larger for a screen that is larger. `SA_Exclusive` screens stay at the top of it.
- **Order.** A screen ends three lines above the one in front of it, with `SA_MinimizeISG` as few as graphics.library asks for. Another monitor than the front screen's, or no line left: hidden. The View's own list keeps the order of opening.
- **Pens that are taken** (`tests/pensleft.c`, 1 to 8 planes, all the same as with 3.1): those of `DrawInfo`; from 32 colours up 17 to 19, the pointer's; from 8 colours up the last four of the Workbench and the last two of a screen with `SA_LikeWorkbench`. All are shared.
  Before, a program could get the upper colours of an 8-colour Workbench for itself and change them.
- **Attached screens** follow their parent up and down, not sideways, and keep their distance to it, counted from the start of the display clips, in the child's lines. A new child opens in front of its family. If a child or a parent closes, the other one comes back inside its limits.
- A public screen without a title gets its name as title; "name in use" comes before "unknown mode"; the last screen that closes opens the Workbench.
- **Interleaved:** a screen like the Workbench's is, as in 3.1, unless `SA_Interleaved` says no (by fboldog). One blit moves all planes, so nothing scrolled or dragged has wrong colours on the way. Without a piece of chip RAM that
  large the planes lie apart. 3.1 also keeps them apart when ScreenMode's preferences name a mode that is not there; ours does not.
- `SetPrefs` takes everything but the position of the View. `DisplayBeep` shows the complement of colour 0 for seven or eight frames.

Different on purpose: the pictures in the depth gadget and the pointer are our own drawings. A screen takes 240 bytes less chip memory.

Not the same yet, 3 of about 1,600 random cases: a screen below its lower limit (3.1 puts it back at some calls, ours at others), and one that lies completely above the display (3.1 hides it, ours only moves it out of sight). The random test leaves two mixtures out: `SA_Exclusive` together with `SA_Behind` (a private flag of 3.1), and a parent and child of which only one is interlaced (one line's difference).

For later parts: the input handler has to call `i_tick` once a frame (it ends the beep); the depth and drag gadgets are not objects yet; key repeat, pointer and `IDCMP_NEWPREFS` from Preferences.

## Part 4

`src/intuition`: `window.c` (opening, closing, borders, titles, messages, activation), `winmove.c` (damage, moving, sizing, zoom, order, pointer, menu lending). 25 calls, 10.8 KB.

What 3.1 does and the documentation does not say, found by trying; ours does the same:

- **Order of activation.** A new window comes after the active one in the `Parent`/`Descendant` chain. Closing the active window activates its `Parent`, on another screen too, otherwise the screen's first window; closing another one changes nothing.
- **Limits** count only with a size gadget. `WindowLimits` takes every value alone: 0 leaves it, one beyond the present size is refused. `SizeWindow` stops at the edge of the screen; `ChangeWindowBox` and `ZipWindow` move the window so that it fits.
- **Messages** after a new size: `NEWSIZE`, `CHANGEWINDOW`, `REFRESHWINDOW`, the first two even if nothing changed. Windows without GimmeZeroZero ask for a refresh after every new size, others only if they grew. Depth changes are told only with `WA_NotifyDepth`.
- **`OpenWindow`** without `WA_AutoAdjust` fails if the window does not fit; with tags alone `WA_AutoAdjust` is on. No screen given means the Workbench, not the default public screen.
- **Backdrop windows** lose their size, drag, depth and zoom gadgets; a new one lies in front of the older ones.
- **GimmeZeroZero:** the inside moves before the border, which decides what has to be drawn again.

Different on purpose:

- `SetWindowTitles(w, NULL, ...)` takes the title away at once, 3.1 at the next drawing.
- A title set in a window without a title bar is not drawn into its contents.
- Left out are 3.1's remains: parts of the old border in a title bar after a new size, a slice of a letter where there is no room for one, two wiped lines in the screen's title bar when a GimmeZeroZero backdrop window opens at the top.
- A window without width or height, which hangs 3.1, gets one point.

For part 5: gadgets of programs are not drawn, the pointer is only noted, messages carry no qualifier and mouse position, no `INTUITICKS`.

## Part 5, first half: gadgets and their classes

`gadget.c` has the calls (`AddGadget`, `AddGList`, `RemoveGadget`, `RemoveGList`, `RefreshGadgets`, `RefreshGList`, `OnGadget`, `OffGadget`, `ModifyProp`, `NewModifyProp`, `DoGadgetMethodA`, `SetGadgetAttrsA`,
`ObtainGIRPort`, `ReleaseGIRPort`, `GadgetMouse`) and the drawing of the old gadgets, `gadclass.c` the classes: gadgetclass, buttongclass, frbuttonclass, propgclass, strgclass, groupgclass. The input handler and the
menus are to come: so far nothing answers to the mouse. What 3.1 does, found with `tests/gadcmp.c`:

- A list is drawn from the last gadget to the first; then the highlight of the selected ones, custom gadgets with `GREDRAW_TOGGLE`. The window's outer lines and the system gadgets come after all.
- `gi_RastPort` is the RastPort of the screen's title bar, and `ObtainGIRPort` copies it, with the gadget's layer, all planes and JAM1 (`tests/ginfo.py`). So gadgets have the screen's pens and font, whatever the program has set in its window.
  It also stays when the call is over: 3.1's `datatypes.library` keeps a copy of the GadgetInfo and draws with it later, in a process of its own. Up to 1.0.1 ours lay on the caller's stack: MultiView showed only the first letters of a text.
- Buttons, hit answers and held knobs: three rules that gadtools' comparison brought up, in `gadtools.md`.
- Knob: ceil(room * body / 65535), at least 6x4; its place (room - knob) * (pot + 1) >> 16. `NewModifyProp` for one gadget draws only what changed. In the border the knob and its ground have the border's colour.
- String gadgets without an Extension have whole letters only. The cursor is always to be seen, and the text goes back as far as it fills the field. The label is drawn over the text.
- `GACT_BORDERSNIFF` is set by the border flags, `GTYP_GZZGADGET`, or the place (4 pixels of tolerance). These are drawn again when the window becomes active or inactive.
- Sizing: the old and the new boxes of the gadgets that go with an edge, and the borders, get into the window's damage list; what lies inside the new borders is cleared, and everything is drawn in the damage only. So the
  program's refresh covers the ground under a gadget that has gone.
- `PGA_HorizPot`, `PGA_HorizBody`, `PGA_VertPot` and `PGA_VertBody` do nothing.

Different on purpose: an frbuttonclass gadget that goes with an edge is drawn where it can be clicked (3.1 takes the raw position, so it is outside the window); a gadget with `GTYP_GZZGADGET` in a window without a border
layer is not drawn (3.1 draws it on the bare screen); no pieces of the old frame stay after sizing; a disabled propgclass gadget stays dotted all over when it is changed.

Tests: `PROG=gadcmp python tests/scrtest.py scenes` and `rnd FROM TO`. 30 fixed scenes with a 68030: 27 are always the same; `edges` differs by the frbuttonclass gadget above, and in `redraw` and `states` 3.1 itself draws a few stray points beside the gadget, which come and go with the
timing. With a 68000 eight scenes: seven are the same, in `bool` 3.1 itself stops at a label ours goes on with. Random windows full of overlapping gadgets, 256 cases: about 15 differ, by pieces 3.1 leaves behind and by the
order in which gadgets on top of each other or on the border come out. Not tested: gadgets in requesters, too little memory, a real Amiga, programs.

## Part 5, second half: input, string editing, menus

`input.c` is the handler behind input.device: pointer, activation, the system gadgets, outlines, keys, gadget help, time. `gadact.c` holds what the old kinds of gadget do with the mouse and the keys, `menu.c` the menus and their eight calls. New calls: `ActivateGadget`, `SetEditHook`, `SetMenuStrip`, `ResetMenuStrip`, `ClearMenuStrip`, `ItemAddress`, `OnMenu`, `OffMenu`.

What the tests showed besides the list above:

- *Menus:* the size of a menu's box is worked out in `SetMenuStrip` and kept in the menu (`JazzX` and so on); items that are changed later do not change it. A window with the old look draws with its own two pens and highlights by turning every plane over. One with `WA_NewLookMenus` draws with the screen's `BARDETAILPEN` and `BARBLOCKPEN`, whatever its own pens are, and highlights by turning over only the planes in which the two differ, pictures included. The Amiga key comes from the window (`WA_AmigaKey`), as the check mark does.
- *No answer:* a program that does not answer `MENUVERIFY` (from its own window) or `SIZEVERIFY` for three seconds is not waited for: it gets `MENUPICK` with no item, or `NEWSIZE`, and the mouse is free. If another window of the screen does not answer that a menu comes, the menu opens after three seconds all the same.
- *Unread messages:* `IDCMPUPDATE`s of a held gadget (qualifier `REPEAT`) stop when as many are out as the window takes repeated keys (`WA_RptQueue`, 3).

Ours is different in this:

- `MoveWindow` and activation by a program are carried out at once; 3.1 leaves them until the next input event.
- An answer to a verify message is noticed at the next event, at the latest after a tenth of a second.
- When unread updates are dropped, the next one that goes out has the present values; 3.1 sends old ones first.
- `WFLG_NEWLOOKMENUS` set by hand in an open window works; 3.1 then draws in the pens of the last menu with the old look.

The pointer on the screen, key repeat and `IDCMP_NEWPREFS` came with part 6.

`IECLASS_DISKREMOVED` and `IECLASS_DISKINSERTED` (from the file system) go as `IDCMP_DISKREMOVED` and `IDCMP_DISKINSERTED` to every window that asked, active or not, with code, qualifier
and address 0; the event goes on to the handlers below with `IEQUALIFIER_MULTIBROADCAST` (`tests/diskev.py`).

### For the input handler: what 3.1 does (`tests/inpcmp.c`)

- `IECLASS_POINTERPOS` counts lines as in interlace and columns as in high resolution. On a mode whose monitor says that a mouse step is one of its small pixels (`MouseTicks` under 16, a graphics card) it counts pixels. A press makes the window under the pointer active first (`INACTIVEWINDOW` to the old one, `ACTIVEWINDOW` to the new one) and is not told as `MOUSEBUTTONS` then; on the
  bare screen no window is active afterwards.
- `IECLASS_NEWPOINTERPOS` with `IESUBCLASS_PIXEL` and the qualifier `IEQUALIFIER_RELATIVEMOUSE` counts from where the pointer is (`tests/newpos.c`).
- `GADGETDOWN` with `GACT_IMMEDIATE`, `GADGETUP` with `GACT_RELVERIFY` and the button up inside; outside it is `MOUSEBUTTONS` with `SELECTUP`. While held, `GACT_ACTIVEGADGET` is set and `GFLG_SELECTED` follows the pointer;
  `GACT_TOGGLESELECT` keeps its new state. `GACT_FOLLOWMOUSE` gives `MOUSEMOVE`, one at the press. A disabled gadget gives `MOUSEBUTTONS`.
- Zoom: `SIZEVERIFY` at the release, then `NEWSIZE`, `CHANGEWINDOW`, `REFRESHWINDOW`. Size gadget: `SIZEVERIFY` at the press.
- With `VANILLAKEY` and `RAWKEY` together a key with one character comes as `VANILLAKEY`, cursor and function keys and Help as `RAWKEY`. Without a menu strip the right button gives `MENUPICK` with `MENUNULL` at the
  release, with `WFLG_RMBTRAP` both `MOUSEBUTTONS`.

## Part 6: requesters, alerts and the module

Calls: `InitRequester`, `Request`, `EndRequest`, `SetDMRequest`, `ClearDMRequest`, `BuildSysRequest`, `SysReqHandler`, `FreeSysRequest`, `AutoRequest`, `BuildEasyRequestArgs`, `EasyRequestArgs`, `DisplayAlert`, `TimedDisplayAlert`, and gadgets in requesters for the calls of part 5.

Kept different from 3.1:

- 3.1 leaves the refresh flags of a requester's layer set, leaves `ReqLayer` pointing at a layer that is gone after `CloseWindow`, and leaves bits of a requester's border in the title bar. Ours does not.
- While 3.1 waits for the second click of a double-click requester it swallows other clicks and keys. Ours delivers them.
- Alerts: 3.1's first frame has the wrong colours, and text outside the picture is written past its memory. Ours leaves such text out. After alerts 256 and 300 lines high 3.1 hung.
- 3.1's messages to the Workbench have leftovers in the unused fields, ours have 0.

### The module

`out/intuition.raw`, 83 KB (3.1's: 102.5 KB): `entry.S`, `vectors.c` (the table, made from `calls.h`), `start.c`, `math.S`, `pointer.c` (the pointer on sprite 0, the busy pointer, key repeat), `settings.c`. All pictures of pointers and gadgets are our own drawings.

`IPrefs` of 3.1 hands the settings over with a call that has no name, at -$240: data in a0, its length in d0, the kind in d1. What it hands over was found out by watching it (`tests/ipspy.c`) and by making the call with own data (`tests/setcmp.c`):

| Kind | |
|---|---|
| 1 | screen mode of the Workbench: mode, width, height, depth, flags |
| 2 | font: `TextAttr`, name, which one (0 the default font, 1 the Workbench's) |
| 3 | overscan: mode, position, text and standard size |
| 4 | patience for `IDCMP` checks, screen drag key, flags, the four Amiga keys |
| 7 | pointer: picture, offset, height, size, normal or busy |
| 8 | colours |
| 9 | pens for the `DrawInfo` |

Different here: the view's position while no screen is open; ours never reads past the length it was given. Not there yet: mode promotion, coercion, the menu flags of IControl, dragging screens with a key held, `WA_PointerDelay`, the screen's own gadgets as objects. A superhires screen gets even pointer positions only; 3.1 keeps the odd ones. The unit of the patience is assumed to be a tenth of a second, not measured.

Pointer and monitors (found with DblPAL and DblNTSC screens):

- The view gets its monitor and position before `MakeVPort`, which goes by them. Before that, such screens were cut off.
- The pointer is placed in the pixels of the screen below it, with that screen's viewport. The few lines between two screens belong to the front one.
- Offsets of old pointers (`SetPointer`, Preferences) are pixels of 320 across, counted from -1; those of a `pointerclass` object are the sprite's own pixels; those from the pointer settings count as they are. In y it is lines of 256.
- How wide the sprite's pixels are, is set for every screen (`VTAG_DEFSPRITERESN_SET`, AGA only): one pixel of 320 across, or what `POINTERA_XResolution` says. Lines are doubled where the monitor can, unless `POINTERA_YResolution` wants them fine; with the two "aspect" values the pointer gets wider if that is not possible.
- 3.1 decides the doubling only when the pointer changes, so a screen without a window can show it half as high; ours does the same, but starts with doubled lines.

Tests: `ptrpos MODE...` (position), `ptrhot MODE...` (offsets, resolutions, two screens), `sprres` (width in every mode). The same as 3.1 apart from the odd superhires pixel: positions in 19 modes, offsets and resolutions in 12, widths in 127.

A gadget in the window's border gets its picture in the state `IDS_INACTIVENORMAL` or `IDS_INACTIVESELECTED` while the window is not active, boolean gadgets as well as those of the button classes.

`tools/a4000rom.sh OUT.rom` builds the A4000 ROM with every module of ours, this one included; 37 KB stay free. It starts 3.1's Workbench in the emulator. With a scripted mouse the same things were done under both ROMs: opening the disk's window, dragging, sizing and zooming it, a menu, About, Execute Command with typing. The pictures differ in our gadget drawings only.

### What patches and tools for 3.1 look for

Found with a large ready-made system (Picasso96, FullPalette, NewIcons, ToolsDaemon), by watching 3.1 from outside:

- **`IntuitionBase` at `$60`** is the title of the system's requesters, "System Request". `locale.library` writes the text of the user's language there without asking anybody. Ours had the list of classes
  in that place up to 1.0: with a language chosen, `picture.datatype` and others found no class. `tests/deutsch.py`.
- `IntuitionBase` is 3150 bytes long, as in 3.1. From `$564` on lie the bases of exec, graphics, layers, utility and keymap, and a patch for `LockIBase` counts in the word at `$b3a`. `tests/ibpriv.c`.
- `WFLG_WBENCHWINDOW` can be set by whoever opens a window, and such a window is no visitor of the screen. ToolsDaemon and NewIcons look for it. `tests/winflags.c`, `tests/wbwin.c`.
- The Workbench screen has a font description of its own. A font from Prefs counts for the next screen, not for the requesters on the open one.
- Windows on a screen with the Workbench's font (`SA_SysFont` 1, so also on the Workbench) get the default font from Prefs in their RastPort and `IFont`, the one that counts when they open; on all other screens they get the screen's font. Intuition remembers the default font itself: what a program writes into `GfxBase->DefaultFont` does not count.
- A classic image goes to `BltBitMapRastPort` with the depth of the target bitmap, not always 8.
- All numbers go into system calls as whole long words. The compiler's macros leave the upper half of a register as it was; the ROM does not mind, Picasso96 does (disk icons were missing). `tools/longargs.sh` makes the macros that all modules are built with. `tests/fills.c` tries every way to fill in a window.
- Each time the display is worked out anew (`RethinkDisplay`, opening and moving screens) bitplane and sprite DMA go on. WHDLoad leaves them off when a game ends. `tests/dmaon.c`.
- Picasso96's `AllocBitMap` finds out for which screen a bitmap is meant from the registers 3.1 has at that moment: the screen in d4 and a3, a frame in a5 with the tags at 16. `ViewPort` and `ColorMap` with the mode must be there already, so `OpenScreen` makes them before the bitmap, and the pens after it (their number depends on the depth).
- `OpenScreen` sets the mode as `NormalDisplayInfo` and as `CoerceDisplayInfo`, and loads all colours once with the public `LoadRGB32`: a card gets its pens from that.
- `RethinkDisplay` holds `ActiViewCprSemaphore` over `MrgCop` and `LoadView`.

## Tests

    python tests/inttest.py rnd FROM TO [KIND...]     3.1 and ours with the same random input: draw, object, ic, misc, sys
    python tests/scrtest.py [SCENE...] | rnd FROM TO  screens: fixed scenes, or two or three random ones and eight moves
    PROG=wincmp python tests/scrtest.py ...           the same for windows: scenes, or four random windows and sixteen calls
    python tests/inttest.py speed                     the time of both
    python tests/inttest.py show | ours [SCENE...]    what they do, with small pictures

Random images, borders, texts, objects and models, 3.1's ROMs in Copperline: 3,000 cases with a 68030 and 240 with a 68000, 0 differ (frames only in sizes that 3.1 can draw). System images (kind `sys`: size, attributes, edges, nothing drawn outside; the symbols are not compared): 950 cases with a 68030 and 36 with a 68000, 0 differ; not compared are the edges of the round button in sizes of its own and of the menu's two signs. Kept and direct drawing: 156 cases, the same. `regcheck.py` names one place, a harmless test for 0; `halfcheck.py` none.

Microseconds per call, in Copperline, 3.1 in the ROM and ours in fast memory:

| | 68030: 3.1 | ours | 68000: 3.1 | ours |
|---|---|---|---|---|
| `DrawImage`, 24x12, 4 planes | 421 | 374 | 1864 | 1600 |
| `DrawBorder`, a box | 889 | 889 | 2050 | 2000 |
| `PrintIText`, 6 letters | 440 | 455 | 1708 | 1818 |
| `IntuiTextLength` | 137 | 85 | 784 | 500 |
| a frame drawn, 60x14 | 851 | 851 | 3333 | 3308 |
| a frame object made and disposed of | 430 | 234 | 2625 | 1323 |
| `GetAttr` | 145 | 46 | 889 | 265 |
| `SetAttrsA`, 2 tags | 212 | 86 | 1367 | 506 |
| a message through a model with 2 members | 449 | 305 | 2625 | 1739 |
| a depth gadget drawn, from the second time on | 449 | 396 | 2050 | 1783 |
| a close gadget made and disposed of | 5500 | 345 | 25500 | 2000 |

The first drawing of a system image in a state takes longer: the picture is made then. The drawing itself is graphics.library's, 3.1's here for both.

Screens (`scrcmp show|ours speed`), 3.1 / ours, milliseconds:

| | 68030 | 68000 |
|---|---|---|
| a screen opened and closed | 60 / 40 | 280 / 120 |
| `MakeScreen` | 4.1 / 1.9 | 22.7 / 10.8 |
| `MoveScreen` | 20 / 20 | 50 / 30 |
| to the back and to the front | 40 / 40 | 80 / 61 |
| `GetScreenDrawInfo` and freed | 0.19 / 0.19 | 1.30 / 1.28 |
| `LockPubScreen` and unlocked | 0.34 / 0.28 | 2.11 / 1.77 |

Most of them wait for the next frame (20 ms).

Screens: 25 fixed scenes with a 68030 and 14 with a 68000 are the same (the beep's end may be a frame apart). Random ones: 68030 0 to 800, 1000 to 1300 and 2000 to 2300, 68000 120 cases; the two differences are described in part 3. No memory lost.

Windows (`wincmp show|ours speed`), 3.1 / ours, milliseconds, two bitplanes in hires:

| | 68030 | 68000 |
|---|---|---|
| a window opened and closed | 34 / 12 | 195 / 49 |
| the same, GimmeZeroZero | 44 / 21 | 222 / 75 |
| moved | 36 / 18 | 63 / 38 |
| made larger or smaller | 54 / 12 | 200 / 47 |
| the border drawn | 8.1 / 4.3 | 42.5 / 22.2 |
| a new title | 1.7 / 1.0 | 9.3 / 5.1 |
| `ModifyIDCMP` off and on | 0.61 / 0.39 | 3.7 / 2.3 |

3.1 moves and sizes in the input device's task, so its two lines include waiting for a frame; opening it waits for that task as well.

Windows: 45 fixed scenes are the same with a 68030, 44 with a 68000 (in the scene `damage` 3.1 itself hangs there; ours gives what 3.1 gives with a 68030). Random ones: 360 cases with a 68030, one differs (a column of old picture that 3.1 leaves), 8 with a 68000, 0 differ. Nothing is lost after 240 windows, nor with every single allocation failing in turn while a window opens, moves and grows (`wincmp ours memory`).

Input (`inpcmp show|ours speed`), 3.1 / ours, milliseconds for one event or pair of events:

| | 68030 | 68000 |
|---|---|---|
| pointer moved | 0.87 / 0.42 | 4.9 / 2.1 |
| pointer moved with a gadget held | 1.4 / 0.8 | 7.7 / 4.4 |
| gadget pressed and released | 4.1 / 2.8 | 22.5 / 15.2 |
| key pressed and released | 1.4 / 0.7 | 7.6 / 3.8 |
| the same in a string gadget | 3.9 / 2.1 | 21.8 / 10.9 |
| a window dragged, a step | 2.4 / 1.5 | 11.3 / 5.8 |
| menus on and off | 8.5 / 7.5 | 40 / 25 |
| from one menu to the next | 8.3 / 8.7 | 31 / 36 |
| from one item to the next | 1.4 / 0.8 | 7.8 / 3.9 |

What goes on to the handlers below: as with 3.1, no timer events and no moves of the mouse, but the button in a window (`tests/below.c`: counts the events above and below).

Input: 65 scenes with a 68030, 44 the same to the last message and pixel. The other 21: ten show one of our own gadget pictures (close, depth, size), in the rest a tick or an answer comes a tenth of a second earlier or later, 3.1 waits for the next event (above), or an event or message has a value left over from an earlier one. 24 scenes with a 68000: nothing else. Not tested: a real Amiga with a real mouse, programs, random input, too little memory while a menu opens.

Not tested: too little memory while a screen opens; `MakeScreen` and the others returning graphics' errors; a real Amiga; programs that use the calls.

The distances in the system's requesters go by the size of the screen's pixels (`dri_Resolution`), not by the lace or hires flag, so VGA and DblPAL screens have the higher ones too: `tests/reqsize.py`, 17 modes with 10 requesters each, all the same. A propgclass gadget is drawn again at once when one of its numbers (total, visible, top) is another one than before; the direction alone draws nothing (`tests/propdraw.c`, 31 changes, all the same). Different: an object of a class made on top of propgclass is drawn by ours at once, and `OM_SET` returns 0; 3.1 returns 1 and leaves the drawing to the caller. The other gadget classes of ours draw then, too.

Requesters and alerts (`reqcmp`): 64 scenes with a 68030, 61 the same, the other three are the differences above; 15 with a 68000 and 20 in low resolution or 16 colours, all the same. Settings (`python tests/settest.py`): 9 of 10 scenes the same (the limits of the overscan differ by 4 points). With all of the ROM ours also `oldfont`: a font height from the old `SetPrefs()` counts here before the first screen is open, with 3.1 it does not. Border gadgets of inactive windows: scene `pale` of `gadcmp`.
