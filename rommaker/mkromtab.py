#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""mkromtab.py OUT.h - the tables of tools/kickroms.py and rommaker.py for the Amiga's RomMaker (amiga/), so that both know the same."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rommaker as rm
import kickroms


def q(s):
    return '"%s"' % s.replace("\\", "\\\\").replace('"', '\\"')


def main(out):
    o = ["/* SPDX-License-Identifier: MPL-2.0 */", "/* made by rommaker/mkromtab.py: do not edit */"]
    m = list(rm.MACHINES)
    o.append("const char *const machine_key[] = {%s};" % ", ".join(map(q, m)))
    o.append("const char *const machine_title[] = {%s};" % ", ".join(map(q, rm.MACHINES.values())))
    o.append("const char *const machine_socket[][2] = {%s};" % ", ".join("{%s}" % (", ".join(map(q, rm.SOCKETS[x])) if x in rm.SOCKETS else "0, 0") for x in m))
    o.append("const char *const cpu_key[] = {%s};" % ", ".join(map(q, rm.CPUS)))
    o.append("const char *const cpu_title[] = {%s};" % ", ".join(map(q, rm.CPUS.values())))
    for i, k in enumerate(kickroms.ROMS):
        o.append("static const struct KickMod kick%d[] = {" % i)
        for a, b, name, *no in k["mods"]:
            assert len(no) <= 2
            o.append("\t{0x%x, 0x%x, %s, {%s}}," % (a, b, q(name), ", ".join("0x%x" % x for x in (no + [0, 0])[:2])))
        o.append("};")
    o.append("const struct KickRom kick_roms[] = {")
    for i, k in enumerate(kickroms.ROMS):
        h = bytes.fromhex(k["sha256"])
        o.append("\t{%s, %d, {%s}, kick%d, %d}," % (q(k["title"]), m.index(k["machine"]), ", ".join("0x%02x" % x for x in h), i, len(k["mods"])))
        assert k["base"] == 0xF80000
    o.append("};\nconst int kick_count = %d;" % len(kickroms.ROMS))
    o.append("const struct Ours ours_table[] = {")
    for new, t in ((0, rm.OURS), (1, rm.NEW)):
        for name, l in t.items():
            for f, machines, cpu, remark in l:
                o.append("\t{%s, %s, 0x%x, %d, %s, %d, %d}," % (q(name), q(f), sum(1 << m.index(x) for x in machines), rm.need(cpu), q(remark), new,
                                                                  f in rm.PACKED_INSIDE))
    o.append("\t{0}\n};")
    o.append("const struct Seen seen_table[] = {%s {0}};" % " ".join("{%s, %d}," % (q(a), b) for a, b in rm.SEEN.items()))
    o.append("const struct Preset preset_table[] = {")
    for name, machines, use, packed, place in rm.PRESET:
        o.append("\t{%s, 0x%x, %d, %d, %d}," % (q(name), sum(1 << (m + ["A500"]).index(x) for x in machines), use == "out", packed, {None: 0, "up": 1, "down": 2}[place]))
    o.append("\t{0}\n};")
    o.append("const char *const spare_table[][2] = {\n%s\n\t{0, 0}\n};" % "\n".join("\t{%s, %s}," % (q(a), q(b)) for a, b in rm.SPARE.items()))
    o.append("const char *const pack_tried[] = {%s, 0};" % ", ".join(map(q, rm.PACK_TRIED)))
    o.append("const char *const pack_booted[] = {%s, 0};" % ", ".join(map(q, rm.PACK_BOOTED)))
    o.append("const struct Format formats[] = {")
    formats = {n: f for n, f in rm.FORMATS.items() if n != "cd32"}  # not in the Amiga program yet
    for n, f in formats.items():
        o.append("\t{%s, %s, %s, %d, %d, %d}," % (q(n), q(f["title"]), q(f["tail"]), f["swap"], f["split"], 1024 in f["sizes"]))
    o.append("};\nconst int format_count = %d;" % len(formats))
    with open(out, "w", newline="\n") as f:
        f.write("\n".join(o) + "\n")


if __name__ == "__main__":
    main(sys.argv[1])
