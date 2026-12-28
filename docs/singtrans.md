# mathieeesingtrans.library

Roots, angles, powers and logarithms in IEEE single precision: 17 calls, the last of the math libraries. Assembly, 14.5 KB, because it holds four versions. A library on disk: it belongs to OpenBench, `LIBS:`. It needs no other library.

## Which version

Chosen when the library is loaded, from AttnFlags:

- **68000, 68010, a 68060 without FPU:** `src/mathtrans/ftr.S`, integers only. It is the source of mathtrans.library (`mathtrans.md`) assembled with `SINGLE`: the same calculation, other numbers.
- **68020, 68030, 68040 without FPU:** the same with `CPU=20`, with the long multiplications and divisions of these CPUs. A 68060 never gets there.
- **68881, 68882:** `src/singtrans/fpu.S`, the chip's own functions.
- **68040, 68060 with FPU:** `fpu.S`, short series of ours. These FPUs have no sine or logarithm; 3.1 leaves that to the emulation in `68040.library` or `68060.library`.

`src/singtrans/lib.S` is the library around them. Opening sets the FPCR of the task to `$40`, as 3.1 does. `Pow` and the series calculate with 64 bits and round once at the end.

## How

- What mathtrans has not: a logarithm with some 42 good bits for `Pow`, because the exponent goes up to 150 here and every bit of it costs one in the answer; 1 / ln 2 with 64 bits for `Exp`.
- Below 2^-12 the sine, tangent, their inverses, `Sinh` and `Tanh` are the number itself.
- Angles are right up to the largest number. With a 68882 the integers take over from 4096 on: the chip has too few digits of pi (`doubtrans.md`).
- `Sqrt` has a short way of its own for ordinary numbers.
- `tools/ftrcoef.py` makes the integer series, `tools/strcoef.py` those for the FPU (`src/singtrans/const.S`).

## Speed

Clocks of a 68000 at 7 MHz with the call (`strcmp LIB speed`), for 0.615 (Pow: 1.333 ^ 2.718):

| | Sin | Tan | Atan | Asin | Exp | Log | Pow | Sqrt | Tieee |
|---|---|---|---|---|---|---|---|---|---|
| 68000 (emulator), 3.1 / ours | 5438 / 2252 | 12088 / 3776 | 5715 / 3083 | 8209 / 4053 | 5438 / 2529 | 9872 / 2529 | 17630 / 6270 | 936 / 866 | 9 / 18 |
| real A500, 68030 without FPU, 3.1 / 3.2.3 / ours | 1016 / 1152 / 255 | 9952 / 9950 / 393 | 1154 / 1014 / 566 | 2470 / 2745 / 705 | 1016 / 1221 / 237 | 6627 / 6625 / 445 | 8289 / 9396 / 636 | 115 / 104 / 125 | 2 / 0 / 8 |
| real A2000, 68030 without FPU, 3.1 / 3.2.3 / ours | 252 / 252 / 140 | 1239 / 1239 / 218 | 287 / 304 / 200 | 547 / 547 / 304 | 252 / 287 / 122 | 962 / 824 / 166 | 1378 / 1516 / 339 | 57 / 57 / 57 | 1 / 1 / 1 |
| real A1200, 68030, 68882, 3.1 / ours | 57 / 70 | 70 / 79 | 62 / 66 | 92 / 92 | 83 / 88 | 79 / 83 | 322 / 183 | 29 / 31 | 4 / 1 |
| real A4000, 68060 with FPU, 3.1 / 3.2.3 / ours | 70 / 36 / 16 | 74 / 39 / 28 | 70 / 39 / 30 | 92 / 58 / 41 | 74 / 39 / 13 | 74 / 41 / 16 | 187 / 136 / 30 | 11 / 12 / 13 | 0 / 1 / 1 |

Slower than 3.1: with a 68882 most functions by up to a fifth, for looking at the number first; `Sqrt` by a clock or two on the 68060 and a tenth on the A500; `Tieee` and `Fieee` on a 68000 (18 instead of 9).

## As in 3.1

- `IEEESPPow`: the exponent is in d1, the base in d0. `IEEESPSincos` stores the cosine at a0 and returns the sine. `Tieee` and `Fieee` return what they get.
- d2 to d7, a2 to a6 and fp2 to fp7 stay as they are.

## Different on purpose

- The last digits: 3.1 without FPU was up to 2.6 units off in a look at some ordinary numbers, 12.7 for an arc cosine next to 1.
- 3.1 without FPU gives an ordinary number where there is no answer (the arc sine of 2, the logarithm of 0 or infinity, too large results). Ours follows the IEEE rules, as an FPU does: infinity, or "not a number". x ^ 0 and 1 ^ y are always 1.
- Large angles are right; 3.1's cosine of the largest number was 1.
- 3.1's `Pow` never came back for some exponents (-1 to the power of the largest number below 0).
- 3.1's own library crashes with the mathieeesingbas of the A4000's 3.1 ROM on a machine without FPU (`singbas.md`); ours does not use it.
- N and Z are those of the result, V and C are clear.

## Tests

`python tests/strtest.py [SEED]`, a minute: the library file on a 68000, 68030, 68040 and 68030 with 68882 in the emulator, and the code for the 68040/68060 FPU on the 68882, against mpmath: errors, special numbers, registers, and whether it leaves memory again.
The largest error is 0.66 units of the last of the 24 bits in the sine, cosine and tangent of the integer version, 0.63 with an FPU, 0.55 or less in everything else; a perfect answer has 0.5. `Sqrt` is always the nearest number.
None wrong: some 550,000 answers in the emulator and 30,000 more roots; real A500 and A2000 (68030) 47,908 each and A1200 (68030, 68882) 47,908, in part of a build with a slower root; real A4000 (68060) 31,836.
Not tried: a real 68000 or 68040, everyday programs.
