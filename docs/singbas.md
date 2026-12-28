# mathieeesingbas.library 40.100

Our single precision basics, `src/singbas` in the ROM. 1.7 KB instead of 3.8. Needed because the original in
the A4000's 3.1 ROM crashes in `IEEESPMul` and `IEEESPDiv` on every machine without a 68881/68882 (`mmu.md`).

- With an FPU (AttnFlags at the boot: 68881, 68882, 68040) add, sub, mul, div and fix use it; the rest is integer code.
- Without: integer code, IEEE rounding, no instruction a 68060 lacks. A 68060 uses this one: its FPU is off at the boot.
- Tests: `tests/singhost.c` on the PC (40 million rounds against the PC's FPU, 0 wrong); `python tests/singtest.py ROM` compares
  7,606 calls with the original (68030 with FPU) on a 68030 with and without FPU, a 68040 and a 68060.

Deliberate differences:

- mul and div with a denormal result: the original is off by one bit in some, ours is right.
- `IEEESPFix` rounds to the nearest with an FPU and cuts off without one. The original does exactly that, so ours does.
  Without an FPU, infinity and numbers too large give the largest LONG; the original gives 0.
- Without an FPU the original's `IEEESPCeil(0)` is 1 and its `IEEESPFlt` is off by one bit in places: ours are right.
- The V flag of the condition codes is always clear; N and Z are those of the result.

## The 68000 version

`out/singbas.000`, 2,024 bytes, in the a500 image. The same source; 32 bit division in two steps of `DIVU.W`, multiplication from four `MULU.W`. `tests/singhost.c` with `-DSMALL_DIV`: 20 million rounds
against the PC's FPU, none wrong. `singtest.py OURS ORIGINAL OURS_68000`: 7,606 answers on an emulated 68000 the same as from a 68881, but for the denormals and `fix` named above. 3.1's 68000 version differs in 266 of
them; it says 1 for `ceil(0)` and -1 for `floor(-0)`. No real 68000 yet.
