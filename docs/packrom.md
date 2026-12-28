# Packed modules

`python tools/packrom.py out/packed.stub MODULE OUT`: a 3.1 (or our) ROM module that lies packed in the ROM. At its turn in the start order a
small stub (`src/packed/entry.S`, 68000) unpacks it into RAM, relocates it and starts it. Costs RAM of the module's full size, saves ROM. For modules
with one ROMTag, started after memory is there. (`packmod.py` is the other one: drivers with data of their own, from an executable.)

icon.library 40.1: 9,264 bytes become 4,988. 9 KB less free RAM, `Avail FLUSH` does not change that.

The images of a release have no packed modules any more: there is room for all of them, and the RAM stays free. Only the inside of `scsi.device` is packed (`packmod.py`).

