# con-handler: CON: and RAW:

`src/conhand/`, con-handler 40.100, 8,420 bytes (3.1's: 10,348). One build for all CPUs. Written from the NDK's packet documents and from how 3.1's 40.2
answers (`tests/hancmp.c`); its code was not looked at, only its name, option words and strings. Between the Shell (`shell.md`) and console.device (`console.md`).

## How it works

- Both device nodes start a process for each `Open`. It ends after the last `Close`. `*` and `CONSOLE:` reach the window that is there already.
- What is typed goes through the line editor into a chain of finished pieces; `Read` takes from there, to the end of a line at most.
- Ctrl-\ sets a flag: a read that finds nothing gets 0, once.
- Output waits while the editing line is not empty, and after Ctrl-S.
- `AUTO` with `NOCLOSE`, the boot shell's window, begins with the text at the start of exec. As in 3.1 it is seen only when something opens the window.
- Paste (`CSI 0 SP v`): a message with code $19 to the port `ConClip.rendezvous`; the answer is a list of `AllocVec`ed pieces, which the handler frees.
- Stack: 6,000 bytes of its own, unless the device node gives as much already (PrismD sets 8,192). 3.1's 3,200 were too few for patched graphics.

## Different from 3.1 on purpose

| | 3.1 | ours |
|---|---|---|
| longest line | 510 characters | 1,022 |
| Ctrl-\ with the cursor inside the line | cursor stays, later text is written over the line; with no read waiting the next line can come out shifted | cursor goes to the end first |
| `ACTION_UNDISK_INFO` | error 209; an `AUTO` window never closes again | answered, the window can close again |
| packets 2002 and 2003 (text pushed by a program) with several lines, or without a newline at the end | loses characters, types some into the window | delivered as given |
| after Ctrl-J | the second part of the line is not in the history | it is |
| title | 127 characters | as long as the name allows |
| raw mode, paste without an answer from ConClip | one stray character | nothing |

## Tests

`PROG=hancmp LIMIT=200 python tests/contest.py WHAT 3.1.rom OURS.rom` in Copperline; ROMs with only this module changed: `bash tests/conrom.sh`. 68030:

| WHAT | parts | differ |
|---|---|---|
| `edit`, 183 scripts of keys, reads and waits | 183 | 6: Ctrl-\ and Ctrl-J (table above) |
| `raw`, the same on `RAW:` | 183 | 1: paste |
| `open`, names and options, windows given by the program | 106 | 1: the long title |
| `packets` | 28 | 8: pushed text, `UNDISK_INFO` |
| `rest`, `clip`, `who` | 40 | 8: table above, stack, times, addresses, and the moment the window becomes active |

- `rand SEED COUNT`, random keys: 160 with seeds 31 to 34, the only two that differ have Ctrl-\ in them. Built with `CONX=-DSAME31`, which leaves the cursor where 3.1 does.
- Three reads and writes that wait at the same time can be answered in another order than by 3.1 (3 of 640 earlier random scripts).
- 68EC020 (A1200) and 68000 (A500 Plus): six groups each, no other differences.
- `shelltest.py`: 132 cases, 0 different. `edittest.py`: all seven.
- Real A4000 (68060, graphics card): starts in 28 s, typing, the line editor (`edita4k.py`), the Shell cases (13 of 132 differ, all because of the machine), 160 windows
  opened and closed: no memory lost.
- Not tried: a real A2000, and marking and pasting by hand on a real machine.
