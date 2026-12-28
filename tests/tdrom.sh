#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# out/tdr.rom: 3.1 for the A4000 with only our trackdisk.device; out/tdr12.rom and out/tdr20.rom: the same for the A1200 and the A500
python tools/okrom.py build modules/A4000.40.68/layout.txt out/tdr.rom --swap trackdisk.device=out/trackdisk.mod | tail -1
python tools/okrom.py build modules/A1200.40.68/layout.txt out/tdr12.rom --swap trackdisk.device=out/trackdisk.mod | tail -1
python tools/okrom.py build modules/A2000.40.63/layout.txt out/tdr20.rom --swap trackdisk.device=out/trackdisk.mod | tail -1
