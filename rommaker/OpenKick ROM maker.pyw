# SPDX-License-Identifier: MPL-2.0
# double-click: the ROM maker's window (Windows, with Python from python.org)
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE if os.path.exists(os.path.join(HERE, "rommaker.py")) else os.path.join(HERE, "rommaker"))
import rommaker

sys.exit(rommaker.main(sys.argv[1:]))
