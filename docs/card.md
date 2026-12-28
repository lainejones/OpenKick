# card.resource and carddisk.device

The credit card slot (PCMCIA) of the A600 and A1200. `card.resource` says whose turn it is with a card and works Gayle's registers for it; `carddisk.device` makes a disk drive
(`CC0:`) of a prepared memory card. Written from the NDK's documentation and headers, the PCMCIA tuple formats, and from watching 3.1 from outside. 40.100, for all processors.

| | Bytes in the ROM (a1200 image) |
|---|---|
| card.resource | 3,932 |
| carddisk.device | 3,024 |

Both are in the a1200, a2000 and a500 images; on a machine without Gayle they are not there after the start. The CD32 has no slot, and 3.1 starts neither there, so its image does without them.

## card.resource

- A card that comes in is offered to the handles in the order of their priorities, one after the other as they give it back; each gets it once. When a card goes, its owner is told in the interrupt, and
  there is no next one before the owner has given it back.
- A task with priority 15 waits 220 ms after a change until the contacts are quiet, then looks whether there is a card.
- A card with plain memory (SRAM or DRAM) that has not been prepared as a disk and is in the slot at power-on becomes memory of the system, with priority -5. Then there is no card.resource, and the machine
  starts anew when the card is pulled out. All as in 3.1.
- Where fast memory covers $600000 to $9FFFFF there is no card.resource, as in 3.1.

## carddisk.device

- Reads the format tuple of a card (as `PrepCard` writes it): block sizes 128 to 2048, without a check, with a sum or with a CRC.
- `CC0:` is there from the start, also without a card, and starts the machine from a card with boot blocks (priority 3: after DF0:, before most hard disks).
- Our file system (`filesystem.md`) takes the size of the card that is in at the moment. It does this for floppies too.

## Different from 3.1

- An offset before the start of the card is refused with an error (-4); 3.1 reads from in front of the disk, the card's own description.
- A block size that is no power of two is refused.
- 3.1's `CopyTuple()` never comes back from a long link that leads to itself; ours gives up after 16 chains.
- Without a card 3.1's file system gives up on CC0: at the start; ours waits for one.
- Cards with blocks of 256 bytes: the device reads them, our file system does not take them. 3.1's does.
- The registers in the moment after a removal: 3.1 still shows the pins, ours has the slot off already.

## Tests

In Copperline, 3.1's ROM beside ours. Not on a real A600 or A1200 yet.

| Test | What | Result |
|---|---|---|
| `tests/cardcmp.py` | every call, handles that take turns, tuples, cards that come and go | the same but for versions, sizes and what is said above; A1200 with a 68EC020, A600 with a 68000 |
| `tests/cardmem.py` | 14 cards in at power-on: memory, disks, broken descriptions | the same but for the interrupts that stay enabled with card memory (ours: only "card gone") |
| `tests/cdiskcmp.py` | 17 formats and all commands of the device | the same but for what is said above. After a forced change with 1,024-byte blocks 3.1 had the card back a little earlier |
| `tests/carduse.py` | format CC0:, 36 files onto it, card out and in, compare, start from the card | all files right, starts |

`PrepCard` from 3.1's Tools drawer prepares the cards.
