# Taking part in OpenKick

One person, one module or command. Open an issue "I take NAME" first, so that nobody writes it twice.

## Where the code may come from

- Allowed: the NDK headers, the autodocs, the RKRMs and other public documents, and what the original **does** when it is called.
- Not allowed: leaked Commodore or Hyperion source, a disassembly or decompiled code of the original, code from closed products. If you have
  read the source of a module, leave that module to somebody else.
- Other open source only with a licence that goes with MPL-2.0 (MIT, BSD, MPL-2.0); keep its notices and say so in the document. GPL code
  cannot go into a module.
- Every module has a document in `docs/` that says what it was written from.
- The same people test the original and write the new code, so do not call it a "clean room".

## What "done" means

1. **A comparison test against 3.1 comes first**: the same calls to the original and to ours, results compared, with fixed cases and random ones.
   Examples: `tests/utilcmp.c`, `tests/ramcmp.c`, `tests/iconcmp.c`.
2. Quirks of 3.1 are matched, except plain faults (crashes, lost memory). Every deliberate difference is listed in the module's document.
3. Nothing old programs or games could notice, unless it is a setting that is off by default.
4. It builds with amiga-gcc without libgcc, and `tools/check060.py` says ok (at boot nobody emulates what a 68060 lacks).
5. A ROM with it boots: `tests/boottest.py`.
6. The document says what was not tested.

## Never in this repository

ROM images, modules taken from them, built images, files of a Workbench disk, private keys or passwords.

Files of ours begin with `SPDX-License-Identifier: MPL-2.0`. By sending a change you put it under that licence.
