#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ideuae12.py ROM - config "OpenKick ide a1200": an A1200 that boots from its motherboard's IDE port, everything else as ideuae.py.
Then run it, and: python ideuae.py compare a1200"""
import os
import re
import sys

import ideuae
import mkuae

ideuae.MACHINES["a1200"] = ("030", sys.argv[1], False)
ideuae.make(["a1200"])
f = os.path.join(mkuae.DST, "OpenKick ide a1200.uae")
t = open(f, encoding="latin1").read()
for k, v in dict(chipset_compatible="A1200", ide="a600/a1200", chipmem_size="4", a3000mem_size="0", mbresmem_size="0", fastmem_size="8", ksmirror_a8="false", ramsey="-1", fatgary="-1",
                 gayle="true", rtc="none").items():
    t = re.sub(r"(?m)^%s=.*\n" % k, "", t) + "%s=%s\n" % (k, v)
open(f, "w", encoding="latin1", newline="\r\n").write(t.replace("\r", ""))
