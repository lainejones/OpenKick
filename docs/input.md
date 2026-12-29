# keyboard.device, gameport.device, input.device

In 3.1 these three are one module of 6,140 bytes (`input_40.1`), and ours too: `out/input.raw`, 6,016 bytes, `okrom.py build ... --swap input_40.1=out/input.raw`.
For tests each can be built alone with version 41, which goes before 3.1's 40: `make out/keyboard41.raw`, `okrom.py build ... --add keyboard=out/keyboard41.raw`.

Sources: the NDK's headers, the autodocs, the hardware manual's appendix on the keyboard, and what 3.1's devices answer in the tests below. Not their code.

## keyboard.device

`src/input/kbentry.S`, `keyboard.c`, 40.100, 1.7 KB. For every 68k.

The keyboard sends its bytes through CIA-A's shift register; each is answered by holding the data line down for at least 85 microseconds, counted by 64 looks at the CIA, one tick of
1.4 microseconds each at least, on any CPU.

As in 3.1, where the documents are silent or say something else:

- the qualifiers in an event are all eight qualifier keys and the numeric pad, not only shift
- the matrix has 15 bytes; a longer buffer gets 15, a shorter one what fits, without an error
- the keyboard's own messages (78, F9 to FE) are passed on as events and do not touch the matrix
- a full queue ends with code 7D, keys after it are lost
- reset handlers are called highest priority first

Different, on purpose:

| | 3.1 | ours |
|---|---|---|
| several programs read | one queue for all: beside input.device a program gets every other key, and the system misses those | every opener gets every key |
| keys that wait | 30 | 127 for each opener (420 bytes each) |
| a read of several events at once | hung in our test | works, linked by `ie_NextEvent` |
| `CMD_FLUSH` | hangs | gives back the opener's reads |
| `io_Unit` changed by the program | does not matter | does not matter: the opener is found by the request. WHDLoad closes the device with unit -1 (`tests/devclose.c`) |
| a read shorter than one event | waits | `IOERR_BADLENGTH` |
| `CMD_RESET`, `CMD_STOP` | `io_Error` is junk | 0 |
| `ie_TimeStamp` | left as it was | 0, as documented |

### Tests

`tests/kbdcmp.c`, `python tests/kbdtest.py 3.1.rom OURS.rom` (Copperline, a minute): every command, about 200 key events with every qualifier, overlapping, odd codes, the matrix with
keys held. 68030, 68EC020 (A1200) and 68000: the same but for internal bits in `io_Flags` and the moment one matrix was looked at. `ARG=ours` with ours only: also what 3.1's does not
survive. Ctrl-Amiga-Amiga with three handlers: called in the same order; the emulator resets by itself half a second later, so waiting for `KBD_RESETHANDLERDONE` is not tested.

On the A4000 (68060) a ROM with it starts and runs.

Typing on its real keyboard works (tried by hand).

Not tested: a self test that fails, the handlers' ten seconds.

## gameport.device

`src/input/gpentry.S`, `gameport.c`, 40.100, 2 KB. For every 68k. `make out/gameport41.raw` for tests.

Both ports are looked at once a picture, by a server in the vertical blank. What 3.1's does beyond the documents, found by the tests, and ours too:

- One event a picture. If two buttons change at once, the order is left, right, middle, one picture each; the qualifiers show the buttons as reported so far. A change the trigger does not
  ask for is taken over without an event and does not hold up the next button.
- A trigger distance of 0 is off, as a timeout of 0 is. A distance is reached at "at least".
- The way adds up until the next event, whatever causes it; it can be more than 127.
- The absolute joystick is compared with what was reported last; its events have no `IEQUALIFIER_RELATIVEMOUSE`. The relative one adds a step in every picture.
- `ie_TimeStamp.tv_secs` is the number of pictures since the last event. After `GPD_SETCTYPE` the first picture is number 0; `GPD_SETTRIGGER` and `CMD_CLEAR` do not start it anew.
- With a controller set the port's four bits of potgo.resource are taken and set high, for the right and the middle button; without one they are given back.
- `GPD_SETCTYPE` with an unknown type: no error, nothing changes.

Different, on purpose:

| | 3.1 | ours |
|---|---|---|
| events that wait | 7, then they are lost | 15; after that the way goes on adding up and a button's change comes when there is room |
| `CMD_RESET`, `CMD_FLUSH` | `CMD_RESET` hung in our test | give back the reads that wait |
| `CMD_CLEAR`, `CMD_STOP`, `CMD_START` | `io_Error` is junk | 0 |

### Tests

`tests/gpcmp.c`, `python tests/gptest.py 3.1.rom OURS.rom` (Copperline, a minute): mouse and joystick in port 2, moved on a schedule, 24 triggers. The program also writes down what the hardware
showed in each picture; a model of the rules above works out from that what has to be reported, so every ROM is judged by itself and not by a run that got its input a picture later. All parts
exactly right with 3.1's and ours on 68030, 68EC020 (A1200) and 68000, but for one part of 3.1's on the 68000 that begins a picture off.

On the A4000 (68060): starts in 28 s as without it, one scan line (64 us) or less per picture, no lost ticks. The real mouse works (tried by hand).

**Not at the end of the ROM.** The first test ROM had this module last, its server's last instructions 60 to 90 bytes before `$1000000`. The 68060 fetches ahead, past the end of the ROM,
where nobody answers: each call took 0.3 s instead of 0.06 ms, five pictures a second, and the start took minutes or never ended. It stops when the MMU is on. Found by timing every
interrupt server with CIA B's line counter; the same module 660 bytes further down is normal. That the fetching ahead is the reason is concluded from this, not measured.
`tools/okrom.py build` prints a note if one of our modules ends within 256 bytes of the end.

Not tested: controllers in the real ports, a CD32 pad.

## input.device

`src/input/inentry.S`, `input.c`, 40.100, 2.4 KB. For every 68k.

A task (priority 20, stack 4 KB) reads the keyboard and the mouse, makes the key repeat and the timer event, stamps every event with the time and passes it to the handlers. What the documents
do not say, found by the tests, and ours too:

- Handlers of the same priority are called in the order they were added. Events are passed one at a time; what a handler gives back goes to the next one, 0 ends it.
- The timer event comes every 0.12 s with 50 pictures a second: 0.1 s on the vertical blank unit. So does the repeat: a period of 0.05 s is 0.06 s.
- Events carry the keyboard's qualifiers and the mouse's (buttons, `IEQUALIFIER_RELATIVEMOUSE`) together, key events too; a repeated key has the qualifiers of now, not those it was pressed with.
- `ie_Prev1DownCode` and so on are filled for keys that go down and for repeats (there the first is the key itself), 0 for keys that go up. Qualifier keys, 68 to 6A and 72 to 7F do not repeat
  and do not count as a previous key.
- A second key ends the repeat of the first, a qualifier key does not; letting go of another key does not either.
- `IND_WRITEEVENT` passes the program's own event, sets its time and `ie_NextEvent` to 0, so of a chain only the first is passed. It changes neither `PeekQualifier()` nor a repeat, and does not repeat.
  `io_Length` does not matter.
- `PeekQualifier()`: the eight qualifier keys and the three buttons, nothing else.
- `IND_SETTHRESH` and `IND_SETPERIOD` are answered at once, with `IOF_QUICK` left set. Intuition relies on it: its request has the reply port of another task, and the start stands still if
  they go through the task. All the others go through the task, `IOF_QUICK` or not.
- `IND_SETMPORT` takes the controller off the old port (type 0) and opens the new one; with a port that does not exist there is no mouse then, and no error.
- `CMD_STOP`, `CMD_START`, `CMD_FLUSH`, `CMD_CLEAR` do nothing.

Different, on purpose:

| | 3.1 | ours |
|---|---|---|
| `CMD_RESET` | never answers | does nothing |
| back to a port with `IND_SETMPORT` | first come the last clicks and moves from the time it was not used, seconds old | only what happens from then on |

### Tests

`tests/incmp.c`, `python tests/intest.py 3.1.rom OURS.rom` (Copperline, 80 s): every command, handlers that eat, add and change events, keys, mouse in both ports and a joystick on a schedule.
68030, 68EC020 (A1200) and 68000: the same but for the table above and one repeat more or less at the edge of a part. The open count at the end is 4 with 3.1 and 2 with ours: other modules of 3.1 open the device twice more. The keyboard's and gameport's tests give the same with the whole module.

On an A4000 (68060) the interrupt servers take no longer than a scan line or two, no lost ticks. Mouse and keys work, tried by hand.

Not tested: `IND_SETMPORT` and the like on a real machine; Ctrl-Amiga-Amiga with a program's reset handler on a real machine.
