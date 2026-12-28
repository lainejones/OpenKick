#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""mktestpack.py IMAGES NAME OUT.zip HOME - the archive for testers: the images of tools/release.sh, SoftKick and its parts, docs/testing.md as README.txt, licences and checksums.
HOME: the web address the repositories OpenKick and IDESCSI are at.
IDESCSI (in ../IDESCSI, or IDESCSI in the environment) gives its licence and the commit its driver was built from: COMMIT= names another one.
Only images whose modules are all ours may go in: tests/left31.py looks."""
import hashlib
import os
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IDE = os.environ.get("IDESCSI", os.path.join(os.path.dirname(ROOT), "IDESCSI"))
DATE = (2027, 1, 1, 0, 0, 0)


def rd(*p):
    return open(os.path.join(*p), "rb").read()


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    images, name, out, home = sys.argv[1:]
    commit = os.environ.get("COMMIT") or subprocess.run(["git", "-C", IDE, "rev-parse", "--short", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
    f = {}
    for m in ("a500", "a2000", "a1200", "a4000", "cd32"):
        x = rd(images, "OpenKick-%s.rom" % m)
        if len(x) != 0x80000 or x[:4] != b"\x11\x14\x4e\xf9":
            sys.exit("%s: not an image" % m)
        f["OpenKick-%s.rom" % m] = x
    for n, p in (("SoftKick", "out/SoftKick"), ("OkMMU", "out/OkMMU"), ("okmmu.library", "out/okmmu.library"), ("DualBoot", "disk/DualBoot")):
        f["OpenKick/" + n] = rd(ROOT, p).replace(b"\r\n", b"\n") if n == "DualBoot" else rd(ROOT, p)
    f["LICENSE-MPL-2.0.txt"] = rd(ROOT, "LICENSE")
    f["LICENSE-GPL-3.0.txt"] = rd(IDE, "LICENSE")
    if b"GNU GENERAL PUBLIC LICENSE" not in f["LICENSE-GPL-3.0.txt"]:
        sys.exit("IDESCSI/LICENSE is not the GPL")
    t = rd(ROOT, "docs/testing.md").replace(b"\r\n", b"\n").decode()
    for a, b in (("source: this repository", "source: %s/OpenKick" % home), ("source: the IDESCSI project", "source: %s/IDESCSI/tree/%s" % (home, commit)), ("in the repository", "in %s/OpenKick" % home)):
        if t.count(a) != 1:
            sys.exit("docs/testing.md: %s" % a)
        t = t.replace(a, b)
    f["README.txt"] = ("Version: %s\n\n" % name).encode() + t.encode()
    f["SHA256SUMS.txt"] = "".join("%s  %s\n" % (hashlib.sha256(f[n]).hexdigest(), n) for n in sorted(f)).encode()
    top = "OpenKick-%s/" % name
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for n in sorted(f):
            i = zipfile.ZipInfo(top + n, DATE)
            i.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(i, f[n])
    print("%s: %d files, %d KB, sha256 %s" % (out, len(f), os.path.getsize(out) // 1024, hashlib.sha256(open(out, "rb").read()).hexdigest()))


if __name__ == "__main__":
    main()
