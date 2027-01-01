# The Shell (shell 40.100)

OpenKick's own command interpreter, in place of 3.1's `shell_40.2`: `src/shell/`, built as `out/shell.mod`, one 68000 build for every machine,
`--swap shell=out/shell.mod`. The A4000, A2000 and A1200 ROMs hold the same original.

The messages are dos.library's numbered texts (`k_text()`, codes from -100 down), so they come in the user's language; what 3.1 does not have, such as "did you mean", is in English.

Written from the NDK headers, the autodocs, Commodore's article "Writing a UserShell" (Amiga Mail II-65), the AmigaDOS manual and tests against
the original. The code of the original was not disassembled. Its first 80 bytes (ROMTag, segment words, the start of the first segment) were seen in
a hex dump, because dos.library needs them to be there: how it finds the two segments cannot be tested from outside.

## The core: the same as 3.1

Every rule below was taken from 3.1 by typing lines into it (`tests/shell/cases/`).

- **Order in a line**: alias, then comment and redirection are taken from the text as typed, then `$name`, then the first pair of back-ticks. So a `;` or
  `>` that comes out of a variable is only text.
- **Alias**: one step, no alias of an alias; `[]` is where the arguments go. A quoted command name has no alias.
- **Redirection**: `<`, `>`, `>>` after a space and outside quotes, the first of each. For `Run` only those right behind the word belong to `Run`.
- **`$`**: letters and digits, `${any name}`, local then `ENV:`, up to the first line end; an unknown name stays as it is. Without an `ENV:` no "insert volume" (3.1 shows it, 3.1.4 does not).
- **Back-ticks**: one pair a line, through a file in `T:`; when the command inside fails the line is not run.
- **`+`** at the end of a line joins the next one.
- **Where a command is looked for**: resident list, current directory, path, `C:`; then, if it is a directory, `CD` to it. The script bit runs `Execute`,
  or `RX` if the file starts with `/*` (ARexx).
- **Results**: `$RC`, `$Result2`, `Why`; `FailAt`; `NAME failed returncode N` only where nobody is typing.
- **Break**: Ctrl-D ends a script.
- **The built-in commands** (31 names) are entries of the resident list, so `Resident NAME REMOVE` and other Shells find them as before.
- **For programs**: the start packets of `Run`, `NewShell`, `System()` and `Execute()`, the fields of the process and of `CommandLineInterface`,
  `BootShell` and `CLI` in the resident list.

Deliberate differences: see the table at the end and `tests/shell/intended.txt`.

## Extras

The first four of eight planned ones. They are switched on by words in the variable `shell`; without it the Shell is 3.1's, but for the hints
below, which come only where somebody types.

    SetEnv shell "edit chain pipe errors"
    Copy ENV:shell ENVARC:                       (for every start)

The global variable counts for lines that are typed (`errors` also in scripts), so an old script never notices it. A script that wants chaining or
pipes says `Set shell "chain pipe"` itself: the local variable counts for every line of its Shell and goes on to `Run` and `System()`. With a local
variable the global one is not looked at (`Set shell none`: all off).

**Error texts.** Every added line starts with `-> `.

- Typing, no switch: `-> did you mean Assign?` after "Unknown command" when one letter of a resident command or a file in `C:` is wrong, missing, too many
  or two are exchanged; the reason and the name when a redirection file does not open; `-> its E bit is off`.
- `errors`: after "NAME failed returncode N" also `-> line 6: nosuch thing`. A script with `.key` runs from a copy with other line numbers: `-> in: ...`.

**`chain`**: `a && b` (b only if a gave less than 5), `a || b` (b only if a gave 5 or more), `a ;; b` (b always). From left to right, no brackets.
A blank on both sides, outside quotes and back-ticks. In a script only the last result of a chain can stop it (`;;` ends a chain). `Run a && b` runs all of it.

**`pipe`**: `Type list | Sort [] *`. `[]` is the name of the file with what came in; without `[]` it is the next command's input. The commands run
one after the other, through a file in `T:`. So the first must come to an end, and `T:` needs the room. **`PIPE:` is not used**, unlike planned: both commands
would have to run at the same time, each in a process of its own.

`Execute` in a chain or a pipe runs in a Shell of its own, as its lines have to run at once: what it sets with `Set`, `Alias` or `CD` is gone afterwards.

**`edit`**: the line editor, `src/shedit/`, a file: `Copy out/Shell-Edit L:`. The first Shell that wants it loads it and it stays in memory (9 KB) for the others.
Only at the prompt; a program that asks for a line gets the console's own editing, and so does the Shell if the file is missing.

| Keys | |
|---|---|
| Tab | completes commands (resident, alias, path, `C:`, current drawer), files, drawers, then volumes and assigns; again: shows them. `.info` files only after a dot; after `CD` only drawers |
| cursor up, down | older and newer lines; with Shift: only those that start with what stands before the cursor; the newest |
| Ctrl-R, letters | looks for them anywhere in the older lines; Ctrl-R again: further back; Return runs it, Esc takes it over, Ctrl-C leaves |
| cursor left, right; with Shift or Ctrl-A, Ctrl-Z | a character; start, end of the line |
| Ctrl-O, Ctrl-P | a word left, right |
| Ctrl-W, Ctrl-U, Ctrl-K, Ctrl-X | cuts the word before, all before, all behind the cursor, the line; Ctrl-Y puts it back in |
| Ctrl-T | undo; again: redo |
| Ctrl-L, Ctrl-C, Ctrl-\ | fresh window; drops the line; ends the Shell (empty line) |

Amiga-V works (through the clipboard, with `ConClip`). The history is `S:Shell-History`, the last 4 KB; a Shell adds its lines when it ends (`EndCLI`, close gadget),
so a reset before that loses them.

What it does not do: names with `"` or `*` in them are not offered. A line that needs more rows than the window has is edited right but shown wrong. After the window changed its size
the line on show is broken in the wrong place until Ctrl-L. Keys that arrive in the instant before the prompt is ready go to the next prompt, not to a program between.

| | Planned | Is |
|---|---|---|
| error texts, chaining, pipes, the editor's loader, in the ROM | 2.1 KB | 3.2 KB, after the whole Shell got 0.7 KB smaller by passing arguments in registers |
| editor file | 7 KB | 9.0 KB |
| editor memory per open Shell | 6 KB | 8 KB, and 7 KB for a moment at Tab |

Not chosen: `Each` (wildcards for any command), several back-ticks in a line, prompt with time and memory, `CD -`. An editor inside a console handler of ours would serve
every program; the 3.1 handler keeps its own history and gives no way to read or fill it.

## Needed from console.device

Nothing that 3.1's does not have, and it works with our own (`docs/console.md`) too. The editor uses: reports for cursor and shifted cursor keys, window bounds (`CSI 0 SP q`), cursor
position (`CSI 6 n`), paste (`CSI 0 v`) and close gadget (class 11, `|`); cursor up, down, left, right, erase to the end of the display, form feed. It does not use insert and
delete character. After the last column of a row it writes a blank and a return, so it does not matter whether the cursor waits at the edge.

## State

- Core and extras are done. **19.7 KB in the ROM, 3.1's has 18,016 bytes** (the core alone had 16,472). One 68000 build for all machines; `tools/check060.py` says ok.
- In the ROM. Packed ram-handler or con-handler: the machine does not start.
- Real A4000 (68060): `python tests/shella4k.py x-ok` runs the 132 cases there and compares with the emulator: 15 differ, all because of the machine
  (process numbers, memory, files in `ENV:`, no resident `Execute`, RAM:'s second results). `python tests/edita4k.py`: editing, history, Tab and programs that ask, right. `shleak`, both lists: no memory lost. The cases need a scratch current directory: some write files into it.
- A redirection that fails without an error number (PFS3, `>:::`) gave an empty `-> `; fixed.
- `python tests/shelltest.py 3.1.rom OURS.rom` (127 cases against 3.1, and 6 of the extras against `tests/shell/extra1.expect`): on 68030, 68EC020 and 68000 no difference but
  the 12 below. Each machine needs its own 3.1 ROM as the first one. `REF=old` keeps 3.1's answers of the last run.
- `python tests/edittest.py ROM`: keys and mouse in a real window: editing, history and its file, Tab, programs that ask, paste, close gadget, memory. All right on the three
  CPUs. The close case counts only if the Shell has ended (it writes the history file then).
- `tests/shell/edhost.c`: the editor on the PC with a pretend console, 6 million random keys: after each the screen shows the line, the cursor is where it belongs.
- `tests/boottest.py`: A4000 (68030) and A1200 (68EC020) with all our modules; the A2000 (68000, in an "A500Plus") as well.
- `tests/shell/shleak.c`: 43 kinds of lines and, with `extras`, 22 more, ten times each: no memory lost.
- The order in which two processes write to the same window is not compared: it is not fixed in 3.1 either.

## Deliberate differences

| 3.1 | Ours |
|---|---|
| after an error at the prompt: nothing more | a line with `-> ` that says more, see above |
| a drawer's name in quotes is not a `CD` | it is |
| a script with the script bit and a blank in its name: "Can't open" | runs |
| a line is cut at 510 characters after `$` and back-ticks, a much longer one runs into the next | up to 1022; longer: "argument line invalid or too long", not run |
| command names to 102 characters | to 254 |
| `Get` shows 254 characters | all |
| ``*` `` leaves two zero bytes behind the arguments | none |
| back-ticks in the middle of a word after `Run` come out garbled | right |
| stray characters after an alias with `[]` and a redirection, or one that ends with `+` | none |
| with `Set echo on` the start of a line that goes on with `+` is shown before the rest is typed | the whole line, once |
| the output of a quick command can come before `Run`'s "[CLI 3]" | "[CLI 3]" is first |

## What dos.library expects (found by tests)

- **At boot** the CLI segment is started without a packet and without `pr_CLI`. The Shell makes the structure (`AllocDosObject(DOS_CLI)`), then calls
  `CliInit(NULL)`. Only after that the resident list is there for the built-in commands. The segment is called the BCPL way: a0, a1 and a6 must come
  back unchanged, or the machine stops when the first Shell ends.
- **Use counts** in the resident list start at 1. `FindSegment()` does not find an entry with 0. `Resident` shows the count less one.
- **`Run` with a command on a volume that is not there** goes on at once, the requester stands for itself, as in 3.1. Ours waited until it was answered; AGS stopped in its startup there.
- **A handle after `SetVBuf()`** crashes 3.1's `Close()`, with any size. So `Run` hangs a buffer of its own into a `NIL:` handle. `Close()` does not free
  that one; our Shell does, it knows it by a mark at its start. If somebody has put in another user Shell, those bytes are lost with every `Run`.
- **`ReadItem()`** wants a line end in its buffer, or it counts the last character wrong.
- **`NewShell`'s packet** has a lock of the current directory. The new Shell keeps it; when it could not start, the sender must free it.
