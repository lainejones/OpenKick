#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""sa2bin.py IN.sa OUT.bin - Motorola's 68060SP images (dc.l lines) as plain binary, nothing changed."""
import re
import sys

hexes = [h for l in open(sys.argv[1], encoding="latin1") if re.match(r"\s+dc\.l\s", l) for h in re.findall(r"\$([0-9a-fA-F]+)", l)]
assert hexes and all(len(h) == 8 for h in hexes)
open(sys.argv[2], "wb").write(bytes.fromhex("".join(hexes)))
print("%s: %d bytes" % (sys.argv[2], 4 * len(hexes)))
