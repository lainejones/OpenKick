# mathieeedoubbas.library 40.100

The basics of IEEE double precision: plus, minus, times, divided by, compare, floor, ceil, conversions. `src/doubbas/dbl.S`, assembly, 3.6 KB. A library on disk: it belongs to OpenBench, `LIBS:`.
Written from the autodocs and from 3.1's answers, not from its code.

One file for every machine, decided when it is loaded:

- **68000, 68010, and a 68060 without FPU:** 16 bit multiplications.
- **68020, 68030, 68040 without FPU:** times and divided by with the long multiplications of these CPUs. (`tools/check060.py` complains about them; a 68060 never gets there.)
- **68881, 68882, 68040, 68060 with FPU:** the FPU for plus, minus, times, divided by and `IEEEDPFlt`. The rest is integer code, which is as quick and needs no instruction a 68040 lacks.

## Rounding: different on purpose

3.1 cuts off what does not fit in 53 bits. It even sets the FPU to do so (FPCR `$90`) for every task that opens the library, and leaves it like that; 3.2.3 does the same (`$10`).
Ours rounds to the nearest, as IEEE arithmetic does everywhere else: FPCR `$80`, double precision, to the nearest. So results are the same as on any other computer, with and without FPU.
A program that needs the FPU to cut off after opening the library would notice; none is known.

3.1 without an FPU does not cut off exactly either: about 23% of its products were a unit too low and 8% of its sums and differences a unit too high.

3.1's own mathieeedoubtrans.library runs on ours and becomes better without an FPU: `IEEEDPPow` up to 2 units off instead of 124, `IEEEDPAsin` 3 instead of 15 million.

## Speed

Clocks of a 68000 at 7 MHz, 3.1 / ours (emulator, `dblcmp LIB speed`), pi with 1.333:

| | Fix | Flt | Cmp | Add | Sub | Mul | Div | Floor | Ceil |
|---|---|---|---|---|---|---|---|---|---|
| 68000 | 212 / 186 | 455 / 247 | 69 / 61 | 524 / 698 | 698 / 768 | 1361 / 1570 | 2404 / 2543 | 316 / 221 | 1045 / 247 |
| 68030, no FPU | 27 / 20 | 72 / 33 | 10 / 8 | 89 / 98 | 128 / 107 | 219 / 150 | 367 / 185 | 46 / 33 | 176 / 35 |
| 68030, 68882 | 10 / 20 | 13 / 14 | 10 / 8 | 26 / 29 | 28 / 31 | 27 / 29 | 26 / 29 | 20 / 31 | 37 / 35 |

Rounding, and the lower products 3.1 leaves out, cost 6 to 33% on a plain 68000. On a real 68882 (A1200) plus, minus, times and divided by take 36 to 43 clocks, 3.1's 32 to 41. On the A4000's 68060 ours and 3.2.3's take the same, Ceil 4 instead of 14.

## As in 3.1

- `IEEEDPFix` cuts off, too large gives the largest number. `IEEEDPNeg` of 0 is -0. `IEEEDPCeil` of -0.5 is 0, not -0.
- What is not a number is compared like a very large one.
- `IEEEDPCmp` and `IEEEDPTst` set the condition codes; d2 to d7 and a2 to a6 stay.
- The library stays usable for other tasks through the same base; only the FPCR belongs to the task that opened it.

## Repaired

- 3.1 compares two negative numbers wrongly if only their lower halves differ.
- `IEEEDPFloor` of -0 was -1, `IEEEDPCeil` of 0 was 1 without an FPU.
- Too large: infinity instead of the largest number (that is what rounding to the nearest means).
- N and Z always belong to the upper half of the result; 3.1 leaves anything there after most calls.

Not there: `MathIEEE.resource`, an FPU as a card addressed like a device.

## Tests

`python tests/dbltest.py [SEED]`, a minute: the library file on a 68000, 68030, 68040 and 68030 with 68882 in the emulator against the PC's arithmetic, to the last bit.
Some 500,000 answers of the integer code, none wrong; real A4000 (68060 with FPU) 115,363, none wrong. A 68882 is one unit off in some results below 2^-1022, where it rounds twice.
Real A1200 (68030, 68882): library 21,763, integer code for a 68020 and for a 68000 18,163 each; real A500 and A2000 (68030 without FPU) 21,763 each: none wrong. Not tried: a real 68000, everyday programs.
