# ramlib 40.100: libraries and devices from disk

`src/ramlib/`, C with a little assembler, 68000, one build for every machine. 2,424 bytes in the ROM, 3.1's has 1,132. Written from the NDK headers, the public
documents and what 3.1's does when asked (`tests/ldcmp.c`, `tests/tinylib.S`, `tests/ldtest.py`); nothing was disassembled.

dos.library starts it (`RTF_AFTERDOS`, priority -100). It takes over six calls of exec.library: `OpenLibrary`, `CloseLibrary`, `RemLibrary`, `OpenDevice`,
`CloseDevice`, `RemDevice`. It has a process, `ramlib`, that loads, and a memory handler of the same name. Its data hang on `ex_RamLibPrivate`.

## As in 3.1

- In memory first, by the name without its path (`LIBS:x.library` and `any/x.library` are `x.library`), then the modules of the ROM, then the disk: `LIBS:name` and,
  if that is not there, `name` in the caller's current directory. With a `:` in the name only the name itself. The second place is not tried when the first had a file that is of no use.
- The process works in the caller's current directory and with the caller's `pr_WindowPtr`, at priority 0. A plain task can open a library too. `IoErr()` of the caller stays as it was.
- Name, type and version are looked up in the module's tag before it is started; not fitting, the file is unloaded. Capital letters count. A name of 255 characters or more is not looked for.
- A library that opens another one as it starts is served by the same process. `Open` runs in the caller's task.
- Too old and in use: it is told to go when the last user closes it.
- Memory short: one library, then one device that nobody uses goes, exec tries again, and so on. Each is asked once a round (bit 4 of `lib_Flags`).

## Better than 3.1

- **Too old and not in use:** it makes room and the disk is asked. With 3.1 the open failed until a restart or an `Avail FLUSH`.
- **An older one in the ROM** does not keep a newer one on the disk from being used, as long as the ROM's was not started.
- A library whose own version is lower than its tag says was started twice and left a copy in memory that had been given back.
- A module with the wrong type in its tag was started, then its memory given back while it stayed in the list. Ours does not start it.
- `OpenLibrary("strap")` started the boot again: with 3.1 the machine stops. Ours only starts libraries as libraries and devices as devices.
- The process has a stack of 4,096 bytes instead of 2,048, and a signal of its own.

## Checked

20 scenes, 3.1's ROM with ours swapped in, beside 3.1: 13 the same, 7 differ only in the points above. Ten of them on a 68000 (A500 Plus) and a 68EC020 (A1200) too: the same as on the 68030.
Nine kinds of library, good and bad, opened ten times each: no byte missing. In Copperline. On a real A4000 (68060) fourteen scenes, one after the other in one running system: the same answers, except where an earlier scene had left a library open. Once the `task` scene did not end in 50 seconds and the machine did not answer for about a minute; it went on by itself and did not happen again in two more runs. Cause not known.

    python tests/ldtest.py run TAG ROM [SCENE ...]      python tests/ldtest.py diff TAG1 TAG2 [-v]
