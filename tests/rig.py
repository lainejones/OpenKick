# SPDX-License-Identifier: MPL-2.0
"""rig.py - where the things are that the tests need and that are not in this repository. From the environment, or from tests/rig.json (ignored by
git; copy rig.example.json). `python tests/rig.py` shows what is set and what is missing."""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = {
    "COPPERLINE": "the Copperline emulator's program",
    "OK31": "a drawer with a bootable Workbench 3.1 (your own); its Startup-Sequence runs Test:autorun when that is there",
    "SYS32": "a drawer with OS 3.2, only for more test icons",
    "ROM32": "a 3.2 ROM image for the A4000, only for softtest.py",
}
_f = os.path.join(HERE, "rig.json")
_set = json.load(open(_f, encoding="utf-8")) if os.path.exists(_f) else {}


def get(key):
    return os.environ.get(key) or _set.get(key) or "(%s is not set, see tests/rig.py)" % key


if __name__ == "__main__":
    for k, what in KEYS.items():
        p = get(k)
        print("%-11s %-8s %s\n            %s" % (k, "ok" if os.path.exists(p) else "MISSING", p if os.path.exists(p) else "", what))
