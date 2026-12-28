#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""sp040.py ROM [MACHINE ...] | uae ROM | show - ok040.library (docs/cpu040.md): sp060.py with a 68040.

The real test is WinUAE ("OpenKick sp040", "OpenKick sp040mmu"): only there a 68040 lacks its instructions. In Copperline it has them all.
"OpenKick sp040fix" has the build of uae040.py, which gives way to WinUAE's own mistakes: what is right only there is WinUAE's.
"""
import sp060

if __name__ == "__main__":
    sp060.main()
