// SPDX-License-Identifier: MPL-2.0
// rom.js - puts an OpenKick image together in the browser. The same steps, in the same order, with the same messages as tools/okrom.py and
// rommaker/rommaker.py: change both. tests/webtest.py compares them byte for byte. Its tables come from those programs (mkweb.py).
"use strict";
const Rom = (() => {
  const HALF = 0x40000, SIZE = 0x80000, FOOTER = 24, SPLIT_HDR = 8;

  class RomError extends Error {}
  const die = m => { throw new RomError(m); };

  // ---- bytes
  const be16 = (d, o) => d[o] << 8 | d[o + 1];
  const be32 = (d, o) => (d[o] << 24 | d[o + 1] << 16 | d[o + 2] << 8 | d[o + 3]) >>> 0;
  const put16 = (d, o, v) => { d[o] = v >>> 8; d[o + 1] = v; };
  const put32 = (d, o, v) => { d[o] = v >>> 24; d[o + 1] = v >>> 16; d[o + 2] = v >>> 8; d[o + 3] = v; };
  const hex = (v, n) => v.toString(16).padStart(n, "0");
  const round4 = n => n + 3 & ~3;
  const same = (a, b) => a.length === b.length && a.every((x, i) => x === b[i]);
  const sum = (list, f) => list.reduce((n, x) => n + f(x), 0);
  const key = name => name.split("_", 1)[0];

  function fromBase64(s) {
    const t = atob(s), d = new Uint8Array(t.length);
    for (let i = 0; i < t.length; i++) d[i] = t.charCodeAt(i);
    return d;
  }

  function swab(d) {
    const b = new Uint8Array(d.length);
    for (let i = 0; i + 1 < d.length; i += 2) { b[i] = d[i + 1]; b[i + 1] = d[i]; }
    return b;
  }

  function twice(d) {
    const b = new Uint8Array(2 * d.length);
    b.set(d); b.set(d, d.length);
    return b;
  }

  const CRC = Uint32Array.from({length: 256}, (_, i) => {
    for (let k = 0; k < 8; k++) i = i & 1 ? 0xEDB88320 ^ i >>> 1 : i >>> 1;
    return i;
  });
  function crc32(d) {
    let c = ~0;
    for (const x of d) c = CRC[(c ^ x) & 255] ^ c >>> 8;
    return ~c >>> 0;
  }

  // crypto.subtle is missing on a page that comes by plain http
  const K = [];
  for (let n = 2; K.length < 64; n++) {
    let prime = true;
    for (let i = 2; i * i <= n; i++) if (n % i === 0) prime = false;
    if (prime) K.push([frac(Math.sqrt(n)), frac(Math.cbrt(n))]);
  }
  function frac(x) { return (x - Math.floor(x)) * 0x100000000 | 0; }
  function sha256(data) {
    const h = K.slice(0, 8).map(k => k[0]), w = new Int32Array(64);
    const d = new Uint8Array((data.length + 72) >> 6 << 6);
    d.set(data); d[data.length] = 0x80;
    put32(d, d.length - 4, data.length * 8);                    // files here are far below 512 MB
    const r = (x, n) => x >>> n | x << 32 - n;
    for (let p = 0; p < d.length; p += 64) {
      for (let i = 0; i < 16; i++) w[i] = be32(d, p + 4 * i);
      for (let i = 16; i < 64; i++) {
        const a = w[i - 15], b = w[i - 2];
        w[i] = w[i - 16] + w[i - 7] + (r(a, 7) ^ r(a, 18) ^ a >>> 3) + (r(b, 17) ^ r(b, 19) ^ b >>> 10);
      }
      let [a, b, c, e4, e, f, g, x] = h;
      for (let i = 0; i < 64; i++) {
        const t = x + (r(e, 6) ^ r(e, 11) ^ r(e, 25)) + (e & f ^ ~e & g) + K[i][1] + w[i] | 0;
        const u = (r(a, 2) ^ r(a, 13) ^ r(a, 22)) + (a & b ^ a & c ^ b & c) | 0;
        x = g; g = f; f = e; e = e4 + t | 0; e4 = c; c = b; b = a; a = t + u | 0;
      }
      [a, b, c, e4, e, f, g, x].forEach((v, i) => { h[i] = h[i] + v | 0; });
    }
    return h.map(v => hex(v >>> 0, 8)).join("");
  }

  // ---- Amiga executables with one hunk -> {code, rel}
  function hunkRead(d, what) {
    const l = o => o >= 0 && o + 4 <= d.length ? be32(d, o) : die(what + ": the file is cut short");
    const w = o => o >= 0 && o + 2 <= d.length ? be16(d, o) : die(what + ": the file is cut short");
    if (d.length < 24 || l(0) !== 0x3F3) die(what + ": not an Amiga executable");
    if (l(4) !== 0) die(what + ": resident library names in the header");
    if (l(8) !== 1) die(`${what}: ${l(8)} hunks - a ROM module must be one CODE hunk without BSS`);
    const size = (l(20) & 0x3FFFFFFF) * 4, rel = [];
    let p = 24, code = null;
    scan: while (p < d.length) {
      const t = l(p) & 0x3FFFFFFF;
      p += 4;
      switch (t) {
        case 0x3E9: case 0x3EA: {                               // CODE, DATA
          const n = l(p) * 4;
          if (p + 4 + n > d.length) die(what + ": the file is cut short");
          code = d.slice(p + 4, p + 4 + n);
          p += 4 + n;
          break;
        }
        case 0x3EC:                                             // RELOC32
          for (let n; p += 4, n = l(p - 4);) {
            if (l(p) !== 0) die(what + ": relocation to another hunk");
            if (p + 4 + 4 * n > d.length) die(what + ": the file is cut short");
            for (let i = 1; i <= n; i++) rel.push(l(p + 4 * i));
            p += 4 + 4 * n;
          }
          break;
        case 0x3F7: case 0x3FC: {                               // DREL32, RELOC32SHORT
          const start = p;
          for (let n; p += 2, n = w(p - 2);) {
            if (w(p) !== 0) die(what + ": relocation to another hunk");
            for (let i = 1; i <= n; i++) rel.push(w(p + 2 * i));
            p += 2 + 2 * n;
          }
          p += (p - start) % 4;
          break;
        }
        case 0x3F0:                                             // SYMBOL
          while (l(p)) p += 4 * (l(p) & 0xFFFFFF) + 8;
          p += 4;
          break;
        case 0x3F1: p += 4 + 4 * l(p); break;                   // DEBUG
        case 0x3F2: break scan;
        default: die(`${what}: hunk type $${hex(t, 1)} is not supported`);
      }
    }
    if (!code) die(what + ": no code");
    if (size > code.length) die(`${what}: has ${size - code.length} bytes of BSS - a ROM module cannot have any`);
    for (const r of rel) if (r + 4 > code.length || be32(code, r) > code.length) die(`${what}: bad relocation at $${hex(r, 1)}`);
    return {code, rel: rel.sort((a, b) => a - b)};
  }

  // ---- images
  function checksum(d) {
    let total = 0;
    for (let i = 0; i < d.length; i += 4) {
      if (i === d.length - FOOTER) continue;
      total += be32(d, i);
      if (total > 0xFFFFFFFF) total -= 0xFFFFFFFF;
    }
    return 0xFFFFFFFF - total;
  }

  function footer(d) {
    const n = d.length;
    put32(d, n - 20, n);
    for (let i = 0; i < 8; i++) put16(d, n - 16 + 2 * i, 0x18 + i);
    put32(d, n - 24, 0);
    put32(d, n - 24, checksum(d));
  }

  function cstr(d, o) {
    if (o < 0 || o >= d.length) return null;
    const e = d.indexOf(0, o);
    let s = "";
    for (let i = o; i < (e < 0 ? d.length : e); i++) s += String.fromCharCode(d[i]);
    return s.trim();
  }

  // ROMTags, found the way exec does it: match word, own address, skip to rt_EndSkip
  function tags(d, base) {
    const out = [];
    for (let o = 0; o < d.length - 26;) {
      if (d[o] === 0x4A && d[o + 1] === 0xFC && be32(d, o + 2) === base + o) {
        const end = be32(d, o + 6) - base;
        out.push({at: o, end, flags: d[o + 10], ver: d[o + 11], pri: d[o + 13] << 24 >> 24, name: cstr(d, be32(d, o + 14) - base)});
        if (o < end && end <= d.length) { o = end & ~1; continue; }
      }
      o += 2;
    }
    return out;
  }

  function problems(d, base) {
    const out = [];
    if (d.length !== SIZE) out.push("size is " + d.length);
    if (![0x1111, 0x1114].includes(be16(d, 0)) || be16(d, 2) !== 0x4EF9) out.push("no ROM header");
    if (be32(d, d.length - 20) !== d.length) out.push("size field");
    const is = be32(d, d.length - 24), should = checksum(d);
    if (is !== should) out.push(`checksum is $${hex(is, 8)}, should be $${hex(should, 8)}`);
    if (be32(d, HALF) !== 0x11114EF9) out.push("no header at the 256 KB border");
    for (const t of tags(d, base)) {
      if (!(t.at < t.end && t.end <= d.length)) out.push(`ROMTag $${hex(t.at, 6)}: rt_EndSkip`);
      if (!t.name) out.push(`ROMTag $${hex(t.at, 6)}: no name`);
    }
    return out;
  }

  // an item: {off, name, code, rel}
  const isUpper = (i, up, down) => up.has(i.name) || i.off >= HALF && !down.has(i.name);

  function room(items, up, down) {
    const left = [HALF, SIZE - FOOTER - HALF - SPLIT_HDR];
    for (const i of items) left[+isUpper(i, up, down)] -= round4(i.code.length);
    return left;
  }

  // modules that no 3.1 ROM has: into the half with more room, one after the other
  function placeNew(items, names, up, down) {
    const todo = new Set(names);
    for (const n of names) {
      const left = [HALF, SIZE - FOOTER - HALF];
      for (const i of items) if (!todo.has(i.name)) left[+isUpper(i, up, down)] -= round4(i.code.length);
      items.find(i => i.name === n).off = left[0] > left[1] ? HALF - 1 : SIZE - FOOTER;
      todo.delete(n);
    }
  }

  function assemble(base, list, up, down) {
    const items = list.map(i => ({...i, upper: isUpper(i, up, down)}));
    let pos = 0;
    for (const half of [false, true]) {
      if (half) pos = HALF + SPLIT_HDR;
      for (const i of items) if (i.upper === half) { i.off = pos; pos += round4(i.code.length); }
    }
    const d = new Uint8Array(SIZE).fill(0xFF), where = [];
    put32(d, HALF, 0x11114EF9);
    put32(d, HALF + 4, base + 2);
    let end = 0, last = "start";
    for (const {off, name, code, rel} of items.sort((a, b) => a.off - b.off)) {
      if (off < end) die(`${name} at $${hex(off, 6)} overlaps ${last}, which ends at $${hex(end, 6)}`);
      if (off < HALF + SPLIT_HDR && off + code.length > HALF) die(`${name} at $${hex(off, 6)} runs over the 256 KB border`);
      if (off + code.length > SIZE - FOOTER) die(`${name} ends at $${hex(off + code.length, 6)}, ${off + code.length - SIZE + FOOTER} bytes too far`);
      d.set(code, off);
      for (const r of rel) put32(d, off + r, be32(code, r) + base + off);
      end = off + code.length;
      last = name;
      where.push([off, end, name]);
    }
    footer(d);
    const bad = problems(d, base);
    if (bad.length) die("the image is not right: " + bad.join("; "));
    return {image: d, where};
  }

  // ---- a 3.1 ROM of one's own, read from one's own disk
  function plain(d) {
    if (cstr(d.slice(0, 11), 0) === "AMIROMTYPE1") die("this ROM file is encrypted (Amiga Forever): use the decrypted image");
    if (be32(d, 0) === 0x1411F94E) d = swab(d);
    if (d.length === 2 * SIZE && same(d.subarray(0, SIZE), d.subarray(SIZE))) d = d.slice(0, SIZE);
    return d;
  }

  function splitRom(set, file) {
    const d = plain(file), h = sha256(d), known = set.kicks.find(k => k.sha256 === h);
    if (!known) die("this is not one of the ROMs known here. Known: " + set.kicks.map(k => k.title).join("; "));
    const items = known.mods.map(([off, end, name, ...no]) => {
      const code = d.slice(off, end), at = known.base + off, rel = [];
      for (let o = 0; o + 3 < code.length; o += 2) {
        const v = be32(code, o);
        if (v >= at && v <= at + code.length && v !== 0x1000000 - SIZE && !no.includes(o)) rel.push(o);
      }
      for (const o of rel) put32(code, o, be32(code, o) - at);
      return {off, name, code, rel};
    });
    return {known, items, original: d};
  }

  // ---- a recipe with its modules. What a row says is what ends up in the ROM
  class Build {
    // set: tables and modules (mkweb.py). recipe: as in rommaker/recipes; a module's "file" is {name, code, rel} here. rom: from splitRom()
    constructor(set, recipe, rom) {
      this.set = set;
      this.recipe = recipe;
      this.machine = recipe.machine;
      this.cpu = recipe.cpu;
      this.rom = rom && rom.known.machine === this.machine ? rom : null;
      this.known = this.rom ? rom.known : set.kicks.find(k => k.machine === this.machine);
      this.base = this.known.base;
      const items = this.rom ? rom.items : this.known.mods.map(m => ({off: m[0], name: m[2], code: null, rel: []}));
      this.rows = items.map(item => ({name: key(item.name), use: "3.1", packed: false, place: null, file: null, item}));
      const fresh = Object.keys(set.fresh).filter(n => this.ours(n)).map(name => ({name, use: "out", packed: false, place: null, file: null, item: null}));
      const order = recipe.modules.map(m => m.name);
      for (const m of recipe.modules) {
        let r = this.row(m.name) || fresh.find(x => x.name === m.name);
        if (!r) {
          if (m.use !== "file") die(`the ${this.known.title} has no module '${m.name}'`);
          fresh.push(r = {name: m.name, item: null});
        }
        if (m.use === "3.1" && !r.item) die(`3.1 has no '${m.name}'`);
        Object.assign(r, {use: m.use, packed: !!m.packed, place: m.place || null, file: m.file || null});
      }
      const rank = r => order.includes(r.name) ? order.indexOf(r.name) : order.length;
      this.rows.push(...fresh.sort((a, b) => rank(a) - rank(b)));
    }

    row(name) { return this.rows.find(r => r.name === name); }

    // the file of ours for this machine, or null
    ours(name) {
      const hit = (this.set.ours[name] || this.set.fresh[name] || []).find(([, machines, low]) => machines.includes(this.machine) && low <= this.cpu);
      return hit ? hit[0] : null;
    }

    canPack(name) { return this.ours(name) in this.set.packed; }

    code(r, plainOne) {
      if (r.use === "3.1") return this.rom ? r.item : die(r.name + ": 3.1's is in your own 3.1 ROM only, and there is none here");
      if (r.use === "file") {
        if (!r.file) die(r.name + ": which file?");
        if (r.packed) die(r.name + ": only OpenKick's own modules can be packed here");
        return r.file;
      }
      const f = this.ours(r.name);
      if (!f) die(`there is no ${r.name} of ours for the ${this.machine} with a ${this.cpu}`);
      const packed = r.packed && !plainOne, box = packed ? this.set.packed : this.set.files;
      if (!(f in box)) die(r.name + " cannot be packed");
      if (typeof box[f] === "string") box[f] = hunkRead(fromBase64(box[f]), f);
      return box[f];
    }

    parts() {
      const used = this.rows.filter(r => r.use !== "out");
      const items = used.map(r => { const {code, rel} = this.code(r); return {off: r.item ? r.item.off : 0, name: r.item ? r.item.name : r.name, code, rel}; });
      const at = w => new Set(items.filter((_, n) => used[n].place === w).map(i => i.name)), up = at("up"), down = at("down");
      placeNew(items, items.filter((_, n) => !used[n].item).map(i => i.name), up, down);
      return {items, used, up, down};
    }

    halves() {
      const {items, used, up, down} = this.parts();
      return {where: new Map(used.map((r, n) => [r.name, +isUpper(items[n], up, down)])), left: room(items, up, down)};
    }

    static space(left) {
      return left.map((x, i) => `${["lower", "upper"][i]} half: ${Math.abs(x).toLocaleString("en-US")} bytes ${x >= 0 ? "free" : "TOO MANY"}`).join(", ");
    }

    // moves as few modules as possible (up to three) so that both halves have room -> names moved, null if that is impossible
    fit() {
      const {where, left} = this.halves();
      if (Math.min(...left) >= 0) return [];
      if (left[0] + left[1] < 0) return null;
      const big = this.rows.filter(r => r.use !== "out" && r.name !== "exec").map(r => { const n = round4(this.code(r).code.length); return [where.get(r.name) ? n : -n, r]; });
      let best = null, cost = Infinity;
      const look = (...rs) => {
        const delta = sum(rs, x => x[0]), c = sum(rs, x => Math.abs(x[0]));
        if (left[1] + delta >= 0 && left[0] - delta >= 0 && c < cost) { best = rs; cost = c; }
      };
      big.forEach(x => look(x));
      if (!best) big.forEach((x, i) => { for (let j = 0; j < i; j++) look(x, big[j]); });
      if (!best) big.forEach((x, i) => { for (let j = 0; j < i; j++) for (let k = 0; k < j; k++) look(x, big[j], big[k]); });
      if (!best) return null;
      for (const [, r] of best) {
        const to = where.get(r.name) ? "down" : "up";
        r.place = r.item && r.item.off >= HALF === (to === "up") ? null : to;
      }
      return best.map(x => x[1].name);
    }

    image() {
      const {items, up, down} = this.parts();
      if (items[0].off !== 0 || key(items[0].name) !== "exec") die("exec has to be the first module: it brings the ROM's start");
      const left = room(items, up, down);
      if (Math.min(...left) < 0) die("it does not fit: " + Build.space(left));
      return assemble(this.base, items, up, down);
    }

    // [[level, text]]. Not here, unlike rommaker.py: the search through a file of one's own for 68060 trouble and stray jumps
    check({image, where}) {
      const out = [], say = (level, text) => out.push([level, text]), use = Object.fromEntries(this.rows.map(r => [r.name, r.use]));
      if (use["cia.resource"] === "ours" && use["timer.device"] === "3.1") say("error", "our cia.resource needs our timer.device: 3.1's does not start with it");
      if (use["disk.resource"] === "ours" && use["cia.resource"] === "3.1") say("error", "our disk.resource needs our cia.resource: with 3.1's no floppy can be read");
      for (const r of this.rows) {
        if (r.use === "out" && r.item) {
          if (r.name in this.set.spare) say("note", `${r.name} is left out${this.set.spare[r.name] && ": " + this.set.spare[r.name]}`);
          else say(r.name === "exec" ? "error" : "warning", r.name + " is left out: 3.1 is not known to start without it");
        }
        if (r.packed && r.use !== "out" && this.set.packBooted.includes(r.name)) say("note", r.name + " packed: started in an emulator so far, never on a real machine");
      }
      for (const r of this.rows.filter(r => r.use === "ours" || r.use === "file")) {
        const mine = tags(this.code(r, true).code, 0);
        if (!mine.length) say("error", r.name + ": no ROMTag, exec would not find it");
        if (r.item && this.rom) {
          const old = tags(this.rom.original.subarray(r.item.off, r.item.off + r.item.code.length), this.base + r.item.off);
          mine.slice(0, old.length).forEach((t, i) => {
            const u = old[i], late = () => say("warning", `${r.name}: version ${t.ver}, 3.1's is ${u.ver}`);
            if (r.use === "ours") { if (t.ver < u.ver) late(); return; }
            if (t.name !== u.name) say("error", `${r.name}: calls itself ${t.name}, 3.1's is ${u.name}`);
            else if (t.ver < u.ver) late();
            if (t.pri !== u.pri || (t.flags & 7) !== (u.flags & 7)) say("warning", `${r.name}: started at another time than 3.1's (priority ${t.pri}, 3.1's ${u.pri})`);
          });
        }
        if (r.use === "ours" && this.set.packedInside.includes(this.ours(r.name))) say("note", r.name + ": the driver inside is packed, so its instructions are not checked here");
      }
      problems(image, this.base).forEach(p => say("error", p));
      const {items, up, down} = this.parts(), code = new Map(items.map(i => [i.name, i])), found = tags(image, this.base);
      for (const [off, end, name] of where) {
        const back = image.slice(off, end), i = code.get(name);
        for (const o of i.rel) put32(back, o, be32(back, o) - this.base - off);
        if (!same(back, i.code)) say("error", name + " is not in the image as it should be");
      }
      for (const [off, end, name] of where) {
        const n = tags(code.get(name).code, 0).length, m = found.filter(t => off <= t.at && t.at < end).length;
        if (n !== m) say("error", `${name}: ${n} ROMTags, in the image ${m}`);
      }
      const before = this.rom ? tags(this.rom.original, this.base) : [];
      const both = new Set(found.map(t => t.name).filter(n => before.some(t => t.name === n)));
      const order = list => [...list].sort((a, b) => b.pri - a.pri).filter(t => both.has(t.name) && t.flags & 5).map(t => t.name);
      const a = order(before), b = order(found), late = b.filter((y, i) => i < a.length && y !== a[i]);
      if (late.length) say("note", "modules with the same priority start in another order than in 3.1: " + late.join(", "));
      say("note", Build.space(room(items, up, down)));
      return out;
    }
  }

  // ---- files: emulator, kicksmash and softkick take the image as it is; chips want their bytes swapped, a pair of chips every other word
  const TAIL = {emulator: ".rom", kicksmash: "-kicksmash.rom", softkick: "-softkick.rom", eprom: "-eprom.bin", eproms: ".bin", cd32: "-u6a.bin"};

  function produce(format, image) {
    if (format === "eprom") return [["", swab(image)]];
    if (format !== "eproms" && format !== "cd32") return [["", image]];
    const half = image.length / 2, hi = new Uint8Array(half), lo = new Uint8Array(half), all = half < SIZE ? twice : x => x;       // a 27C400 full in any case
    for (let i = 0; i < half; i += 2) {
      hi[i] = image[2 * i]; hi[i + 1] = image[2 * i + 1];
      lo[i] = image[2 * i + 2]; lo[i + 1] = image[2 * i + 3];
    }
    if (format === "cd32") {                                    // its one chip: all high words, then all low ones
      const one = new Uint8Array(image.length);
      one.set(hi);
      one.set(lo, half);
      return [["", swab(one)]];
    }
    return [["-hi", swab(all(hi))], ["-lo", swab(all(lo))]];
  }

  // what the CPU reads at an address, through the chips' address and data lines. On purpose without anything produce() uses
  function reads(format, chips, address) {
    const line = address & 0xFFFFF, chip = chips[format === "eproms" ? line >> 1 & 1 : 0];
    const n = (format === "cd32" ? line >> 2 | (line >> 1 & 1) << 18 : format === "eproms" ? line >> 2 : line >> 1) % (chip.length / 2), a = chip[2 * n], b = chip[2 * n + 1];
    return format.startsWith("eprom") || format === "cd32" ? b * 256 + a : a * 256 + b;
  }

  // -> [{name, data}], the last one the report. what: {name, image, whose (a text), sockets, modules: [[from, to, name, whose]], found}
  function write(format, what) {
    const {name, image, sockets} = what, size = image.length, chips = produce(format, image), burnt = chips.map(c => c[1]), out = [];
    for (let at = 0; !(size & size - 1) && at + size <= 2 * SIZE; at += size) {
      for (let o = 0; o < size; o += 2) if (reads(format, burnt, at + o) !== be16(image, o)) die("reading the files back gave something else");
    }
    const text = [`${name}: ${what.title}`, what.whose, "", `image: checksum $${hex(be32(image, size - 24), 8)}, sha256 ${sha256(image)}`, ""];
    for (const [part, data] of chips) {
      const file = name + part + TAIL[format], chip = format === "cd32" ? `, for ${sockets[0]}` : part ? `, ${part === "-hi" ? "HIGH" : "LOW"} chip${sockets ? ` (${sockets[+(part === "-lo")]})` : ""}` : "";
      const total = data.reduce((n, x) => n + x, 0), again = format === "eproms" && size <= SIZE ? ", written twice" : "";
      text.push(`${file}: ${data.length / 1024} KB${chip}${again}, CRC32 ${hex(crc32(data), 8).toUpperCase()}, sum of bytes ${hex(total, 8).toUpperCase()}`);
      out.push({name: file, data});
    }
    text.push("", "modules (offset, end, name, whose):", ...what.modules.map(([off, end, n, w]) => `${hex(off, 6)} ${hex(end, 6)} ${n.padEnd(32)} ${w}`), "", ...what.found.map(f => f.join(": ")));
    return [...out, {name: name + ".txt", data: new TextEncoder().encode(text.join("\n") + "\n")}];
  }

  // the CD32's extended ROM out of a file of one's own: it alone or a whole CD32 ROM, plain, with exchanged bytes, or as the files of two chips -> {data, known}
  const EXTENDED = 0xE00000, EXTENDED_CRC = 0x87746BE2;
  function extended(files) {
    for (const {name, data: d} of files) {
      if (String.fromCharCode(...d.subarray(0, 11)) === "AMIROMTYPE1") die(name + " is encrypted (Amiga Forever). This page takes only a decrypted one");
    }
    const is = d => { const n = names(d); return n.has("cd.device") && n.has("cdstrap"); };
    const names = d => {                                        // of the ROMTags that belong at this address
      const out = new Set();
      for (let i = 0; i + 26 <= d.length; i += 2) {
        if (d[i] !== 0x4A || d[i + 1] !== 0xFC || be32(d, i + 2) !== EXTENDED + i) continue;
        let at = be32(d, i + 14) - EXTENDED, s = "";
        while (at >= 0 && at < d.length && d[at] && s.length < 40) s += String.fromCharCode(d[at++]);
        out.add(s);
      }
      return out;
    };
    const whole = [];
    const pair = (a, b) => {
      if (a.length !== b.length) return;
      for (const [hi, lo] of [[a, b], [b, a]]) {
        const d = new Uint8Array(2 * a.length);
        for (let i = 0; i < a.length; i += 2) { d[2 * i] = hi[i]; d[2 * i + 1] = hi[i + 1]; d[2 * i + 2] = lo[i]; d[2 * i + 3] = lo[i + 1]; }
        whole.push(d);
      }
    };
    const list = files.map(f => f.data);
    if (list.length === 1) {
      whole.push(list[0]);
      if (list[0].length === 2 * SIZE) pair(list[0].subarray(0, SIZE), list[0].subarray(SIZE));                    // all high words, then all low ones: read out of the console's own chip
    } else if (list.length === 2) pair(list[0], list[1]);
    else die("choose one file, or the two files of a pair of chips");
    for (const d of whole) {
      for (let at = 0; at + SIZE <= d.length; at += SIZE) {
        for (const x of [d.slice(at, at + SIZE), swab(d.slice(at, at + SIZE))]) if (is(x)) return {data: x, known: crc32(x) === EXTENDED_CRC};
      }
    }
    die(list.length > 1 ? "these two files are not the ROM of a CD32" : files[0].name + ": no extended ROM of a CD32 in it. It is a file of 512 KB, or of 1 MB together with the CD32's Kickstart");
  }

  // before: 512 KB that come first in a ROM of 1 MB, the CD32's extended ROM
  function files(build, format, {image, where}, found, maker, before = null) {
    const whose = new Map(build.rows.map(r => [r.item ? r.item.name : r.name, r.use + (r.packed ? ", packed" : "")]));
    if (before) {
      const all = new Uint8Array(2 * SIZE);
      all.set(before);
      all.set(image, SIZE);
      return write(format, {name: build.recipe.name, image: all, found, sockets: ["U6A", "U6B"], title: `${build.set.machines[build.machine]} with its extended ROM, made by ${maker}`,
        whose: "Contains the extended ROM of your own CD32, which is Commodore's: for yourself only, not to be handed on.",
        modules: [[0, SIZE, "extended ROM", "Commodore's, from your file"], ...where.map(([a, b, n]) => [a + SIZE, b + SIZE, n, whose.get(n)])]});
    }
    return write(format, {name: build.recipe.name, image, found, sockets: build.set.sockets[build.machine], title: `${build.set.machines[build.machine]}, made by ${maker}`,
      whose: build.rows.some(r => r.use === "3.1") ? "Contains modules of your own Kickstart ROM: not to be handed on." : "No module of 3.1 is in it.", modules: where.map(m => [...m, whose.get(m[2])])});
  }

  return {RomError, Build, hunkRead, splitRom, tags, extended, files, write, fromBase64, swab, crc32, checksum, sha256, be16, be32, put32, SIZE, HALF};
})();
