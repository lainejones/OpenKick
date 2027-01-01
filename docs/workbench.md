# workbench.library

Ours is meant to take the place of 3.1's 40.5 (71,408 bytes, the largest module after intuition and graphics). In all images in place of 3.1's.
Look and behaviour as in 3.1 by default; other looks are for the user to choose, later, on disk (OpenBench).

Everything below was seen from outside in Copperline: `tests/wbspy.c` (calls into the library, process, windows, gadgets, menus), `tests/wbarg.c`
(what a started program is given), and screenshots.

## Parts

| Part | What | State |
|---|---|---|
| 1 | library, start and process, Workbench window, icons of the volumes, selecting, drawer windows with icons, scrolling, closing | done, 9,576 bytes |
| 2 | menus, starting tools and projects, `WBStartup`, Execute Command, About, Quit, ResetWB | done, 19,328 bytes together with part 1 |
| 3 | program calls: AppWindow, AppIcon, AppMenuItem, `UpdateWorkbench` | done, 22,476 bytes together with parts 1 and 2 |
| 4 | dragging: placing, moving, copying, dropping on programs; Snapshot, Clean Up, Leave Out, Put Away | done, 35,048 bytes together with parts 1 to 3 |
| 5 | Rename, New Drawer, Delete, Format Disk, Empty Trash, Information, `WBInfo` | done, 46,640 bytes together with parts 1 to 4, 28,752 packed |
| 6 | lists by name, date, size; All Files; other languages (`sys/workbench.catalog`); into the ROM, comparison with 3.1 scene by scene | done, 51,468 bytes in all, 32,832 packed |

## Part 1, compared with 3.1

`python tests/wbtest.py ROM` (Copperline, under 2 minutes): the same mouse and key scenes on both, the screens compared pixel by pixel. Opening RAM:, zooming, selecting with
Shift, opening and closing a window six times, and the plain Workbench: no pixel different. After three and after six openings the same memory is free.

- Differences left: the numbers in the title of a volume over 4 GB (3.1's overflow, ours are right), and one pixel of the scroll bar's knob.
- On purpose: a selected icon without a second picture, on a screen with more than 8 colours, has only its first four colours swapped, as with 4 colours and as 3.2 shows it. 3.1 inverts the whole colour number, which gives the last colours of the screen.
- The frame is the image plus 4 left and right, 3 above and 2 below; the line above and left has the corner pixels. Names start at half the difference, rounded down, plus 1.
- NewIcons leaves the frame out if its user wants that. It knows a frame by the calls (`Draw` and `RectFill` in a window with `WFLG_WBENCHWINDOW`) and by an 8 on the stack, 4 bytes behind the
  return address, where 3.1's Workbench happens to have one. Ours puts one there. `tests/framespy.c`.
- Volumes without a place stand below each other on one centre line. How icons get their places: part 4.
- Sizes: K below 10,240 K, then M: a guess that fits what was seen (25K, and disks of many GB).
- For the test `wbspy LOAD` takes 3.1's library out of exec's list and puts ours in, before `LoadWB`.

### Disks without a volume

A drive whose disk has no volume has an icon too, the default one for a disk: `DF0:NDOS` (blank), `DF0:KICK` (whatever letters the disk starts with), `DF0:????` (cannot be read),
`DF0:BUSY` (inhibited). Icons come and go with the disk. Format Disk gives the program the name `DF0:` without a lock; Open, Copy, Information and Leave Out only say in the title bar
why not, Snapshot does nothing. The same as 3.1, compared with a blank disk. Not compared: Rename behind its question (ours says that it is not a DOS disk), dropping icons on such a disk,
`????` and `BUSY`.

## Part 2, compared with 3.1

The same script, sets p, q, r, s, v, n and w (one set: `wbtest.py ROM p`, ours `px`): 47 scenes with projects, tools, several icons, missing tools, Execute Command, Quit, all the menus' states,
backdrop, Open Parent, Select Contents, ResetWB, and `WBStartup`. The screens are the same but for the title numbers of a volume over 4 GB. What a started program is given is the same
field by field. After one and after four started programs the same memory is free.

Differences on purpose:

- Stack: 3.1 gives a program what its icon says, 1,000 bytes too. Ours gives at least 4,096.
- `WBStartup`: 3.1 counts any program that ends as the one it waits for; ours waits for the one it has started.
- A drawer whose icon has no window data opens at 50,50 with 400 x 100; 3.1 does not open it.
- About has our own text.

Not there yet: the menu items of parts 5 and 6 only flash the screen.

## Part 3, compared with 3.1

Sets a, b, c and d with `tests/wbapp.c`, a program that adds and removes icons, menu items and a window at set times and writes down each message it gets.

- AppIcon: an icon in the Workbench window. One without a place goes below the volumes, like a volume without a place; a long name never starts left of the window. A double click, or Open, sends
  the message (type 8) without arguments, also when other icons are selected; with a tool or project among them the tool starts and gets the icon as an argument without a lock, its text as
  the name. With several selected AppIcons Open tells only the one selected first.
- AppMenuItem: at the end of Tools, in the order they were added. Its message (type 9) brings the selected icons of all windows in the order they were selected: a file as the lock of its
  drawer and its name, a drawer as its own lock and an empty name, an AppIcon as no lock and its text.
- Messages have version 1, class 0, length 0, and the time (types 7 and 9 only; an icon's is 0). `am_ArgList` is NULL without arguments.
- The three Add calls return NULL while the Workbench is not running. AppIcons are still there after ResetWB, and in the backdrop.
- Quit is refused while a program has workbench.library open.
- `UpdateWorkbench`: an open window of that drawer shows a new icon, a changed one (no longer selected then) or takes one away; the window of a drawer whose icon is gone closes. A file that
  comes or goes without the call is not shown.
- icon.library makes that call itself: after every `PutDiskObject()` that worked, and after every `DeleteDiskObject()`, with the file's drawer as the lock. Ours does too
  (`tests/iconwb.py`).
- An icon dropped on an AppIcon or AppWindow stays where it was; the program gets it as an argument, a window with the mouse position inside the window.

How ours does it (`app.c`): the calls only note what is wanted, under a semaphore, and wake the Workbench. A program never waits for a Workbench that waits itself, for a disk or an answer, and
its DiskObject and port are not used again once the Remove call has returned.

## Part 4, compared with 3.1

Sets e to k, t (memory) and u (what goes wrong): the same mouse and key scenes on both, then the screens and every file left on the disks. `python tests/wbtest.py ROM e`, ours `ex`; `tests/wbcmpq.py e` and `tests/wbcmpf.py e` compare them. Set u
needs `out/tmp/small.adf`, an FFS floppy named Small with 868,000 bytes used.

**Dragging.** Only the pictures of the selected icons follow the mouse; the icons stay until the button is up. In its own window an icon moves by what the mouse moved and lies on top
of the others. The place is only in memory until Snapshot.

**Dropping**

| On | What happens |
|---|---|
| drawer, volume or trash can, same volume | file or drawer and its `.info` are moved, saved place removed |
| open drawer window, same volume | moved, stands where it was dropped, selected |
| other volume | copied; the original stays selected |
| volume on volume | `SYS:System/DiskCopy` starts with both |
| volume into a drawer window | a drawer with the volume's name and a copy of everything |
| Workbench window | the icon moves there, nothing is written; dragged back into its window it is where it was |
| tool or project | nothing starts, it lies there |
| AppIcon, AppWindow | the program gets a message, the icon stays |
| existing name, moving | refused, screen title `Error while moving NAME: (203) object already exists` |
| existing name, copying | Replace, Replace All, Cancel |

**Places.** Icons without a saved place are taken in the order of their names. Cells are 66 wide, one every 78 from 6 on, filled from the top down and then to the right; an icon stands in the
middle of its cell, one with a longer name begins at the cell's left edge. 3 lines stay free between icons. A cell counts as taken when an icon comes nearer than 8 to it. In the Workbench window
a saved place that is taken does not count, and volumes and the icons left out of them come one after the other.

**Clean Up.** The window is cut into strips 36 wide, beginning at 0 or at the leftmost icon if that is further left. Strip by strip, from the top, the icons fill new columns, as many as fit the
window's height; a column is as wide as its widest icon or name, 7 apart.

**Snapshot** writes the icon's place, UnSnapshot removes it. Snapshot Window writes window and icon of the drawer into the drawer's icon, All also those of every icon in it. The Workbench window's
place, size and Backdrop go into `ENVARC:sys/wbconfig.prefs`, the file 3.1 uses. A volume without `Disk.info` gets one.

**Copy** makes `Copy_of_NAME`, then `Copy_2_of_NAME`. Dates, protection and comments of the files are kept.

**Leave Out** writes a line `:drawer/name` into `.backdrop` in the volume's root, Put Away takes it out again, the last one with the file. Icons left out are not shown in their drawer.

Differences on purpose:

- Ours writes only the changed numbers into an icon file; 3.1 writes the whole file anew. So whatever a newer icon format has in it survives, and nothing is lost when the power fails in between.
- A file that was only copied in part (disk full) is deleted. 3.1 asks. Files of a drawer that were copied in full stay, and the question is 3.1's (part 5).
- A move that worked for the file but not for its icon is undone.
- On OFS and FFS disks (30 letters a name) a `Copy_of_` name is cut to 25 letters, so that `.info` fits.
- While icons follow the mouse other programs go on drawing. What they draw just under the picture is covered by the old background afterwards.

Checked in Copperline only: 62 scenes and the 78 of parts 1 to 3 again, f, g, i and k also with every module ours. After one and after several drags, copies and Leave Outs the same
memory is free; moving takes 64 bytes for two more moves, with 3.1 too. Not compared: other fonts, a graphics card, more than one screen format, a real Amiga.

## Part 5, compared with 3.1

Sets 1 to 9 of `tests/wbtest.py`, compared as in part 4. `tests/wbinfo.c` calls `WBInfo` from a program. `src/workbench/remove.c` and `info.c`.

**Rename.** One window after the other for several icons, with the old name and the cursor behind it. The icon keeps its place and stays selected; an open window of the drawer gets the new title.
`/` and `:` do not get into a name. An empty or taken name: `Error while moving NAME: (203) object already exists`. Volumes are renamed with `Relabel()`.

**New Drawer** makes `Unnamed1` (or the next free number) with the default icon in the first free place, writes that place, and then asks for the name. Cancel leaves it there under that name.

**Delete** asks once, with the number of files and drawers. Windows of deleted drawers close, icons left out of them go, `.backdrop` too. The first thing that cannot be deleted ends it, with the reason in the
screen's title. **Links are deleted, what they point to stays**, in a drawer and for the icon's own object. Empty Trash does not ask.

**Format Disk** starts `SYS:System/Format` once for each selected volume.

**Copying that fails** in a drawer that was not there before: `Remove incomplete object?`

**Information** is a process for each icon, which calls `WBInfo` through the library's table. `WBInfo` runs in its caller's process and is back when the window is closed. What cannot be changed is not there: a file
without an icon has bits and comment only. Save gives the write and delete bits to the `.info` file too. A tool type is changed in the line below the list; New puts an empty one behind the chosen one.

Differences on purpose:

- Save writes the icon file only when something in the icon has changed, and for the stack alone four bytes. 3.1 writes it anew each time.
- After New the list shows the new line at once; 3.1's list still has the old picture then.
- The window takes the screen's font and grows with it, and goes back to topaz 8 if it would not fit.

Checked in Copperline only: 53 scenes of this part. The same memory is free after one and after three rounds of Information and of Rename. Not compared: other fonts, a write-protected volume, the zoom
gadget, long lists of tool types, a graphics card, a real Amiga.

## Part 6, compared with 3.1

Sets y, z, Z (lists), 0 and G (German) of `tests/wbtest.py`. `src/workbench/list.c` and `text.c`.

**Lists.** One line for each file: the name, 10 letters for the size (`Drawer` for a drawer), the eight bits, date and time. A line is the font's height plus one pixel. The column after the names starts behind the longest
name in the drawer. By date: the newest first; by size: drawers first, then the smallest. Only a click on the name selects, and names can be dragged; there is no place to drop them in a list, so within one nothing moves.

**What a window shows.** Show and View By belong to the window. A drawer that was opened from it does the same, unless its own icon says something. Snapshot, Window and All, write into the icon what the user chose in this
window (`dd_Flags`, `dd_ViewModes`), and 0 for what was not chosen.

**All Files** gives files without an icon a default one. Those cannot be left out on the Workbench; Snapshot makes the icon file.

**Languages.** All texts have the numbers of 3.1's catalog. A translated text is taken only if it wants the same arguments as ours: a wrong catalog cannot crash anything. Numbers get the language's separator. Catalogs of later
versions mark keys with `_`, which 3.1 shows and ours leaves out. The Information window grows with its longest label.

**Scrolling** copies what stays in sight and draws what comes in, also what was behind another window; a window with a picture behind the icons is drawn whole (by fboldog). Checked: the same points as after
Redraw All, up, down, sideways and with the knob, in front and half behind another window.

Differences on purpose:

- Files with the same date or size are sorted by name; 3.1 leaves them in any order.
- The up arrow stops at the first line; 3.1 scrolls on into nothing.
- Something dropped from a list on a drawer gets a free place there; 3.1 keeps the numbers of the old drawer, which may be on top of another icon.

Not compared: other fonts, other languages than German, a graphics card.

## Menus

- All windows share the state. New Drawer, Open Parent, Close, Update, Show and View By need a drawer window to be active; the menu Icons needs a selected icon, Delete a tool,
  project or drawer, Format Disk a volume, Empty Trash the trash can.
- Select Contents deselects the icons of the other windows. Open Parent does not select the drawer's icon. ResetWB closes all windows and opens them again, drawers too, not the screen.
- A program may close and open the Workbench screen (`tests/wbcycle.c`): works with ours. Without a pause between the two 3.1 hangs, in its own intuition with IPrefs, whoever's
  workbench.library is there.
- Execute Command: current directory `RAM:`, window `CON:0/25/640/150/Output Window/AUTO/WAIT`.
- Quit is refused while a program that was started from an icon still runs, or somebody else has the library open.

Checked in Copperline only: 31 scenes of this part (two of them wait for part 4), the 47 of part 2 and those of part 1 again, set d also with every module ours. The same memory is
free after programs have added and removed everything twice. No real Amiga yet, no other fonts, no graphics card.

## workbench.task

A resident of 3.1 that nothing starts by itself. LoadWB of Workbench 1.2 and 1.3 looks for it by name and makes a process of what is 40 bytes behind the tag, as a segment list (`rt_Init` is not looked at). Without it
an old boot disk gets no Workbench. Ours (`src/wbtask/wbtask.S`) keeps that layout and calls the library like today's LoadWB. LoadWB of 1.2 and 1.3 sends the process a message and waits for the reply, that of 1.0 and 1.1 sends none: the
process lets whoever started it go first, then answers what is there. `tests/oldloadwb.py`, with LoadWB of 1.0, 1.1, 1.2 and 1.3: Workbench comes up on 3.1 and on ours.

## Calls

| Offset | Call | Who |
|---|---|---|
| -30, -48 to -78, -90 | the documented ones | programs |
| -36 | gives a text of its own by number | 3.1's Workbench itself, nobody else seen |
| -42 | starts the Workbench: `d0` flags (0 seen), `d1` the caller's search path (BPTR), which is the Workbench's from then on. LoadWB's nodes are not from `AllocVec()`, so they cannot go to `NP_Path` as they are: DOS frees that with `FreeVec()` | `LoadWB` |
| -84 | what lies behind the icons: `d0` 1 the Workbench window, 2 the drawers; `d1` NULL or a record: a `BitMap *`, width and height in words. The caller keeps it, and lets it go after the call that replaces it. Gives back the record of the call before with the same `d0`, or NULL | `IPrefs`, from `ENV:sys/wbpattern.prefs` |
| -84 | the language: `d0` 5, `d1` 0. `IPrefs` calls it when another one was chosen. Menus, titles and texts change at once, also in open windows; it is done in the Workbench's own process. `tests/deutsch.py` |
| -84 | the fonts: `d0` 3 the icons' names, 4 the system font; `d1` a record: `TextAttr *`, `TextFont *`, draw mode in a word, front and back pen in bytes. Gives back the record before, as above: `IPrefs` closes its font and frees it, and does so with no other record (`tests/fontspy.c`) | `IPrefs`, from `ENV:sys/font.prefs` |

## Fonts

Icon names have the font, pens and mode chosen in Preferences Font. Lists have the system font; the columns behind the names take the icon font's pens. A new icon font, or new pens, take effect at once, and all open windows are cleaned up, as in 3.1. Differences: 3.1 does not draw an open list again when only the pens change; settings that are saved without a change leave the icons where they are. `FONT="icon,13,helvetica,3,2,1;sys,13,courier,1,0,0" python tests/wbtest.py ROM F`, with `late44:` in front to change them while windows are open.

## Behind the icons

Patterns and pictures of Preferences WBPattern (`src/workbench/back.c`): laid side by side from the window's corner; they stay when the icons are scrolled, and move with the window. Icon names have a ground of their own only if Font prefs says so (field and text). Lists have no pattern. `tests/wbtest.py`, sets `epat` and `elist` with `PAT=both` or `PAT=pic`: the same pixels as 3.1. Changing them while Workbench runs: `tests/wbpat.py`.

## NewIcons and Birdie on a graphics card

NewIcons 4 and Birdie make a mask of all the planes of a blit. `DrawImage` gives the planes above the picture's depth as empty ones, so every classic icon vanished on a Picasso96 screen as soon as one of the two ran.
Like 3.1's, our Workbench now blits an ordinary icon's picture itself, from a bitmap with the picture's own depth.
`tests/nibtest.py` (native) and `tests/p96test.py` (Picasso96 in WinUAE). Frames around icons: NewIcons 4's own setting or Birdie's `NOICONBORDER` takes them away.

## Process and windows

- Process `Workbench`: priority 1, stack 6,000 (ours 8,192, as copying calls deeper), a CLI with default stack 6,000 and command name `Workbench`, the search path given to -42. It opens the library itself, so the
  count is 1 while it runs; Quit is refused as long as somebody else has it open too.
- Workbench window: whole screen under the title bar, smallest 92 x 65, title `Workbench`, IDCMP `$D836E`. Drawer windows: IDCMP `$C036E`, title of a volume
  `NAME  77% full, 4,070M free, 4,061M in use`. Position and size from the icon; without them 50,50 and 400 x 100.
- Six gadgets of its own in the borders: scrollers right and below, two arrows each, ids 1 to 6.
- Screen title: `Amiga Workbench  2,027,488 graphics mem  8,135,272 other mem`, and the last message in its place. The numbers are read again when a window of Workbench becomes active, on a click beside the icons and when the menu button is let go (`tests/wbmem.c`: as 3.1), with ours also when a disk comes or goes and when a program that Workbench started ends.
- Information is a process of its own (`Information...`), 463 wide; Rename and Execute are windows of the Workbench, 400 x 67.

## What a started program gets

- A process with the tool's name (a default tool: as it stands in the icon, path too), priority 0 (`TOOLPRI`), the icon's stack, no CLI, no console, home directory the tool's drawer, input and output `NIL:`.
- The message: length 0, reply port the Workbench's, argument 0 the drawer and name of the tool, then the other selected icons in the order they were selected;
  a drawer or volume comes as its own lock with an empty name. The current directory is the tool's drawer, but not the same lock as argument 0's.
- `pr_Flags` is 0: DOS closes and unlocks nothing when the program ends. The Workbench does it when the message comes back, as many programs leave with argument 0's lock as their
  current directory.
- With several icons selected the first tool among them is started and gets the others; without a tool the first project's default tool gets all of them.
- `WBStartup`: highest `STARTPRI` first. After 5 seconds, or as many as `WAIT` says, it asks whether to wait on; the question goes away when the program returns. `DONOTWAIT` does not wait.
- No default tool: `The icon(s) have no default tool` in the screen's title. Tool not found: a request with Retry and Cancel.
