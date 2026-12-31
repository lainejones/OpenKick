# timer.device

`src/timer/`, 40.101, 4.0 KB (3.1's 39.4: 3.8). For every 68k and every chip set, one module; in the ROM, started at priority 50 like 3.1's.

Sources: the NDK's `devices/timer.h` and `resources/cia.h`, the autodocs of timer.device and cia.resource, the hardware manual's chapter on the 8520, and what 3.1's
device answers in the tests below. Not its code.

## How it works

Timer B of CIA-A runs all the time and is the clock, 65536 E clock ticks (92 ms) from one interrupt to the next. System time and `ReadEClock` are both counted from it. If a
request is due sooner, the timer is started anew with a shorter count that ends just then; the time goes on over that, because the ticks a new start takes are known.
They are measured when the device starts, with timer A beside it, which nobody has yet then.

The real chip loads its counter a tick or two after it was told to, and takes what is in the latch by then. The first version wrote the next value there at once: right in
Copperline, but the A4000 was not up after two minutes (short waits then take up to 92 ms; that this was all is concluded, not measured). So: three idle accesses after the strobe. The last look at the
counter and the strobe follow each other in two instructions; if they had to be fetched from the ROM between them, a tick was lost (68060, nearly every wait of a program that sleeps:
up to 0.2 % of the time). So the pair runs three times, the strobe
only the third time: the first fills the cache, the second shows the pace, how many ticks these accesses take now, for the caches may have been switched since the start. The measurement
itself was a tick wrong on a 68EC020 (two copies of a two-line function, one read slower than the other). **No emulator shows the first two.**

`UNIT_MICROHZ`, `UNIT_ECLOCK` and `UNIT_WAITECLOCK` share one list by E clock. `UNIT_VBLANK` and `UNIT_WAITUNTIL` are answered at a vertical blank. The time comes from
battclock.resource at the first `OpenDevice` that finds one.

## As 3.1's, where the documents are silent

- `TR_ADDREQUEST` clears `IOF_QUICK` and always replies by message, also for a time of 0; `tr_time` comes back 0 0
- an unknown command: `IOERR_NOCMD`; unit 5 and up: `IOERR_OPENFAIL`
- microseconds above a million are taken as they are, in requests and in `TR_SETSYSTIME`
- `AddTime`, `SubTime` with untidy values: the same results, 400 random ones
- `GetSysTime` never gives the same time twice
- `BeginIO` with a request that is still waiting in the device (`NT_MESSAGE`, and found in the list; a new one may be marked like that too): it comes back at once with `IOERR_ABORTED` and time 0 0, whatever the
  command is, and is not queued anew. With `IOF_QUICK` there is no message. Since 40.101, see below

## Different, on purpose

| | 3.1 | ours |
|---|---|---|
| interrupts off for 60 ms | system time and E clock are 11 ms apart afterwards | both right (up to 92 ms) |
| `UNIT_WAITUNTIL`, many requests | order of the replies not that of their times | in order |
| a finished request, not yet fetched from its port, is sent again | its owner's `GetMsg` then fetches other programs' requests | taken out of the port first, then queued |
| a waiting request is sent again to another unit | the others in the list are lost, or it hangs | aborted, as with the same unit |
| `GetSysTime` | 23 us (68030 in Copperline), 133 us (68000) | 55 us, 268 us: twice as slow |

A request that is due within 40 ticks (56 us) of now comes up to that much late, and one that is due in the last 100 ticks before the 92 ms are over up to 140 us late. Usual lateness
is that of 3.1's: 0.3 to 0.5 ms with a 68030 in Copperline, 0.1 to 0.8 ms on the A4000.

## Requests that are sent again too early

Not allowed, but pfs3aio 19.2 does it. When it is inhibited it forgets that its request (`UNIT_VBLANK`, up to 0.7 s) is under way; the next packet after the release sends it again. Two things can happen:

1. **The request still waits here.** 40.100 linked it in a second time, which took its old neighbours out of the list. They were other programs' requests, and never came back: a volume or a `Delay()` waited forever.
   3.1's aborts the request instead, and so does 40.101.
2. **It has just finished and is still in pfs3aio's port.** Queued like that, the port's list and the device's become one, and pfs3aio's next `GetMsg` takes a stranger's request out of the device. Seen in the memory of a
   machine that hung: the requests of input.device, another volume and a `Delay()` were in the port of `V1`. **3.1's device has this fault too**, so here 40.101 is better than the original, not the same.

Three PFS3 volumes, written to, inhibited, released at once and written to again (`tests/inhtest.py`, Copperline, A4000 with a 68030, pfs3aio 19.2):

| | |
|---|---|
| 3.1's ROM | no hang, but in 7 of 32 machines (300 rounds each) what was written last was not on the disk 4 s later |
| OpenKick with 40.100 | hangs within the first 25 rounds (2 of 2) |
| with only the first repair | 4 of 10 machines hung, after 125 to 350 rounds |
| OpenKick with 40.101 | 32 machines, 300 rounds each: no hang, everything on the disk |

Still as with 3.1's: a waiting request whose `ln_Type` somebody has changed, sent again, brings the list into disorder.

## How long interrupts are off (40.102)

A serial port at 115200 baud wants each byte fetched within 87 us. Up to 40.101 the timer did all its work in one piece with interrupts off: found on a real CD32, where larger
packets over SLIP were lost. Now one request at a time, a real gap after each (Paula needs a moment to signal what waits), and system time is worked out outside.
`tests/irqlat.c` measures it (CIA-B's timer; `t` = four requests of 1 to 4 ms all the time). Most, in us, with the 29 to 31 (CD32: 22) that the measurement itself takes:

| | 3.1's timer | 40.101 | 40.102 |
|---|---|---|---|
| Copperline, A1200 image, 68030, `t` | 64 | 324 | 128 |
| the same, share later by 87 us | 0 | 23 % | 1 % |
| real CD32, 68030, `SoftKick`, image in chip RAM (the measurement: 42 to 49) | 165 | not measured | 263 to 272 |
| the same with `OkMMU ON`, image in fast RAM | not measured | not measured | 98 to 100 |

- CIA-A's counter of the mains clock (`$BFE801` to `$BFEA01`) stands still after a reset until somebody writes its lowest byte. timer.device does, before the drivers of boards start, as 3.1: the M-Tec
  AT 500's driver waits for it, and the test for 50 or 60 Hz mains needs it.

## Tests

- `tests/timagain.c`, `python tests/timagain.py 3.1.rom OURS.rom` (10 s): a request sent again while three of another task wait, 48 cases with units 0, 1, 2: the same as 3.1's with a 68030, 68EC020 and 68000. `APART=1 LIMIT=30 ... look`: each unit, 13 odd ways to
  send again, each in a machine of its own; 3.1's hangs in some. `tests/inhtest.py ROM`: PFS3, see above (a minute; needs pfs3aio, which is not in this repository).

- `tests/timcmp.c`, `python tests/timtest.py 3.1.rom OURS.rom [SEED] [odd]` (Copperline, 15 s): arithmetic, every unit and command, lateness, 100s of requests at once, aborts, setting the clock,
  interrupts off. 68030: of 569 lines only the two in the table above differ. `MODEL=A500Plus CPU=68000` and `MODEL=A1200 CPU=68EC020`: the same but for lateness, there about as 3.1's.
  `NTSC=1`: E clock 715909, 60 pictures, 60 Hz mains as with 3.1's, the same two lines differ.
- With the clock's low 32 bits running over in the middle of the test (`-DNOW=`): nothing differs. Without that it takes 100 minutes.
- `tests/timdrift.c`: does the clock lose ticks? Compares `ReadEClock` with a timer of CIA-B that counts the same ticks, while requests follow each other. On the A4000 for 8 s each: idle, 6,700
  requests of 1 ms, 16,500 of 0.3 ms: not one tick. In Copperline neither, 68000, 68EC020 and 68030, caches on and off. `timcmp 1 drift` (against the pictures, busy waiting) is too coarse and did not find the lost tick; `tests/audreal.c` did.
- `odd` with 3.1's own device: emulator only.

**PFS3 with Inhibit on a real A4000:** three PFS3 partitions of 100 MB on a CF card (scsi.device, pfs3aio 19.2), `inhloop 300 SEED` over all three.

| | |
|---|---|
| 40.101, seeds 1 to 4 | 300 rounds each, 0 failed, never waited for a volume; the files written last are on the card |
| 40.100, seed 1, one run | the whole machine silent within 13 s, round 2 of 300 on the card; power cycle |

The partitions were freshly formatted for the 40.100 run and used as it left them for 40.101. The card was looked at minutes after the last write, so how soon the last files reach it was not measured.

A real A2000 (68030, NTSC) and A4000 (68060): `timagain`, all 48 cases as in the emulator.

**40.102:** `timtest` with 68030, 68EC020 and 68000, `timagain`: the same as with 40.101. `timdrift` with requests of 1 ms and 0.3 ms, 8 s each, 68030, 68040, 68EC020, 68000: no tick lost.

Not tested: a real 68000, days without a restart, programs that take CIA-A's timer B away.

## After a game: the chip loses its interrupt mask

WHDLoad gives CIA-A its interrupts back in two writes that follow each other directly: what cia.resource says is on, then what is off. **A real 8520 may forget the first of two such writes**, no emulator does
(`tests/icrmask.c`, timer B of CIA-B): a 68060 in an A4000 lost it in 1500 of 1500 tries or in none, depending on what had been done just before, an accelerated A2000 (68030) nearly always, an A1200 (68030)
never. The CD32 gives no usable answer, there even a single write fails this test.

Until 40.102 the clock then stood still for good: timer B ran, its interrupt was off. The game had ended, but WHDLoad, the disks and the network waited for ever (a game with music from the CIA timer, on the A4000, every time).
3.1 gets over it. 40.103 does, too:

- 12 vertical blanks without an interrupt of the clock (one comes every 92 ms): what cia.resource says is on is switched on in the chip again. `timalive kill` tries it, in an emulator, too; 40.102 fails there.
- cia.resource says the same as with 3.1: the alarm is held by timer.device, timer A's interrupt is on although anybody can have the timer. It was free before, which was meant well; but WHDLoad writes other
  numbers then (8a, 15 for 8f, 10).

Real A4000 (68060): that game three times in a row, nine other WHDLoad games once each: all start and come back.
