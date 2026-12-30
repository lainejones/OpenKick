# Packed modules

`python tools/packrom.py out/packed.stub MODULE OUT`: a 3.1 (or our) ROM module that lies packed in the ROM. At its turn in the start order a
small stub (`src/packed/entry.S`, 68000) unpacks it into RAM, relocates it and starts it. Costs RAM of the module's full size, saves ROM. For modules
with one ROMTag, started after memory is there. (`packmod.py` is the other one: drivers with data of their own, from an executable.)

icon.library 40.1: 9,264 bytes become 4,988. 9 KB less free RAM, `Avail FLUSH` does not change that.

The images of a release have no packed modules any more: there is room for all of them, and the RAM stays free. Only the inside of `scsi.device` is packed (`packmod.py`).

## What packing costs

Measured in Copperline with `workbench.library` and `gadtools.library` packed; time is video frames (50 a second) from the start of graphics.library to the first command of the Startup-Sequence.

| Machine | Plain | Both packed | Longer | Less free RAM |
|---|---|---|---|---|
| A500, 68000 | 339 | 449 | 2.2 s | 78 KB |
| A1200, 68EC020, chip RAM only | 122 | 150 | 0.6 s | 78 KB |
| A1200, 68030 with fast RAM | 58 | 74 | 0.3 s | 78 KB |

28 KB of ROM saved. On the 68000 workbench.library alone costs 1.6 s and 54 KB, gadtools.library 0.7 s and 24 KB. A module without `RTF_COLDSTART` or `RTF_AFTERDOS` that DOS picks up itself cannot be packed: with the Shell packed the machine does not start.
