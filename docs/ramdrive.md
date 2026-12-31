# ramdrive.device 40.100: the disk in memory that outlives a reset (RAD:)

`src/ramdrive/`, C with a little assembler, 68000, one build for every machine. 3.1's module has 1,620 bytes, ours about 3,000. Written from the NDK headers, the public documents
and what 3.1's does when asked (`tests/rdcmp.c`, `tests/rdtest.py`); nothing was disassembled.

A unit is as large as the mounted device that names it (`Unit` in the mount file). It is made at the first open. Its two pieces of memory (`MEMF_KICK`, from the top) hang on
`KickMemPtr`, a small module on `KickTagPtr`; after a reset exec starts that module and the unit is on the list of boot devices again, with the name, sizes and priority it had.

- **The gap of 8 bytes:** after a reset exec takes the pieces back with `AllocAbs()`, which writes the header of the memory that is left right behind each of them. Without a gap at the
  start of the next piece, block 0 of the disk is lost ("Not a DOS disk in device RAD"), only when the pieces lie side by side. 3.1's pieces are 8 bytes longer too.
- `-42` removes unit 0, `-48` the unit in `d0`; both give the name back, for the command `RemRAD`. A removed unit answers with error 29 until the next reset.

## Better than 3.1

- An offset just below 2^32 passed 3.1's check, and it read and wrote in front of the disk's memory. Ours gives error -4.
- The piece of code that exec calls after a reset lies in the unit's own memory and looks for our driver first. 3.1 leaves an address in its ROM there: another Kickstart started next jumps
  to it. A unit of that kind is taken off the lists when our Kickstart starts, before exec comes to it. (Its contents are lost.)
- With `LowCyl` above 0 there was too little memory for the last cylinders. A new disk is empty, not full of what was in memory.
- A new disk is ready for use, as an empty volume `RAM_n`, as with 3.1. (Up to 1.0 it was not: "Not a DOS disk in device RAD" until `Format`.) 3.1 does it wrong with `LowCyl` above 0 and with
  blocks of 1024 bytes. Not done for file systems other than the Amiga's own, for more than 50,000 blocks, and when the bitmap needs more than 25.
- Removing waits until a copy that is under way is done. `TD_GETGEOMETRY` works.

## Checked

Beside 3.1 (68030) nine scenes: all commands with 13 lengths and offsets, five kinds of mount file, contents and files over a reset, `Format`, `RemRAD`, a unit left behind by another ROM.
The scenes with a reset on a 68000 (A500 Plus) and a 68EC020 (A1200) too, and in the full A4000 image. In Copperline. On a real A4000 (68060) two units filled with patterns were there after a warm reset, mounted by themselves, every block right. Starting the machine from RAD: is not tested.

    python tests/rdtest.py run TAG ROM [SCENE ...]      python tests/rdtest.py diff TAG1 TAG2 [-v]
