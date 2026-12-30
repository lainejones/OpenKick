# SoftKick: a Kickstart image from disk

For Amigas without a flash ROM. `SoftKick FILE` puts a 512 KB image into chip RAM and restarts; the MMU shows it at $F80000.

    SoftKick FILE         start it (CHECK: only look whether it would work)
    SoftKick STATUS       rc 0: this Kickstart was started from disk, 5: it is the machine's own
    SoftKick OFF          restart with the machine's own Kickstart
    SoftKick FILE LOWMEM  on a machine with 1 MB of chip RAM (1MB is the same switch)
    SoftKick FILE FASTMEM with a TF536: the image goes to its memory, chip RAM stays free (experimental)

A software reset stays in the image. The left mouse button held during a reset, Ctrl-Amiga-Amiga, `SoftKick OFF` and a power cycle
give the machine's own Kickstart.

**Needs:** a 68030, 68040 or 68060 with an MMU (EC types are found out and refused; no 68851), 2 MB of chip RAM (1 MB with `LOWMEM`), 700 KB of fast RAM while
loading. **Costs:** 528 KB of chip RAM with a 68030, 592 KB or more with a 68040/68060 (672 KB with 256 MB on the
accelerator). Each model needs its own image: A4000 40.68, A1200 40.68, A2000 40.63, CD32 40.60 (its extended ROM stays the machine's own).

**MMU libraries:** ours only (`okmmu.library` 1.4). Commodore's 68040.library, 68060.library and mmu.library put their own tables in place
of SoftKick's, and the image would be gone at once. `OkMMU ON` also moves the image to fast RAM: reading 2 MB of it takes 3 ticks
instead of 92 on the A4000. So a SoftKick machine should have it in its boot list.

**Two systems on one disk:** `disk/DualBoot` goes on top of `S:Startup-Sequence` and starts Workbench 3.1 from `DH0:OS3.1` when OpenKick was started from disk. It asks `SoftKick STATUS`, not exec's
version: a machine with 3.1 in its ROM may load 3.2 from that same file. Without a floppy drive (CD32) guard `AddBuffers DF0:` in 3.1's Startup-Sequence with `Assign >NIL: EXISTS DF0:` / `If NOT WARN`,
or the start waits for ever. No MMU libraries in `OS3.1/Libs`.

**Put `OkMMU ON` early in the start file.** Until then every instruction from the ROM comes out of slow chip RAM. On the CD32 the network over the serial port (SLIP, 115200 baud) lost packets
that way with OpenKick; with `OkMMU ON` 11 uploads of 11 arrived. A second `SoftKick` while one runs is refused: `SoftKick OFF` first.

## 1 MB of chip RAM: `LOWMEM`

The image then lies at $80000 instead of $180000, everything else right below it as always. **496 KB of chip RAM are left with a 68030**, 432 KB or less with a
68040/68060. `OkMMU ON` does not give any back: the copy in chip RAM is the one that is there after a reset (with a TF536 see `FASTMEM` below). Fast RAM cannot stand in for it either:
screens, sound and floppy buffers need chip RAM. That is why it has to be asked for: without the switch SoftKick refuses. With 2 MB the switch changes nothing.
512 KB are not enough, and 512 KB at $C00000 are not chip RAM. On a 68030 `SoftKick LOG`'s log is at $7E800 instead of $17E800 (`tests/execmark.py` and
expansion.library's `-DMARKS` only know the second).

Checked, emulators only: Copperline 1.5.0 as an A2000 with 1 MB, 68030 and 68040, own ROM 40.63 (68030 also 46.143 and 47.115): start, mmutest without a fault,
`OkMMU ON`, all free chip RAM written and the image still right, KickTag kept over a software reset, OFF; a damaged image ends in the own ROM. Amiberry 8.6.0, 68030 with
64 MB of Zorro III RAM: the same run. Real A2000 with 1 MB (68030, TF536, 64 MB): OpenKick starts and runs.
`python tests/softtest.py ROM 030-1mb 040-1mb 060-1mb 030-1mbno 030-1mboff 030-low` repeats the emulator part.

## TF536: the image in fast RAM, `FASTMEM`

**Experimental: tried on one real machine,** an A2000 with 1 MB and a TF536 with 64 MB: OpenKick starts, and Workbench has 923 KB of chip RAM free. The image goes to the last 512 KB of the card's memory ($43F80000 with 64 MB) and only 16 KB at the end of chip RAM are kept, for the code that
runs after a reset, its ExecBase and the MMU tables. **1,008 KB of 1 MB are left**, 2,032 KB of 2 MB; `LOWMEM` is not needed with it.

Why it can work there: Zorro memory is normally gone after a RESET until it gets its address again. The TF536 is configured like any Zorro III board, but its published logic (`rtl/autoconfig.v`,
`DECODE`) always answers at $40000000, configured or not, and starts its RAM up again by itself (`rtl/sdram_init.v`, about 0.2 ms) long before the machine's own ROM calls us. A software reset is
far shorter than what the RAM needs to forget. A card with other logic loses the image at the reset: the sum over it is then wrong and the machine's own Kickstart starts, `SoftKick LOG` ends in `x`.

- 68030 and board 5080/5 at $40000000 only; everything else is refused.
- OpenKick images only: expansion.library has to leave that memory out (the mark "OKKP", as for the GVP A530). A plain 3.1 image is refused.
- `OkMMU ON` is not needed for speed, the image is in fast RAM already; it makes another copy.

Checked in emulators (2026-12-30): Amiberry 8.6.0, 68030, 1 and 2 MB, 64 MB of Zorro III RAM. No emulator has a TF536, so in parts: the image in processor card memory at $08000000, which is there after a RESET
(start, mmutest, `OkMMU ON`, all free chip RAM written, KickTag kept over a software reset, OFF, TRY 2, a damaged image); the image in Zorro III memory that is gone after a RESET (ends in the own
ROM); the last 512 KB of the Zorro III memory left out by our expansion.library.

## GVP A530 (68EC030, no MMU)

The board can show 512 KB of its own memory at $F80000. Its BANK register, a word at $68 of the SCSI board (product 11), measured on a real A530 with
8 MB (`tests/gvpbank.c`, `gvpreset.c`):

| BANK | $F80000 shows |
|---|---|
| $00 to $06 | the ROM |
| $08 | $280000 |
| $0A | $580000 |
| $0C | $380000 |
| $0E | $980000 |

- The register cannot be read (always $00FF).
- A RESET changes neither the register nor the memory, but **after it $F80000 shows the machine's own ROM until the board's memory has an address again**
  (`tests/gvpwake.c`, which comes back by itself). Then the image is there at once. A Kickstart that runs from there and gives the memory its address has its code
  exchanged under it; that is how the first tries hung. (`gvpreset.c` could not see it: its copy was the machine's own ROM.)
- So whoever does the RESET gives the memory its address right after it, from the instruction cache, then goes to the image: SoftKick for the first start
  (`_soft_ggo`), code in our expansion.library for the software resets (`src/expansion/entry.S`, "OKWR"; SoftKick puts a jump to it in the place of exec's).
  expansion.library finds these boards, up to the memory, in a table SoftKick fills in, as they do not show up in the configuration area any more.
- The image must not use that memory. SoftKick writes its address behind the mark "OKKP" in our expansion.library, which leaves it out when it adds the
  board's memory (`tests/keeptest.py`). An image without the mark is refused.
- `SoftKick OFF` or a power cycle give the machine's own Kickstart. So does the left mouse button held during a reset: our expansion.library sees it, switches
  the mapping off and resets again (`_k_leave`). It has to run for that; an image that stops before it needs the power cycle. Tried in WinUAE only.
- Before it copies the image SoftKick stops the board's DMA, and it adds up the image again at $F80000 after switching: wrong, and the mapping goes off again.
  `SoftKick LOG` then says `G0` (switched), `G1` (sum right) or `Gx` (wrong).
  After it come three digits, 1 = the image was to be seen: right after the RESET, with the overlay down, with the address given. `G1001` is right on the
  real board (WinUAE: `G1111`, the mapping never goes away there).
- Not known yet: what a keyboard reset does. The machine's own ROM runs after it, so if BANK survives that as well, the machine stops when the memory gets its
  address, and needs a power cycle.
- GVP's own `GvpCpuCtrl FASTROM` (1.15) reserves the memory, copies the ROM and says it is mapped, but on this board it is not: ROM reads take as long as before.
- SoftKick tries the register for a moment before it uses it: other GVP boards have the same product number.

**State:** OpenKick runs on a real A500 with an A530 (8 MB): up with drives, PrismNet and Workbench 3.1 12 to 15 seconds after the restart; software reset, `SoftKick OFF` and STATUS work; 512 KB written to the disk and read back equal.

## How it works

- Chip RAM, because fast RAM from an autoconfig board is not there after a RESET, until some Kickstart has set the board up.
- A RESET turns the MMU's owner (the CPU registers) and the chip RAM overlay back to the start, so the machine's own ROM always runs first.
  It finds an ExecBase that SoftKick made (location 4, checksum right) and calls its ColdCapture before it looks at memory or
  boards. That is our code: MMU on, jump to the start of the image.
- The page below what we keep shows the real ROM instead of RAM. Exec looks for the end of chip RAM by writing: there it ends.
- The image is changed while loading: its restart code jumps to ours (behind the jump: "OKSK", the address of the image, that of the
  tables), on a 68040/68060 exec's own setting of the transparent registers is left out, and the checksum is made right again.
- The restart code keeps the address of the image's own ExecBase, and the image gets it back. Without that KickTags and capture
  vectors were lost, and a TF4060, which puts its modules there and restarts, did so for ever.
- 68030: early termination, everything 1:1. 68040/68060: 8 KB pages for the first 128 MB, transparent $08-$0F, $40-$7F, $C0-$FF, and tables
  for the 32 MB parts between them where the running system has memory or boards (a TF4060's memory goes on to $17FFFFFF).

okmmu.library knows SoftKick by the "OKSK": it calls those tables "off", takes over from them, and gives them back at `OkMMU OFF`.

## Checked

| Where | What |
|---|---|
| A4000, 68060, TF4060 | from 3.2.3: up after about 50 s (the TF4060 restarts once), network and graphics card run, mmutest 76 of 76, cgxtest, cliptest, pentest, fputest without a fault; software reset stays; OFF goes back |
| WinUAE 68030 without FPU, 68040, 68060 | `tests/softuae.py`, fast RAM only on a Zorro III board, for 68040/060 at $10000000 |
| Copperline, 8 CPUs | `tests/softtest.py`: start, mmutest, KickTag kept over a reset; mouse button, Ctrl-Amiga-Amiga, OFF; EC030 and 68020 refused |
| Copperline, A1200 and A500 Plus (40.63) | `tests/softmodels.py`, 68030 and 68040 |
| real A2000, A1200, CD32, 68030 | start in 10 to 20 s, disks, network, files written and read back, mmutest, OFF |

**Not checked:** a real 68040; accelerators that have a reset or a ROM mapping of their own, other than the TF4060.

## Real A2000: two faults, and one that is the machine's

**The one tried hangs now and then in the RESET instruction itself,** with its own Kickstart too. The colour set right before RESET stays, the own ROM never calls us. Tried without effect, and taken out again: blitter finished and 30 ms of rest first, one RESET instead of the ROM's two, RESET out of the
instruction cache with a silent bus around it. Way out: Ctrl-Amiga-Amiga, now and then only the power switch.

The two faults:

- **Exec 40.63 does `clr.b $BFA201`** (not in 40.68): CIA-A's port A becomes an input for a moment, OVL goes high and the ROM covers chip RAM, with
  the image in it. SoftKick takes the instruction out. A card's own ROM at $F00000 (TF536) is skipped as well: it has run already.
- **IDE driver: BSY gone, DRQ not there yet** (`tests/idedrq.c`: 2 of 5,000 reads, then 0 of about 17,000). The driver called the read failed, and the
  next one got the left-over data. Partitions went missing, or DOS came up at a bare `1>`. Fixed in IDESCSI 48.7; its counter saw one
  such case in 1,500 places afterwards, handled.

## When it stops

- Screen colours: red supervisor mode, green MMU and caches off, blue image in place, cyan own ROM called us, orange before a RESET, magenta MMU on, jumping into the
  image, nearly black exec running.
- `SoftKick LOG` shows the marks (`A` first start, `B` first software reset ..., `2` own ROM called us, `3` image right and started, `x` image damaged: own ROM instead) and what a tracing image wrote to chip RAM. It survives a power cycle of some seconds.
- `SoftKick TRY 1` (handover only) and `TRY 2` (with MMU and a checksum of the image) go back to the own ROM.
- Tracing image: `scsi.device` built with `-DIDESCSI_TRACE -DIDESCSI_TRACE_IO`, `boot.mod` with `-DBOOT_TRACE`, plus `out/logput.mod`.

## Faults of Copperline 1.1.0 seen on the way

- Without an FPU it looks for FPU instructions at the physical address, past the MMU: a line-F trap where the *own* ROM has $F2xx or $F3xx.
- Its 68060 does not use ITT0 and ITT1 for code: a program in Zorro III memory runs into the page tables' idea of that address.
- It forgets a held mouse button at a RESET.
