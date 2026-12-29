# SPDX-License-Identifier: MPL-2.0
# double-click, or drop a ROM file on it: the ROM tool's window (Windows, with Python from python.org)
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE if os.path.exists(os.path.join(HERE, "romsplit.py")) else os.path.join(HERE, "rommaker"))
import romtool_gui

sys.exit(romtool_gui.main(sys.argv[1:3]))
