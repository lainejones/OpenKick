# mathieeedoubtrans.library

Roots, angles, powers and logarithms in IEEE double precision: 17 calls. `src/doubtrans/`, assembly, 29 KB, because it holds four versions. A library on disk: it belongs to OpenBench, `LIBS:`.

## Which version

Chosen when the library is loaded, from AttnFlags:

- **68000, 68010, a 68060 without FPU:** `dtr.S`, integers only.
- **68020, 68030, 68040 without FPU:** the same source assembled with `CPU=20`, with the long multiplications and divisions of these CPUs. (`tools/check060.py` complains about them; a 68060 never gets there.)
- **68881, 68882:** `fpu.S`, the chip's own functions.
- **68040, 68060 with FPU:** `fpu.S`, series of ours with plus, times, divided by and root. These FPUs have no sine or logarithm; 3.1 leaves that to the emulation in `68040.library` or `68060.library`.

Opening sets the FPCR of the task to `$80`, as mathieeedoubbas does (`doubbas.md`). The FPU versions calculate with 64 bits and round once at the end.

## How

- Integers: mantissas of 64 bits, the partial products too small to matter left out. All series are fixed point, made by `tools/dtrcoef.py`.
- Angles: x - n pi/2 with 144 bits for pi/2; from 65536 on the product with the right window of 1280 bits of 2/pi. So the sine of 10^300 is right too.
- e ^ x: ln 2 taken off, two tables of 32 numbers, a series of degree 4. Logarithm: two tables (64 and 129 numbers), a series.
- x ^ y: the logarithm with 96 bits, times y. Whole powers up to 16 are multiplied out.
- Arc functions: one angle routine for a sine and a cosine, a table of atan(i/32), one division.
- Root: exact, the square decides next to the middle between two numbers.
- 68881, 68882: from 0.78 on the quarter turns are taken off by us. The chip has too few digits of pi: on a real A1200 the sine of the double next to pi had 15 right bits. An emulator does not show this.

## Speed

Clocks of a 68000 at 7 MHz with the call (`dtrcmp LIB speed`), 3.1 / ours, for 0.615 (Pow: 1.333 ^ 2.718):

| | Sin | Tan | Atan | Asin | Exp | Log | Pow | Sqrt | Tieee | Fieee |
|---|---|---|---|---|---|---|---|---|---|---|
| 68000 (emulator) | 28714 / 8209 | 28714 / 15414 | 30931 / 9318 | 42014 / 13197 | 28714 / 8209 | 28714 / 7101 | 61965 / 19847 | 4330 / 3083 | 191 / 347 | 156 / 243 |
| real A500, 68030 without FPU | 6620 / 738 | 5788 / 1293 | 7174 / 1016 | 8836 / 1431 | 6620 / 877 | 6065 / 877 | 13270 / 2332 | 697 / 392 | 43 / 59 | 21 / 41 |
| real A2000, 68030 without FPU | 3595 / 408 | 3318 / 685 | 3595 / 581 | 4980 / 754 | 3318 / 443 | 3318 / 477 | 7197 / 1101 | 287 / 200 | 18 / 29 | 10 / 21 |
| real A1200, 68030, 68882 | 62 / 92 | 75 / 96 | 66 / 92 | 96 / 114 | 88 / 105 | 83 / 96 | 356 / 789 | 29 / 57 | 12 / 23 | 15 / 25 |
| real A4000, 68060 with FPU | 93 / 28 | 97 / 43 | 88 / 34 | 110 / 47 | 93 / 23 | 97 / 28 | 223 / 67 | 13 / 16 | 2 / 7 | 2 / 6 |

With a 68882 ours is slower: looking at the number first, one rounding, and a power with 75 instead of 64 bits. The two conversions cost more because they get small, large and special numbers right. On the 68060 3.2.3 takes 39 for the sine, 41 for the logarithm, 162 for the power.

## As in 3.1

- `IEEEDPPow`: the exponent is in d2:d3, the base in d0:d1. `IEEEDPSincos` stores the cosine at a0 and returns the sine.
- d2 to d7, a2 to a6 and fp2 to fp7 stay as they are.

## Different on purpose

3.1 without FPU gives an ordinary number where there is no answer. Ours follows the IEEE rules everywhere, as the FPUs do:

- Too large: infinity (3.1: 8.5e307 for `Sinh`, 1.7e308 for `Exp`). The logarithm of 0 is minus infinity (3.1: 0).
- Not a number, for: the logarithm or root of a number below 0, the arc sine or cosine of more than 1, the sine of infinity, a number below 0 to a power that is not whole.
- What is not a number stays so. x ^ 0 and 1 ^ y are always 1.
- Large angles are right; 3.1's cosine of them meant nothing.
- `Pow` with some very small or large exponents, and `Tieee` of numbers too large for single precision, never came back in 3.1.
- `Fieee` and `Tieee` handle numbers below 2^-126 and rounding rightly.
- N and Z are those of the result, except that infinity and such count like numbers.

## Tests

`python tests/dtrtest.py [SEED]`, a minute: the library file on a 68000, 68030, 68040 and 68030 with 68882 in the emulator, and the code for the 68040/68060 FPU on the 68882, against mpmath: errors, special numbers, registers, and whether it leaves memory again.
The largest error is 0.51 to 0.53 units of the last digit, `Pow` 0.59, on a real 68882 0.55; a perfect answer has 0.5. `Sqrt`, `Tieee` and `Fieee` are always the nearest number.
None wrong: some 300,000 answers in the emulator; real A500 (68030) 19,936 of the library and 22,872 of the two integer versions; real A2000 (68030) 23,336; real A1200 22,872 of the integer versions, the library 31,836 with wrong sines, then, repaired, 25,360 angles; real A4000 (68060) 48,836.
Not tried: a real 68000 or 68040, everyday programs.
