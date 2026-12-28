#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""setdate.py [D.M.YYYY] - the date in the version string of every module and disk library: one date for a release (default 1.1.2027). The disk tools have versions of their own."""
import glob
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src")
OWN = {"diskdefrag", "diskrepair", "disksetup"}
new = sys.argv[1] if len(sys.argv) > 1 else "1.1.2027"
if not re.fullmatch(r"\d{1,2}\.\d{1,2}\.\d{4}", new):
    sys.exit(__doc__)
n = 0
for f in sorted(glob.glob(ROOT + "/**/*.[cSh]", recursive=True)):
    if os.path.relpath(f, ROOT).replace("\\", "/").split("/")[0] in OWN:
        continue
    s = open(f, encoding="utf8", newline="").read()
    # only version strings: name, version, date in brackets
    t = re.sub(r'(\b[\w.\-]+ \d+\.\d+ \()\d{1,2}\.\d{1,2}\.\d{4}(\))', lambda m: m.group(1) + new + m.group(2), s)
    if t != s:
        open(f, "w", encoding="utf8", newline="").write(t)
        n += 1
        print(os.path.relpath(f, ROOT))
print("%d files: %s" % (n, new))
