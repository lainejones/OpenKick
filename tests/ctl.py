# SPDX-License-Identifier: MPL-2.0
"""ctl.py - a Copperline driven from Python, over its control port with copperline-ctl. Several at the same time are fine.
    m = ctl.Machine(rom, model="A4000", cpu="68030", chip="2M", fast="8M"); m.until(pc=0xf80000); m.mem(4, 4); m.close()"""
import json, os, subprocess, tempfile, time
import rig

EXE = rig.get("COPPERLINE")
CTL = os.path.join(os.path.dirname(EXE), "copperline-ctl.exe")

class Machine:
    def __init__(self, rom, model="A4000", cpu="68030", fpu=True, chip="2M", board="8M", slow="", more="", args=(), disk=None):
        self.dir = tempfile.mkdtemp(prefix="ctl", dir=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out", "tmp"))
        t = 'rom = "%s"\n%s\n[machine]\nprofile = "%s"\n[cpu]\nmodel = "%s"\nfpu = %s\n[memory]\nchip = "%s"\n' % (os.path.abspath(rom).replace("\\", "/"), more, model, cpu, str(fpu).lower(), chip)
        if board: t += 'motherboard = "%s"\n' % board
        if slow: t += 'slow = "%s"\n' % slow
        if disk:                                # a drawer as Workbench:, to start from
            t += '[[filesys]]\npath = "%s"\nvolume = "OpenBench"\nbootpri = 6\n' % os.path.abspath(disk).replace("\\", "/")
        cfg = os.path.join(self.dir, "m.toml"); open(cfg, "w").write(t if not rom.endswith(".toml") else open(rom).read())      # or a ready configuration
        info = os.path.join(self.dir, "info.json")
        self.p = subprocess.Popen([EXE, "--control", ":0", "--control-info", info, "--noaudio", "--config", cfg, *args], stdout=open(os.path.join(self.dir, "log"), "w"), stderr=subprocess.STDOUT)
        for k in range(100):
            if os.path.exists(info) and os.path.getsize(info): break
            if self.p.poll() is not None: raise RuntimeError(open(os.path.join(self.dir, "log")).read()[-500:])
            time.sleep(0.1)
        self.c = subprocess.Popen([CTL, "--info", info, "--repl"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def __call__(self, method, **p):
        self.c.stdin.write(method + " " + json.dumps(p) + "\n"); self.c.stdin.flush()
        t = ""
        while True:
            l = self.c.stdout.readline()
            if not l: raise RuntimeError("connection gone: " + t[-300:])
            t += l
            try: return json.loads(t[t.index("{"):])
            except ValueError: pass

    def until(self, **p): return self("run_until", **p)
    def reach(self, pc, seconds=8):
        """on until pc, at most to this second of the machine's time"""
        b = self("break.add", kind="pc", addr=pc)["result"]["id"]; r = self("run_until", seconds=seconds).get("result", {}); self("break.remove", id=b)
        return r.get("pc") == pc
    def mem(self, a, n): r = self("mem.read", addr=a, len=n); return bytes.fromhex(r.get("data") or r["result"]["data"])
    def l(self, a): return int.from_bytes(self.mem(a, 4), "big")
    def w(self, a): return int.from_bytes(self.mem(a, 2), "big")
    def s(self, a, n=60): return self.mem(a, n).split(b"\0")[0].decode("latin1") if a else ""
    def close(self):
        for p in (self.c, self.p):
            try: p.kill()
            except OSError: pass
