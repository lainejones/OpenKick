# audio.device

`src/audio/`, 40.100, 3.7 KB (3.1's: 4.4 KB). For every 68k and every chip set, one module. Like 3.1's it is started by the first `OpenDevice`, not at reset.

Sources: the NDK's `devices/audio.h`, the autodocs of audio.device, the hardware manual's chapter on Paula, and what 3.1's device (37.10) answers in the tests below. Not its code.

## How it works

Every channel has a queue of `CMD_WRITE`s. Paula reads address and length of a wave when a cycle begins, and gives an interrupt then. At the start of a write's
last cycle the interrupt puts the address of the next one in, so there is no gap between two writes. After an abort she has to come to rest before the next wave,
or she goes on with the old one: the device counts picture lines for that, only if a new write comes at once, and never more than 40 (2.5 ms).

State is changed with `Disable()`, as commands may come from interrupt code.

## Where the documents are silent, or say something else than 3.1 does

As in 3.1:

- a `CMD_WRITE` that plays and is aborted comes back with error 0, one that waits with `IOERR_ABORTED`
- `ADCMD_FREE` gives back `io_Unit` 0
- `ADCMD_ALLOCATE` with no combinations succeeds and leaves `io_Unit` as it is; a request for no channel at all is no error
- channels of the same key count as taken as well: a new allocation needs a higher precedence than they have
- waiting allocations are served by precedence. One with `ADIOF_NOWAIT` waits if the channels are locked, until the next time somebody frees channels or changes a precedence
- `ADCMD_LOCK` with one wrong channel locks none
- the "started" message is sent when Paula has begun, from the interrupt
- when a write ends by itself it comes back before the `ADCMD_WAITCYCLE`s; when it is aborted, after them

Better than 3.1's, on purpose. In each of these 3.1's loses requests, hangs or crashes:

| | 3.1 | ours |
|---|---|---|
| command 0 or one it does not know | crash | `IOERR_NOCMD` |
| `CMD_RESET` with several channels, one of them somebody else's | hangs for good | as documented |
| `CMD_RESET` with a wrong key, without `IOF_QUICK` | never replied | error |
| `AbortIO` of a waiting `ADCMD_ALLOCATE` | request lost | `IOERR_ABORTED` |
| `CMD_START` on a channel that was not stopped, `ADCMD_FINISH` on a silent one | later requests get lost, a cycle is missing | nothing happens |
| `CMD_FLUSH` with several writes waiting | the first one plays on | all come back |
| `ADCMD_FREE` while something plays | plays on until the next allocation | silent at once |
| `ADCMD_FINISH` with `ADIOF_SYNCCYCLE` in the last cycle | aborts the write after it | ends the present one |
| `CMD_WRITE` without `ADIOF_PERVOL` after a stop | junk period (the document warns of it) | the period from before |
| the 60 bytes after a request | written to now and then | left alone |

## Tests

- `tests/audcmp.c`, `tests/audtest.py FROM TO LANES`: random work by two owners, every command, in Copperline with 3.1's device and with ours; mixed, mostly playing, mostly
  allocating. What 3.1's cannot do is left out. 160 cases: 155 the same, 5 differ (the table above, one at the edge of a wait, one in the order of two replies), nothing lost.
  3.1's got stuck once in about 1000 cases even so. Ours on the A4000, 40 cases: as in Copperline but for two moments at the edge of a wait.
  `LIVE=evil ... only ours`: with everything that 3.1's cannot do. 60 cases, all requests came back.
- `tests/audreal.c`: against the clock, for real machines too: chains of writes with two buffers, a new write at once after an abort at periods from 124 to 8000.
  Within 4 ms in Copperline (3.1's: 2 ms) and on the A4000. The A4000 stops for 40 to 70 ms now and then, without any sound as well: such values are not the device's.
- Never run `audcmp orig` on a real machine: 3.1's device brought the A4000 down.

Not tested: by ear, with programs, on a 68000, `ADKCON` modulation, programs that use the hardware themselves on channels they locked.
