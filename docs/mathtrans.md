# mathtrans.library 40.100

Roots, angles, powers and logarithms for Motorola's fast floating point (`mathffp.md`). `src/mathtrans/ftr.S`, 68000 assembly, 5.6 KB (3.1's 37.1: 4.2 KB). A library on disk: it belongs to OpenBench, `LIBS:`. It needs nothing else, not even mathffp.library.

Written from the autodocs and from 3.1's answers to some 17,000 questions, not from its code.

## How

- Inside, a number is a 32 bit mantissa and an exponent, 8 bits more than the format has. Polynomials with 32 bit numbers, their small last terms with 16 bits; only multiplications every 68000 has. No table is longer than 256 bytes.
- `tools/ftrcoef.py` makes the polynomials and tables (`const.S`) with mpmath.
- Angles: up to 255 with 64 bits of 2/pi, above that with the 96 bits of 2/pi that count for the angle. Every angle has a right sine, also 10 ^ 18.
- `SPAsin` and `SPAcos` come from the arc tangent, `SPPow` from the logarithm to the base 2, `SPSinh` and its sisters from e ^ x, near 0 from a polynomial of their own.
- **A 68881 or 68882 is used if there is one**, seen when the library is loaded: the jumps then lead to short routines that convert, ask the FPU and convert back. What the FPU cannot do well (huge angles, arguments that are not allowed) goes to the integer code.
  A 68040 and a 68060 have no sine, logarithm and so on in hardware, only as emulated instructions; the integer code is quicker there and used even with the FPU switched on.

## Exactness

Errors in units of the last of the 24 bits. 0.5 is the best any answer can do.

| | 3.1, mean / largest | ours, largest of 460,000 |
|---|---|---|
| Atan of about 0.1, 0.01, 0.001 | 3, 30, 240 / 6, 43, 400 | 0.54 |
| Sin, Tan of about 0.1, 0.01 | 8, 70 / 17, 150 | 0.71 |
| Sin of 64 to 128 | 360 / 1500 | 0.66 |
| Exp of 32 to 43 | 11 / 26 | 0.57 |
| Log next to 1 | far off, down to no right digit | 0.54 |
| Pow | 5 to 11 / 73 | 0.72 |
| Asin, Acos | 0.2 to 0.6 / 1.7 | 0.58 |
| Sqrt | rounded exactly | rounded exactly |

With a 68882 also about 0.5.

## Speed

Clocks of a 68000 at 7 MHz with the call (emulator, `ftrcmp LIB speed`), 3.1 / ours, for 0.615 (Pow: 0.615 ^ 3):

| Atan | Sin | Cos | Tan | Sinh | Tanh | Exp | Log | Pow | Sqrt | Asin | Acos | Tieee | Fieee |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 3973 / 2860 | 4112 / 2095 | 4112 / 1956 | 5225 / 3556 | 7172 / 2721 | 8563 / 3278 | 5086 / 1956 | 7172 / 2304 | 14694 / 3834 | 1748 / 911 | 9954 / 3973 | 9398 / 4112 | 277 / 104 | 338 / 69 |

A 68030 without FPU gains less in the angles: sine 442 / 312, arc tangent 442 / 425, logarithm 1032 / 355. With a 68882 the emulator says 40 to 50 for most, but it does not claim to know that chip's times: not measured on a real one.

## As in 3.1

- Too large: the largest number, and V. Too small: 0. The logarithm of 0 is the largest number below 0, with V.
- The logarithm, the root and the power of a number below 0 are those of the number without its sign, and V is set. The arc sine and cosine of more than 1 return `$FFFFFFFF` and V.
- x ^ 0 is 1. The exponent is in d1, the base in d0, as the header files have it.
- d2 to d7 and a2 to a6 stay as they are.

## Different on purpose

- All the last digits above.
- `SPSinh` of the largest number below 0 never came back in 3.1.
- Angles from about 2 ^ 20 up: 3.1 returned a number that means nothing, with V. Ours is right, without V.
- `SPLog10` of 0 or less sets V, as the documentation says; 3.1 did not. 3.1's answer for 0 was an ordinary number.
- N and Z are always those of the result; C is always clear.

## Tests

`python tests/ftrtest.py [SEED]`, a minute: the library file on a 68000, a 68030, a 68040 and a 68030 with 68882 in the emulator, 77,000 answers against mpmath, special numbers, condition codes, registers, and whether it leaves memory again.
None wrong; also none of 43,299 on a real A4000 (68060). Real A1200 (68030, 68882): library 7,599 and integer code 7,599, none wrong; real A500 and A2000 (68030 without FPU) 5,899 and 7,599, none wrong. Not tried: a real 68000, everyday programs.
