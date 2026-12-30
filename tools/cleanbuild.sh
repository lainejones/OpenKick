#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# cleanbuild.sh HEAD.tar OUT - under Linux/WSL, before a release: unpacks the sources (git archive -o out/head.tar HEAD), makes everything in a new folder and says which
# modules in OUT are not the same. `make` does not notice changed headers of the compiler's own tree (out/inc), so OUT can hold modules older than the sources.
export PATH=/opt/amiga/bin:$PATH
t=$(realpath "$1") o=$(realpath "$2") d=$(mktemp -d) || exit 1
[ -f "$t" ] && [ -d "$o/inc" ] || { sed -n 3,4p "$0"; exit 1; }
cd "$d" && mkdir out && tar xf "$t" && cp -r "$o/inc" out/ || exit 1
make -j8 all > make.log 2>&1 || { tail -5 make.log; echo "make failed, see $d/make.log"; exit 1; }
n=0 bad=0
for f in out/*.mod out/*.raw out/*.library out/*.020 out/*.000; do
	[ -f "$f" ] && [ -f "$o/${f#out/}" ] || continue
	n=$((n + 1)); cmp -s "$f" "$o/${f#out/}" || { bad=$((bad + 1)); echo "differs: ${f#out/}"; }
done
echo "$n modules compared, $bad differ; clean ones in $d/out"
[ $bad = 0 ]
