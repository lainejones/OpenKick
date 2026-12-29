#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""mkmodtab.py OUT.h - modtable.json, the modules the ROM tool knows, for the Amiga's RomTool (amiga/split.c). Nothing of a ROM is in it."""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def q(s):
    return '"%s"' % "".join(c if 32 <= ord(c) < 127 and c not in '"\\?' else "\\%03o" % ord(c) for c in s)


def main(out):
    o = ["/* SPDX-License-Identifier: MPL-2.0 */", "/* made by rommaker/mkmodtab.py: do not edit */"]
    lists, rows = {}, []

    def places(l):
        assert all(x % 2 == 0 for x in l)
        if not l:
            return "0, 0"
        return "places%d, %d" % (lists.setdefault(tuple(l), len(lists)), len(l))
    for name, ids, length, tag, dig, no, yes in json.load(open(os.path.join(HERE, "modtable.json"), encoding="utf-8"))["modules"]:
        rows.append("\t{%s, %s, %d, %d, 0x%s, %s, %s}," % (q(name), q(ids), length, tag, dig, places(no), places(yes)))
    o += ["static const int places%d[] = {%s};" % (i, ", ".join(map(str, l))) for l, i in lists.items()]
    o += ["const struct Known known_table[] = {"] + rows + ["};", "const int known_count = %d;" % len(rows)]
    with open(out, "w", newline="\n") as f:
        f.write("\n".join(o) + "\n")


if __name__ == "__main__":
    main(sys.argv[1])
