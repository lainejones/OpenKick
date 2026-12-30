#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""uae040.py - out/uae040/ok040.library: ok040.library for WinUAE 6.1 ONLY, never for a real 68040 (docs/cpu040.md).

WinUAE handles three things of the 68040's FPU frames differently from what Motorola's package expects. This build gives way in
exactly those places. If a result is wrong with the real library and right with this one, WinUAE is the reason.
"""
import glob
import os
import re
import shutil
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DST = os.path.join(ROOT, "out", "uae040")
EDITS = [
    # ETE15/FPTE15: the package sets them for every exponent up to $3FFF, WinUAE takes them for "negative" and shifts the number to 0
    ("res_func.s", r"\nfix_stk:\n", "\nfix_stk:\n\tbtst\t#6,%a6@(ETEMP)\n\tbnes\t70f\n\tbclr\t#4,%a6@(STAG)\n70:\tbtst\t#6,%a6@(FPTEMP)\n\tbnes\t71f\n\tbclr\t#4,%a6@(DTAG)\n71:\n"),
    # FMOVE to memory with underflow: the number is in ETEMP, the package reads FPTEMP
    ("x_unfl.s", r"(\n\tlea\t+%a6@\(FPTEMP\),%a0[^\n]*)", "\\1\n\tbfextu\t%a6@(CMDREG1B){#0:#3},%d1\n\tcmpib\t#3,%d1\n\tbnes\t77f\n\tlea\t%a6@(ETEMP),%a0\n77:"),
    # the workaround for bug 1384 saves and restores the frame once more; WinUAE loses the waiting exception by that
    ("gen_except.s", r"\n\tbsr[a-z]*\tbug1384[^\n]*", "\n\tnop"),
]


def main():
    shutil.rmtree(DST, ignore_errors=True)
    shutil.copytree(os.path.join(ROOT, "out", "fpsp040"), DST)
    for f, a, b in EDITS:
        p = os.path.join(DST, f)
        s, n = re.subn(a, b, open(p, encoding="latin1").read())
        assert n == 1, (f, n)
        open(p, "w", encoding="latin1", newline="\n").write(s)
    r = "/mnt/" + ROOT[0].lower() + ROOT[2:].replace("\\", "/")
    s = " ".join("out/uae040/" + os.path.basename(f) for f in sorted(glob.glob(os.path.join(DST, "*.s"))))
    subprocess.run(["wsl", "-e", "bash", "-lc", "export PATH=/opt/amiga/bin:$PATH; cd %s && m68k-amigaos-gcc -m68040 -nostdlib -s -Wa,-Iout/uae040 -o out/uae040/ok040.library "
                    "src/cpu040/ok040.S src/cpu040/skel040.S third_party/m68040fpsp/copyright.s %s src/cpu040/end.S" % (r, s)], check=True)


if __name__ == "__main__":
    main()
