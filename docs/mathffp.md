# mathffp.library 40.100

Motorola's fast floating point, `src/mathffp/ffp.S`, 1.5 KB of 68000 assembly (3.1's: 1.2 KB). The whole library is one file.

A number is one long: bits 31-8 the mantissa with its highest bit set, bit 7 the sign, bits 6-0 the exponent plus 64. An exponent byte of 0 is zero. Written from the autodocs and from 3.1's answers to some 195,000 questions, not from its code.

## Why assembly

This format is made for the 68000's registers, and a call takes 20 to 700 clocks: what a C compiler adds is a good part of that. Clocks on a 68000 with the call itself, 3.1 / ours (`ffpcmp speed`):

| | pi and 1.33 | pi and -e | 100 and 7 |
|---|---|---|---|
| Fix | 145 / 145 | | 138 / 138 |
| Flt | 294 / 237 | | 273 / 209 |
| Cmp | 209 / 78 | 223 / 78 | 209 / 78 |
| Tst | 166 / 42 | | 174 / 42 |
| Add | 245 / 230 | 308 / 287 | 216 / 202 |
| Sub | 308 / 308 | 266 / 245 | 245 / 237 |
| Mul | 507 / 535 | 507 / 521 | 464 / 337 |
| Div | 677 / 677 | 706 / 649 | 649 / 550 |
| Floor | 245 / 202 | | 223 / 188 |
| Ceil | 1245 / 273 | | 791 / 230 |

Abs and Neg take 21 and 35 in both. A product of two full mantissas is up to 5 % slower than 3.1's. On a 68030 the picture is much the same (Mul equal, not slower); there Fix takes 17 instead of 12, Abs 4 and Neg 6 instead of 3 and 5 (clocks of 7 MHz).

## As in 3.1

- Results bit for bit, but for the list below; condition codes too (N and Z from the result, V when it is too large, `SPCmp` as if d0 were compared with d1 although its result is the other way round).
- `SPAdd` and `SPSub` are not exactly rounded: 3.1 rounds the smaller number to the places of the larger one and then adds. Ours gives the same.
- Halves are rounded away from zero; `SPFix` cuts off and stops at the largest LONG.

(3.2.3's version 46.1 does not round at all in most calls: programs get other last digits there.)

## Different on purpose

- **Division by zero** ends in a guru in 3.1 (the processor's trap). Ours gives the largest number with the dividend's sign, and V. So does a divisor that is no number (without the highest mantissa bit).
- **SPDiv's last bit**: 3.1 is off by one about once in 4,000 divisions. Ours is exact.
- **The ends of the range**: 3.1 now and then returns the wrong sign when a product or quotient is too large, calls one too large that still fits, or returns a number with the exponent 0 and a mantissa, which is none. Ours: the largest number with the right sign, or 0.
- `SPFix` of too large a negative number: 3.1 returns the right number with the condition codes of a zero.

## Tests

`python tests/ffptest.py [SEED]`, half a minute: about 175,000 answers of ours against exact fractions, and 270,000 calls against 3.1's, on a 68030 and a plain 68000. `python tests/ffptest.py SEED OURS.rom [MODEL]` asks the library in a ROM.
No wrong answer, no difference but those above; the three ROMs too, and 84,958 answers of a real A4000 (68060). `ffpcmp` also checks that no register but d0, d1, a0 and a1 changes.
