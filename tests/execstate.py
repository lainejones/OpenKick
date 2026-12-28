# SPDX-License-Identifier: MPL-2.0
"""execstate.py ROM [model cpu fpu chip board slow] - what exec leaves in memory: at the first module started in single task mode, and at the first one after exec's own.
Everything is read through the documented structures (exec/execbase.h, memory.h, tasks.h)."""
import struct, sys
import ctl

def residents(rom):
    d = open(rom, "rb").read(); base = 0x1000000 - len(d) if len(d) == 0x80000 else 0xf80000; r = []
    for i in range(0, len(d) - 26, 2):
        if d[i:i + 2] == b"\x4a\xfc" and struct.unpack(">I", d[i + 2:i + 6])[0] == base + i:
            fl, ver, ty, pri, name, ids, init = struct.unpack(">BBBbIII", d[i + 10:i + 26])
            e = lambda a: d[a - base:d.index(b"\0", a - base)].decode("latin1") if base <= a < base + len(d) else ""
            if fl & 128 and base <= init < base + len(d): init = struct.unpack(">I", d[init - base + 12:init - base + 16])[0]
            r.append((pri, fl, e(name), base + i, init))
    return sorted(r, key=lambda x: (-x[0], x[3]))

F = [("LibNode", 0, 34), ("SoftVer", 34, 2), ("LowMemChkSum", 36, 2), ("ChkBase", 38, 4), ("ColdCapture", 42, 4), ("CoolCapture", 46, 4), ("WarmCapture", 50, 4), ("SysStkUpper", 54, 4), ("SysStkLower", 58, 4),
     ("MaxLocMem", 62, 4), ("DebugEntry", 66, 4), ("DebugData", 70, 4), ("AlertData", 74, 4), ("MaxExtMem", 78, 4), ("ChkSum", 82, 2)] + [("IntVec%d" % k, 84 + 12 * k, 12) for k in range(16)] + \
    [("ThisTask", 276, 4), ("IdleCount", 280, 4), ("DispCount", 284, 4), ("Quantum", 288, 2), ("Elapsed", 290, 2), ("SysFlags", 292, 2), ("IDNestCnt", 294, 1), ("TDNestCnt", 295, 1), ("AttnFlags", 296, 2), ("AttnResched", 298, 2),
     ("ResModules", 300, 4), ("TaskTrapCode", 304, 4), ("TaskExceptCode", 308, 4), ("TaskExitCode", 312, 4), ("TaskSigAlloc", 316, 4), ("TaskTrapAlloc", 320, 2)] + \
    [(n, 322 + 14 * k, 14) for k, n in enumerate("MemList ResourceList DeviceList IntrList LibList PortList TaskReady TaskWait".split())] + [("SoftInt%d" % k, 434 + 16 * k, 16) for k in range(5)] + \
    [("LastAlert", 514, 16), ("VBlankFreq", 530, 1), ("PowerSupplyFreq", 531, 1), ("SemaphoreList", 532, 14), ("KickMemPtr", 546, 4), ("KickTagPtr", 550, 4), ("KickCheckSum", 554, 4), ("Pad0", 558, 2), ("LaunchPoint", 560, 4),
     ("RamLibPrivate", 564, 4), ("EClockFrequency", 568, 4), ("CacheControl", 572, 4), ("TaskID", 576, 4), ("Reserved1", 580, 20), ("MMULock", 600, 4), ("Reserved2", 604, 12), ("MemHandlers", 616, 12), ("MemHandler", 628, 4)]

def nodes(m, l):
    a = m.l(l); k = 0
    while k < 60 and m.l(a): yield a; a = m.l(a); k += 1

def show(m, title):
    print("==== " + title); e = m.l(4); print("ExecBase %08x" % e)
    d = m.mem(e, 640)
    for n, o, s in F: print("%-16s %s" % (n, " ".join(d[o:o + s][k:k + 4].hex() for k in range(0, s, 4))))
    v = m.mem(0, 256); print("vectors:"); [print("  %02x: %s" % (k, " ".join(v[k + j:k + j + 4].hex() for j in range(0, 32, 4)))) for k in range(0, 256, 32)]
    for a in nodes(m, e + 322):
        h = m.mem(a, 32); print("mem %08x type %d pri %d %s attr %04x first %08x lower %08x upper %08x free %08x" % (a, h[8], struct.unpack("b", h[9:10])[0], m.s(struct.unpack(">I", h[10:14])[0]), *struct.unpack(">HIIII", h[14:32])))
        c = struct.unpack(">I", h[16:20])[0]
        while c: n, b = struct.unpack(">II", m.mem(c, 8)); print("    free %08x %08x" % (c, b)); c = n
    for n, o in (("lib", 378), ("dev", 350), ("res", 336), ("port", 392), ("intr", 364), ("sem", 532), ("memhandler", 616)):
        for a in nodes(m, e + o): h = m.mem(a, 34); print("%s %08x type %d pri %d %s  %s" % (n, a, h[8], h[9], m.s(struct.unpack(">I", h[10:14])[0]), h[14:34].hex() if n in ("lib", "dev") else ""))
    for w, l in (("this", [m.l(e + 276)]), ("ready", list(nodes(m, e + 406))), ("wait", list(nodes(m, e + 420)))):
        for a in l:
            if a: h = m.mem(a, 92); print("task %s %08x %s" % (w, a, m.s(struct.unpack(">I", h[10:14])[0]))); print("    " + " ".join(h[k:k + 4].hex() for k in range(8, 92, 4)))
    r = m.l(e + 300); t = []
    while len(t) < 90:
        x = m.l(r); r += 4
        if not x: break
        if x & 0x80000000: r = x & 0x7fffffff; continue
        t.append("%08x" % x)
    print("ResModules %d: %s" % (len(t), " ".join(t)))
    print("jump table: " + " ".join("%x:%s" % (6 * k, m.mem(e - 6 * k, 6).hex()) for k in (1, 5, 13, 14, 20, 83, 105, 131, 135, 137, 138)))
    print("custom intenar %04x dmaconr %04x" % (m.w(0xdff01c), m.w(0xdff002)))

if __name__ == "__main__":
    a = sys.argv[1:]; kw = dict(zip(("model", "cpu", "fpu", "chip", "board", "slow"), a[1:]))
    if "fpu" in kw: kw["fpu"] = kw["fpu"] == "1"
    for k in ("board", "slow"):
        if kw.get(k) == "-": kw[k] = ""
    R = residents(a[0]); x = [r for r in R if r[2] == "exec.library"][0]
    first = [r for r in R if r[1] & 2 and r is not x][0]; after = [r for r in R if r[1] & 1 and r[0] <= x[0]][0]
    print("residents: " + "; ".join("%d/%02x %s" % (r[0], r[1], r[2]) for r in R))
    m = ctl.Machine(a[0], **kw)
    try:
        for r in (first, after):
            if not m.reach(r[4]): print("does not get to " + r[2]); break
            print(r[2]); g = m("regs.get"); print(str(g.get("result", g))[:900]); show(m, r[2])
    finally: m.close()
