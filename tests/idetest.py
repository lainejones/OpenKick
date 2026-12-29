#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""idetest.py ROM:MODEL:CPU[:none|odd]... - start from an IDE disk in Copperline: a file onto the disk and back, IDESCSI's flysuite, odd addresses (tests/ideodd.c; "odd": 3.1's driver crashes there with a
68000), the speed (tests/devspeed.c). none: an empty port and a start from the host's drive. Disk: out/ide31.hdf (tests/mkidedisk.sh) or IDEDISK, 3.2 needs one of its own. EXTENDED=file: the CD32's other ROM"""
import concurrent.futures as cf, os, re, shutil, sys
import boottest as b
HD = os.path.join(b.OUT, "tmp", "idetest"); SUITE = os.environ.get("FLYSUITE", r"C:\Amiga\IDESCSI-test\IDT\flysuite")
NONE = "Version >Test:v.txt\nVersion scsi.device FULL >>Test:v.txt\nInfo >>Test:v.txt\nAvail >>Test:v.txt\nEcho >>Test:v.txt done\n"
AUTO = """FailAt 30
Stack 40000
Version >Test:v.txt
Version scsi.device FULL >>Test:v.txt
Info >>Test:v.txt
Copy Test:pay SYS:pay1
Copy SYS:pay1 Test:back
Delete >NIL: SYS:pay1
%sTest:flysuite DEVICE=scsi.device UNIT=0 TESTS=conf,big,edge >Test:fly.txt
Test:devspeed OKB0 1 >Test:speed.txt
Echo >>Test:v.txt done
"""
def one(a):
    p = a.split(":"); p = [":".join(p[:2])] + p[2:] if len(p[0]) == 1 else p; rom, model, cpu, mode = (p + [""])[:4]; name = "ide-%s-%s-%s%s" % (os.path.basename(rom)[:-4], model, cpu, mode); hd = os.path.join(HD, name + ".hdf").replace("\\", "/")
    m = [('profile = "A4000"', 'profile = "%s"' % model)]
    if model != "A4000": m.append(('motherboard = "8M"\n', 'fast = "4M"\n' if model not in ("A1200", "A600") else ""))
    if model == "A500": m.append(('chip = "2M"', 'chip = "1M"'))
    if model == "CD32": pre = 'extended_rom = "%s"\n' % os.path.abspath(os.environ["EXTENDED"]).replace("\\", "/"); m.append(("\n[machine]", "\n" + pre + "\n[machine]"))
    if mode == "none": m.append(("\n[machine]", "\n[machine]\nrom_scsi_device_disable = false"))
    else: shutil.copy(os.environ.get("IDEDISK") or os.path.join(b.OUT, "ide31.hdf"), hd); m += [('volume = "OpenBench"\nbootpri = 6', 'volume = "Hostsys"\nbootpri = -100'), ("\n[machine]", '\n[ide]\nmaster = "%s"\n\n[machine]' % hd)]
    d = b.boot(rom, name, NONE if mode == "none" else AUTO % ("" if mode == "odd" else "Test:ideodd >Test:odd.txt scsi.device 0 95000\n"), [os.path.join(HD, "pay"), os.path.join(b.OUT, "ideodd"), os.path.join(b.OUT, "devspeed"), SUITE], 280, cpu=cpu, fpu=False, machine=m, done=("v.txt", "done"), limit=150)
    g = lambda f: open(os.path.join(d, f), "rb").read() if os.path.exists(os.path.join(d, f)) else b""
    t = lambda f: g(f).decode("latin1"); fly = t("fly.txt")
    return "== " + a + "\n  " + "\n  ".join([l for l in t("v.txt").splitlines() if re.match("Kick|scsi|OKB|OKS|total|done", l)] or ["DID NOT START"]) + ("" if mode == "none" else "\n  1 MB to the disk and back: %s\n  suite: %d PASS %d FAIL %s\n  %s\n  %s" % (
        "right" if g("back") == g("pay") else "WRONG", fly.count("PASS"), fly.count("FAIL"), [l.strip()[:70] for l in fly.splitlines() if "FAIL" in l][:12], " | ".join(t("odd.txt").splitlines()), "\n  ".join(t("speed.txt").splitlines())))
if __name__ == "__main__":
    os.makedirs(HD, exist_ok=True); open(os.path.join(HD, "pay"), "wb").write(os.urandom(1 << 20))
    with cf.ThreadPoolExecutor(8) as ex:
        for r in ex.map(one, sys.argv[1:]): print(r, flush=True)
