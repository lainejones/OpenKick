# iffparse.library 40.100

Our replacement for 3.1's iffparse.library 40.1: `src/iffparse/`, 68000 code, 6,640 bytes against 6,832. It belongs in `LIBS:`, not in the ROM, and does not need OpenKick.
Written from the NDK headers, the autodocs and tests against the original, which was not disassembled.

All functions of V39, with files (`InitIFFasDOS`) and the clipboard (`InitIFFasClip`) inside. A stream without `IFFF_RSEEK` is written from memory when the outermost chunk ends.

## What 3.1 does and the autodocs do not say

- `PushChunk` for reading takes name and size only; the type and whether the chunk may be there are the parser's business.
- 40.1 and 3.2's 45.3 refuse a file whose outermost chunk has an odd size (`IFFERR_MANGLED`), 39.2 takes it. Ours refuses it. 40.1 and 45.3 agreed in all of 3,000 random cases.
- A chunk that is stored (`PropChunk`, `CollectionChunk`) but cut short gives `IFFERR_READ`, one bigger than the chunk around it `IFFERR_MANGLED`.
- Popping a written chunk with more in it than its size says: `IFFERR_MANGLED`, and it stays.

## Different on purpose

| 3.1 | Ours |
|---|---|
| Negative counts and sizes, overfull chunks: writes over memory, the machine goes down | An error |
| Local items stored in a chunk that is being written are sometimes forgotten: no purge hook, memory lost | Always purged |
| `OpenIFF` after a session that ended inside a chunk keeps an internal flag | Starts clean |
| A stream without random access is written in small pieces | In blocks |

## Tests

- `python3 tests/ifftest.py [N]` in WSL (`tests/iffcmp.c`, vamos): random work with a memory stream: reading, writing, all handlers, damaged files, streams that fail. `v40` is 40.1, to be put at
  `out/iff/v40.library`. Cases 9000 to 12499 and 30000 to 33499: 2 differences, both the error code after an earlier error; 3.1's crashed in 20, ours in none, and lost no memory.
  `MODE=evil` (negative numbers): ours alone, 1,000 cases, no crash.
- `python tests/iffreal.py` (Copperline, 3.1 twice, 55 s): files in RAM:, clipboard units 0 and 2, 3.1's Input, IControl, Sound, Serial and Font loading and saving settings, MultiView with the clipboard
  or (`PIC=1`) a picture: output, the settings files and the screens the same.
- `python tests/iff4k.py ours` (A4000 with OpenKick running): 400 random cases, files and clipboard as with 40.1; 20 times 400 chunks: 95 to 106 ticks of 1/50 s, 40.1 116.
  **Never run iffcmp with 3.1's library on a real machine: it crashes it**.

## Open

- On the A4000's 16 bit screen 3.1's MultiView shows an ILBM as a black window, with either library. In Copperline (AGA) it is right. Not looked into.
- Not tried: a 68000, programs other than the ones above, 3.2 with our library.
