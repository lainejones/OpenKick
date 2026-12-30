# openkick.diskretry 40.2 - when the TF4060 misses the disk

**The fault (A4000).** After about one warm start in 60 the A4000 stands still: no network, nothing on the
serial port, only a power cycle helps. It is not in the ROM: `tests/bootlist.S` printed the boot nodes just before strap.

    good:  {boot: DF0=trackdisk.device DH0=ehide.device DH1=ehide.device DH2=ehide.device}
    hang:  {boot: DF0=trackdisk.device}                                   (out/hang4-serial.log, 54th start)

`ehide.device`, the IDE driver in the TF4060's firmware, is there but has no partitions, so strap waits at the insert-disk
picture. The same happens with Kickstart 3.2. The drive itself does not wake up from the reset.

**What the module does** (`src/diskretry/retry.S`, about 660 bytes, priority -59, just before strap):

- No `ehide.device`, or a partition on it, or the left mouse button held: nothing.
- Otherwise it opens unit 0 twice, half a second apart, only to log the answer, and restarts the machine; at most
  four times in a row (about 17 s each), then the start goes on as without it.
- The number of restarts is kept in the middle of chip memory (reserved with AllocAbs while in use). Exec clears the unused
  vectors at $3F0, and a counter there restarted for ever in the emulator.
- Messages go to exec's debug serial port, "OpenKick: ...".
- A machine that has the driver but no drive on it restarts four times at every start.

**Tests:** `python tests/retrytest.py TEST.rom OURS.rom` (Copperline; the first has the build that never finds a disk): four
restarts, gives up, boots; the real module says nothing on a machine without the driver. The test ROM did the same on a real
A4000, and a KickSmash stays on its bank.

**More misses with 40.2:** 24 of 24 starts came up, seven misses in all, most of them soon after a power cycle.

**Real misses (A4000, version 40.1, `tests/bootloop.py 7 150 wait=10` (not included, for the author's machines)):** 150 of 150 starts came up. The disk was missed three
times, each put right by a restart: start 119 after two (up after 53 s), start 131 after one (37 s). A normal start takes 20 s.

- All six opens gave error $20 (TDERR_BadUnitNum), so the driver has settled that there is no unit 0; waiting longer does not help.
- Two of the three misses came directly after each other. 40.1 allowed only two restarts, hence four in 40.2.

## A 3.2.3 with the retry

3.2.3 waits for ever at the insert-disk picture when the disk is missed. Its ROM has 17 KB free at the end, enough for this module:

    python tools/addmod.py YOUR-3.2.3-A4000.rom OUT.rom out/diskretry.mod

`tools/addmod.py` moves nothing in the ROM, it adds the module and puts the checksum right. The result is not ours: never into git, never passed on.

- Copperline, 3.2.3's own system: starts, says nothing. With `diskretry-test.mod` four restarts, gives up, starts; twice, since 3.2.3 restarts once itself while it starts.
- Real A4000 with a KickSmash: the same with the test module, up after 230 s in that worst case.
- Real misses (`tests/idecycle.S` built with `-DPASS`, which leaves the restart to this module): 148 good starts, then two misses directly after each other, all registers $FF; the module restarted twice, the third start had the disk.
- Real A4000 from power-on (`smash bank poweron 5`, 20 s off): 3 of 3 starts, up after 68 to 70 s; through the boot menu to the original 3.2.3 85 s. No disk was missed in these, so a retry directly after power-on is not tried.
