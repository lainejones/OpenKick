# SPDX-License-Identifier: MPL-2.0
"""kickroms.py - the 3.1 ROMs that okrom.py can take apart: how to recognise them and where their modules begin and end.

Nothing of a ROM is in here, only places. tools/romtable.py works them out by comparing the ROMs with each other;
`python tools/romtable.py ROM ROM ROM` prints the table again and compares it with this one.
Each line: start, end, name, and places that look like addresses in their own module but are none.
"""
import hashlib

SIZE = 0x80000


def swab(d):
    """the two bytes of every word exchanged"""
    b = bytearray(d)
    b[0::2], b[1::2] = d[1::2], d[0::2]
    return bytes(b)


def plain(d):
    """an image as people have it -> 512 KB the way the CPU sees it: byte-swapped, twice in one file, or as it is"""
    if d[:11] == b"AMIROMTYPE1":
        raise SystemExit("this ROM file is encrypted (Amiga Forever): use the decrypted image")
    if d[:4] == b"\x14\x11\xf9\x4e":
        d = swab(d)
    if len(d) == 2 * SIZE and d[:SIZE] == d[SIZE:]:
        d = d[:SIZE]
    return d


def find(d):
    h = hashlib.sha256(d).hexdigest()
    for k in ROMS:
        if k["sha256"] == h:
            return k
    raise SystemExit("this is not one of the ROMs known here (%d bytes, sha256 %s...). Known: %s"
                     % (len(d), h[:16], "; ".join(k["title"] for k in ROMS)))


ROMS = [
    {"title": "Kickstart 40.68 (A1200)", "machine": "A1200", "base": 0xF80000,
     "sha256": "6d43840d4099a74170ea0f0425b6257c3891ebcaa39c4d1840075a9ab22b5707",
     "mods": [
        (0x00000, 0x037b8, "exec_40.10(A1200)"),
        (0x037b8, 0x04290, "expansion_40.2(A1200)"),
        (0x04290, 0x051a8, "romboot_40.1"),
        (0x051a8, 0x1e62c, "graphics.lib_40.24(AGA)", 0x78a8),
        (0x1e62c, 0x28238, "dos.library_40.3", 0x6628),
        (0x28238, 0x2e1d8, "filesystem_40.1"),
        (0x2e1d8, 0x31e5c, "console.device_40.2"),
        (0x31e5c, 0x35010, "layers.library_40.1"),
        (0x35010, 0x379ac, "scsi.device_40.12(A600-A1200)"),
        (0x379ac, 0x3a170, "con-handler_40.2"),
        (0x3a170, 0x3b7a4, "input_40.1"),
        (0x3b7a4, 0x3c844, "audio.device_37.10"),
        (0x3c844, 0x3d428, "card.resource_40.4"),
        (0x3d428, 0x3dde4, "utility.library_40.1(68020)"),
        (0x3dde4, 0x3e750, "battclock.resource_39.3"),
        (0x3e750, 0x3f080, "carddisk.device_40.1"),
        (0x3f080, 0x3f4a4, "ramlib_40.2"),
        (0x3f4a4, 0x3fa98, "ramdrive_39.35"),
        (0x3fa98, 0x3fe88, "cia.resource_39.1"),
        (0x3fe88, 0x3ff38, "misc.resource_37.1"),
        (0x3ff38, 0x3fffc, "wbtask_39.1"),
        (0x40008, 0x40140, "potgo.resource_37.4"),
        (0x40140, 0x402e0, "filesystem.resource_40.1"),
        (0x402e0, 0x40628, "disk.resource_37.2"),
        (0x40628, 0x40ac4, "mathffp.library_40.1"),
        (0x40ac4, 0x418b0, "timer.device_39.4"),
        (0x418b0, 0x42754, "mathieeesingbas.lib_40.4(020)"),
        (0x42754, 0x433d4, "keymap.library_40.4"),
        (0x433d4, 0x449e4, "bootmenu_40.5"),
        (0x449e4, 0x466ec, "trackdisk.device_40.1"),
        (0x466ec, 0x48b1c, "icon.library_40.1"),
        (0x48b1c, 0x4af94, "ram-handler_39.4"),
        (0x4af94, 0x4f474, "shell_40.2"),
        (0x4f474, 0x68e14, "intuition.library_40.85", 0x768a, 0xf7aa),
        (0x68e14, 0x6e9a8, "gadtools.library_40.4"),
        (0x6e9a8, 0x7fdb0, "workbench.library_40.5", 0x398e, 0xec0a),
        (0x7fdb0, 0x7ff94, "battmem.resource_39.2"),
    ]},
    {"title": "Kickstart 40.63 (A500/A600/A2000)", "machine": "A2000", "base": 0xF80000,
     "sha256": "8c8a0cf04f91b88eaf0c4f1126041987067e2286a8ee590bdbae447a8000c5ee",
     "mods": [
        (0x00000, 0x037b8, "exec_40.10(A500-A600-A2000)"),
        (0x037b8, 0x04858, "audio.device_37.10"),
        (0x04858, 0x05e8c, "input_40.1"),
        (0x05e8c, 0x1ef18, "graphics.lib_40.24(OCS-ECS)"),
        (0x1ef18, 0x28b24, "dos.library_40.3", 0x6628),
        (0x28b24, 0x2eac4, "filesystem_40.1"),
        (0x2eac4, 0x32748, "console.device_40.2"),
        (0x32748, 0x358fc, "layers.library_40.1"),
        (0x358fc, 0x381fc, "scsi.device_40.5(A600-A1200)"),
        (0x381fc, 0x3a9c0, "con-handler_40.2"),
        (0x3a9c0, 0x3bfd0, "bootmenu_40.5"),
        (0x3bfd0, 0x3cdbc, "timer.device_39.4"),
        (0x3cdbc, 0x3d82c, "expansion_40.2(A500-600-2000)"),
        (0x3d82c, 0x3e324, "utility.library_40.1(68000)"),
        (0x3e324, 0x3ec90, "battclock.resource_39.3"),
        (0x3ec90, 0x3f5c0, "carddisk.device_40.1"),
        (0x3f5c0, 0x3f9b0, "cia.resource_39.1"),
        (0x3f9b0, 0x3fb50, "filesystem.resource_40.1"),
        (0x3fb50, 0x3fd34, "battmem.resource_39.2"),
        (0x3fd34, 0x3fe6c, "potgo.resource_37.4"),
        (0x3fe6c, 0x3ff1c, "misc.resource_37.1"),
        (0x3ff1c, 0x3ffe0, "wbtask_39.1"),
        (0x40008, 0x40350, "disk.resource_37.2"),
        (0x40350, 0x40944, "ramdrive_39.35"),
        (0x40944, 0x40de0, "mathffp.library_40.1"),
        (0x40de0, 0x41a60, "keymap.library_40.4"),
        (0x41a60, 0x42978, "romboot_40.1"),
        (0x42978, 0x4355c, "card.resource_40.4"),
        (0x4355c, 0x44634, "mathieeesingbas.lib_40.4"),
        (0x44634, 0x4633c, "trackdisk.device_40.1"),
        (0x4633c, 0x4876c, "icon.library_40.1"),
        (0x4876c, 0x4abe4, "ram-handler_39.4"),
        (0x4abe4, 0x4f0c4, "shell_40.2"),
        (0x4f0c4, 0x68a64, "intuition.library_40.85", 0x768a, 0xf7aa),
        (0x68a64, 0x6e5f8, "gadtools.library_40.4"),
        (0x6e5f8, 0x7fa00, "workbench.library_40.5", 0x398e, 0xec0a),
        (0x7fa00, 0x7fe24, "ramlib_40.2"),
    ]},
    {"title": "Kickstart 40.68 (A4000)", "machine": "A4000", "base": 0xF80000,
     "sha256": "71236ed62c85394a3ad7d0d8d65405bac7a10083e06ba6b82120dacc7a00fe9a",
     "mods": [
        (0x00000, 0x037c0, "exec_40.10(A4000)"),
        (0x037c0, 0x06974, "layers.library_40.1"),
        (0x06974, 0x06d64, "cia.resource_39.1"),
        (0x06d64, 0x07e04, "audio.device_37.10"),
        (0x07e04, 0x0a794, "scsi.device_40.12(A4000)"),
        (0x0a794, 0x0bda4, "bootmenu_40.5"),
        (0x0bda4, 0x0cb90, "timer.device_39.4"),
        (0x0cb90, 0x0cd74, "battmem.resource_39.2"),
        (0x0cd74, 0x0e3a8, "input_40.1"),
        (0x0e3a8, 0x0e46c, "wbtask_39.1"),
        (0x0e46c, 0x10c30, "con-handler_40.2"),
        (0x10c30, 0x148b4, "console.device_40.2"),
        (0x148b4, 0x14a54, "filesystem.resource_40.1"),
        (0x14a54, 0x1e660, "dos.library_40.3"),
        (0x1e660, 0x1e760, "bonus_40.1(A4000)"),
        (0x1e760, 0x24700, "filesystem_40.1", 0x47b4, 0x557c),
        (0x24700, 0x3db84, "graphics.lib_40.24(AGA)", 0x10254),
        (0x3db84, 0x3fffc, "ram-handler_39.4"),
        (0x40008, 0x40f20, "romboot_40.1", 0xc68),
        (0x40f20, 0x418dc, "utility.library_40.1(68020)"),
        (0x418dc, 0x41c24, "disk.resource_37.2"),
        (0x41c24, 0x42048, "ramlib_40.2"),
        (0x42048, 0x420f8, "misc.resource_37.1"),
        (0x420f8, 0x44528, "icon.library_40.1"),
        (0x44528, 0x449c4, "mathffp.library_40.1"),
        (0x449c4, 0x44fb8, "ramdrive_39.35"),
        (0x44fb8, 0x45924, "battclock.resource_39.3"),
        (0x45924, 0x49e04, "shell_40.2"),
        (0x49e04, 0x4a934, "expansion_40.2(A4000)"),
        (0x4a934, 0x4b7d8, "mathieeesingbas.lib_40.4(020)"),
        (0x4b7d8, 0x4d4e0, "trackdisk.device_40.1"),
        (0x4d4e0, 0x4e160, "keymap.library_40.4"),
        (0x4e160, 0x67b00, "intuition.library_40.85", 0x768a, 0xf7aa),
        (0x67b00, 0x6d694, "gadtools.library_40.4"),
        (0x6d694, 0x7ea9c, "workbench.library_40.5", 0x398e, 0xec0a),
        (0x7ea9c, 0x7ebd4, "potgo.resource_37.4"),
    ]},
    {"title": "Kickstart 40.60 (CD32)", "machine": "CD32", "base": 0xF80000,
     "sha256": "3586355514947b5ab48c8755dc004fab94f188b19e7bce491c8f9693499e830b",
     "mods": [
        (0x00000, 0x03804, "exec_40.9(CD32)"),
        (0x03804, 0x042dc, "expansion_40.2(CD32)"),
        (0x042dc, 0x05180, "mathieeesingbas.lib_40.4"),
        (0x05180, 0x1e65c, "graphics.lib_40.24(AGA)"),
        (0x1e65c, 0x28268, "dos.library_40.3", 0x6628),
        (0x28268, 0x2e208, "filesystem_40.1"),
        (0x2e208, 0x31e8c, "console.device_40.2"),
        (0x31e8c, 0x35040, "layers.library_40.1"),
        (0x35040, 0x37940, "scsi.device_40.4(CD32)"),
        (0x37940, 0x3a104, "con-handler_40.2"),
        (0x3a104, 0x3b71c, "bootmenu_40.5"),
        (0x3b71c, 0x3c7bc, "audio.device_37.10"),
        (0x3c7bc, 0x3d3a0, "card.resource_40.4"),
        (0x3d3a0, 0x3dd5c, "utility.library_40.1(68020)"),
        (0x3dd5c, 0x3e6c8, "battclock.resource_39.3"),
        (0x3e6c8, 0x3eff8, "carddisk.device_40.1"),
        (0x3eff8, 0x3f5ec, "ramdrive_39.35"),
        (0x3f5ec, 0x3fa88, "mathffp.library_40.1"),
        (0x3fa88, 0x3fe78, "cia.resource_39.1"),
        (0x3fe78, 0x4005c, "battmem.resource_39.2"),
        (0x4005c, 0x401fc, "filesystem.resource_40.1"),
        (0x401fc, 0x402ac, "misc.resource_37.1"),
        (0x402ac, 0x403e4, "potgo.resource_37.4"),
        (0x403e4, 0x4072c, "disk.resource_37.2"),
        (0x4072c, 0x40b50, "ramlib_40.2"),
        (0x40b50, 0x417d0, "keymap.library_40.4"),
        (0x417d0, 0x425bc, "timer.device_39.4"),
        (0x425bc, 0x434d4, "romboot_40.1"),
        (0x434d4, 0x44b08, "input_40.1"),
        (0x44b08, 0x46810, "trackdisk.device_40.1"),
        (0x46810, 0x48c40, "icon.library_40.1"),
        (0x48c40, 0x4b0b8, "ram-handler_39.4"),
        (0x4b0b8, 0x4f598, "shell_40.2"),
        (0x4f598, 0x68f38, "intuition.library_40.85", 0x768a, 0xf7aa),
        (0x68f38, 0x6eacc, "gadtools.library_40.4"),
        (0x6eacc, 0x7fed4, "workbench.library_40.5", 0x398e, 0xec0a),
        (0x7fed4, 0x7ff98, "wbtask_39.1"),
    ]},
]
