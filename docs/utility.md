# utility.library 40.100

Our replacement for 3.1's utility.library 40.1: `src/utility/`. Written from the
NDK headers, the autodocs and tests against the original; the original was not
disassembled. One source, two builds: `out/utility.020` and `out/utility.000`.

## What the tests taught that the documents do not say

- 64 bit products: low half in d0, high half in d1.
- TRUE is -1 from AddNamedObject and for bits in UnpackStructureTags, but 1 from
  AttemptRemNamedObject.
- ToUpper/ToLower clear bits 8-31. All of $E0-$FE count as the small letters of
  $C0-$DE, so the times and divide signs ($D7/$F7) are a pair.
- Stricmp/Strnicmp compare capitals and return -1, 0 or 1.
- RemNamedObject takes the object off its list at once; the message comes back
  when the last user lets go. If somebody else already removed it, the message
  comes back with no name and the caller keeps its use.
- Amiga2Date, Date2Amiga, AttemptRemNamedObject and FreeNamedObject leave a0/a1
  alone (FreeNamedObject: a1). Ours too.

## Where ours differs on purpose

- **Name space inside a name space.** In 3.1, once a name space is added to
  another one, it shows the contents of that one and its own are lost. Ours
  keeps them, as documented.
- UMult64/SMult64 are put together from 16 bit products on every CPU, because the
  68060 has no 64 bit multiply and nothing emulates it that early. About 25%
  slower than the original on a 68030, calling included.
- The 68000 build gives remainder 0 for $80000000 / -1; the 68020 instruction leaves -1.

## Speed on an emulated 68030 (time compared with the original, calling included)

FindTagItem 59%, GetTagData 70%, Stricmp 82%, Amiga2Date 43%, Date2Amiga 67%,
32 bit maths 101-102%, UMult64 125%.

## On a real A4000 (68060)

A ROM with it booted a real A4000 to Workbench 3.1; PrismNet, a 512 KB disk
copy, MultiView and Font Prefs worked. Run under 3.2.3, `utilcmp` compares with
47.3: 19 of 21 tests the same. The two others are `case` and `strings`: 3.2 no longer
pairs $D7 with $F7, and ours follows 3.1. (utilcmp says FAILED there; that is expected.)
Compared with 47.3: FindTagItem 41%, GetTagData 55%, Stricmp 80%, Amiga2Date 65%,
Date2Amiga 46%, maths 99-100%.

## Not tested

Several tasks using named objects at the same time; low memory; the 68000 build
on a 68000; a comparison with a 68000 Kickstart.

## Later

The calls 3.2 added (VSNPrintf, Strncpy, Strncat, SDivMod64, UDivMod64), as
additions with their own tests.
