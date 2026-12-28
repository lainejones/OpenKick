#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# builds the RAM: test (and out/ram.mod when its source is there)
export PATH=/opt/amiga/bin:$PATH
cd "$(dirname "$0")/.."
make -s out/ramcmp out/rammisc 2>&1 | grep -E "error|warning" ; [ -d src/ram ] && make -s out/ram.mod 2>&1; ls -l out/ramcmp out/ram.mod 2>/dev/null
