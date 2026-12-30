# keymap.library 40.100

Our replacement for 3.1's keymap.library 40.4: `src/keymap/`. `keymap.resource` has the US keymap twice, as `usa` and as `usa1`, which is the default one: Preferences Input and `SetKeyboard usa1` look for that name (`tests/usamaps.c`). Written from the NDK headers, the public description of the
keymap format and tests against the original, which was not disassembled. `usa.S`, the built-in US keymap, is made by
`tools/keymap2s.py` from what the original shows through `AskKeyMapDefault`. One 68000 build for every machine:
`out/keymap.mod`, 4,240 bytes of code against 3,200.

## Tests

- `tests/keymaprig.py` runs a library in amitools' 68k emulator without a system, so the original and ours can be called
  thousands of times a second. `tests/keymapcmp.py ORIGINAL OURS [SECONDS] [SEED] [CPU]` compares: the US keymap, random keymaps
  (every key type, one and two dead keys, releases) and, with `KEYMAPS=DRAWER`, keymap files.
  `MapANSI` answers that differ are typed back through the original's `MapRawKey`: ours must give the character.
- 20 seeds, 261,000 calls: no difference that counts. 13 keymap files of 3.1 and 22 of 3.2: 275,000 `MapRawKey` calls the same.
- `tests/typetest.py roms/A4000.40.68.rom ROM`: real keys into a CON: window in Copperline (US, then German with `tests/setkm.c`), the same.
- Real A4000 (68060): up in 26 to 28 s, typing into a CON: window right. Dead keys sent by a test program do nothing there, nor on
  3.2.3: its events do not carry the key before. They are tested in Copperline.

## What the tests taught that the documents do not say

- Ctrl with a KC_VANILLA key: the character of that combination if it is $40-$7F, else the next combination round that is
  (Ctrl-2 is Ctrl-@), else the character as it is. Alt adds $80.
- Two dead keys: index = last one's index * its factor + the index of the one before. The factor counts for a lone dead key too.
- Offsets in the tables of string and dead keys are signed bytes.
- MapANSI takes the longest text, then the fewest qualifiers (a release counts as one), then the lowest key code, then Shift,
  Alt, Ctrl. Of several dead keys the one with the lowest index.

## Where ours differs on purpose

- **MapANSI names only keys that give the character.** 3.1's sometimes does not, also with its own keymap files (24 of 3,328
  characters, 50 of 5,632 with 3.2's): key $FF, which does not exist, for A acute on the Swiss keymap; Ctrl-Alt-Shift keys that give
  $9E for $1E; pairs of dead keys that give something else. Ours has the right keys there, or 0 if there are none.
- MapRawKey takes a third longer (about 290 instructions instead of 212 for a letter); MapANSI is as fast for most characters,
  half as fast for accented ones.

## Not tested

Keymaps that break the rules (a plain key with more than two qualifiers without being KC_VANILLA).
