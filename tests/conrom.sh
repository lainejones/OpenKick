#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# out/conh.rom: 3.1 for the A4000 with only our con-handler; out/conh12.rom and out/conh20.rom: the same for the A1200 and the A500
python tools/okrom.py build modules/A4000.40.68/layout.txt out/conh.rom --swap con-handler=out/conhand.mod | tail -1
python tools/okrom.py build modules/A1200.40.68/layout.txt out/conh12.rom --swap con-handler=out/conhand.mod | tail -1
python tools/okrom.py build modules/A2000.40.63/layout.txt out/conh20.rom --swap con-handler=out/conhand.mod | tail -1
