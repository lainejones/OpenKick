# openkick.burst (in place of 3.1's "A4000 bonus")

344 bytes. A4000 only. `src/ramsey/burst.S`, test program `tests/ramsey.c` (reads only).

Ramsey, the controller of the memory on the A4000's motherboard, can give the four longwords of a cache line in one go. After a reset it does not. What 3.1's module leaves in its control register
`$DE0003`, seen in Copperline with and without the module:

| Processor | Motherboard memory | Without | 3.1 | Ours |
|---|---|---|---|---|
| 68030 | 4, 8, 16 MB | `$08` | `$0A` (burst) | `$0A` |
| 68040 | 8, 16 MB | `$08` | `$0E` (burst, and the order a 68040 wants) | `$0E` |
| both | none | `$08` | `$08` | `$08` |

3.1 makes the switch from chip memory; ours does that too. The processor's cache register is not touched by either. Ours checks 64 bytes of the memory after the switch and goes back if one is wrong.

Not tried: a real A4000, a 68060, the check with memory that fails. Ours does nothing on another version of Ramsey than `$0F`; what 3.1 does there was not seen.
