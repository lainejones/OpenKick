// SPDX-License-Identifier: MPL-2.0
// split.js - opens a ROM image of one's own, finds its modules and changes them. The same steps, in the same order, with the same messages as
// rommaker/romsplit.py: change both, tests/webtest.py compares them. The remarks on why are there. OPENKICK.table: rommaker/modtable.json (mkweb.py)
"use strict";
const Split = (() => {
  const {RomError, be16, be32, put32, swab, crc32, checksum} = Rom, KB = 1024;
  const KNOWN = "known", WORKED_OUT = "worked out", UNSURE = "unsure";
  const die = m => { throw new RomError(m); };
  const mod = (x, n) => (x % n + n) % n, down4 = x => x - mod(x, 4), up4 = x => down4(x + 3);
  const same = (a, b) => { for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false; return a.length === b.length; };
  const starts = (d, ...bytes) => bytes.every((x, i) => d[i] === x);

  // ---- the image as the CPU sees it
  function once(d) {
    while (d.length >= 16 * KB && d.length % 2 === 0 && same(d.subarray(0, d.length / 2), d.subarray(d.length / 2))) d = d.slice(0, d.length / 2);
    return d;
  }

  function interleave(hi, lo) {
    const b = new Uint8Array(2 * hi.length);
    for (let i = 0; i < hi.length; i += 2) { b[2 * i] = hi[i]; b[2 * i + 1] = hi[i + 1]; b[2 * i + 2] = lo[i]; b[2 * i + 3] = lo[i + 1]; }
    return b;
  }

  // [[offset, address it says it has]] of everything that can be a ROMTag
  function findTags(d, start = 0, end = d.length) {
    const out = [];
    for (let i = start + (start & 1); i + 26 <= end; i += 2) {
      if (d[i] !== 0x4A || d[i + 1] !== 0xFC) continue;
      const a = be32(d, i + 2);
      if (!(a & 1) && i <= a && a < 0x1000000) out.push([i, a]);
    }
    return out;
  }

  function votes(list) {
    const v = new Map();
    for (const [i, a] of list) v.set(a - i, (v.get(a - i) || 0) + 1);
    return v;
  }

  function score(d) {
    let good = 0;
    for (const [b, n] of votes(findTags(d))) if (n > 1 || b % 0x10000 === 0) good += n;
    return 2 * good + +(starts(d, 0x11, 0x11, 0x4E, 0xF9) || starts(d, 0x11, 0x14, 0x4E, 0xF9) || starts(d, 0x11, 0x16, 0x4E, 0xF9));
  }

  function chips(a, b) {
    a = once(a); b = once(b);
    let best = [new Uint8Array(0), 0, []];
    if (a.length !== b.length || a.length % 2) return best;
    for (const [hi, lo, order] of [[a, b, "the first file is the high chip"], [b, a, "the second file is the high chip"]]) {
      for (const swap of [false, true]) {
        const d = interleave(swap ? swab(hi) : hi, swap ? swab(lo) : lo), s = score(d);
        if (s > best[1]) best = [d, s, ["two chips put together", order, ...swap ? ["bytes exchanged"] : []]];
      }
    }
    return best;
  }

  // files: [{name, data}], one or the two chips' -> {image, did}
  function load(files) {
    for (const {name, data: d} of files) {
      if (d.length < 8 * KB || d.length > 4096 * KB) die(`${name}: ${d.length} bytes, that is no ROM image`);
      if (String.fromCharCode(...d.subarray(0, 11)) === "AMIROMTYPE1") die("this ROM file is encrypted (Amiga Forever). This page takes only a decrypted one");
    }
    if (files.length > 1) {
      const [d, s, how] = chips(files[0].data, files[1].data);
      if (s < 2) die("these two files do not make a ROM together");
      return {image: d, did: how};
    }
    let d = files[0].data, how = [], s = score(d);
    if (d.length % 2 === 0) {
      const x = swab(d), t = score(x);
      if (t > s) { d = x; s = t; how = ["bytes exchanged"]; }
    }
    if (s < 2) {
      const chip = [[0x11, 0x14, 0, 0xF8], [0x14, 0x11, 0xF8, 0], [0x11, 0x11, 0, 0xFC], [0x11, 0x11, 0xFC, 0]].some(x => starts(d, ...x))
        || (starts(d, 0x4E, 0xF9) || starts(d, 0xF9, 0x4E)) && (d[2] === 0 && d[3] === 0xD2 || d[2] === 0xD2 && d[3] === 0);
      die("no Amiga ROM modules in this file." + (chip ? " It looks like one of two chips: open both files together" : ""));
    }
    const at = [...votes(findTags(d))].reduce((a, b) => b[1] > a[1] ? b : a)[0];
    if (at % 0x10000 === 0xFFF8) { d = d.slice(8); how.push("8 bytes in front of the image left out"); }
    const one = once(d);
    if (one.length < d.length) how.push(`${d.length / one.length} times the same in the file, one taken`);
    return {image: one, did: how};
  }

  // [[start, end, address]]: a file can hold more than one ROM
  function parts(d) {
    const step = d.length > 256 * KB ? 256 * KB : d.length, out = [];
    for (let s = 0; s < d.length; s += step) {
      const e = Math.min(s + step, d.length), v = [...votes(findTags(d, s, e))], last = out[out.length - 1];
      const better = (a, b) => b[1] > a[1] || b[1] === a[1] && b[0] % 0x10000 === 0 && a[0] % 0x10000 !== 0 ? b : a;
      const base = v.length ? v.reduce(better)[0] + s : null;
      if (last && (base === null || last[2] !== null && base - s === last[2] - last[0])) last[1] = e;
      else if (last && last[2] === null) { last[1] = e; last[2] = base - (s - last[0]); }
      else out.push([s, e, base]);
    }
    return out.filter(x => x[2] !== null);
  }

  // ---- modules
  const SPACE = "[\\s\\x1c-\\x1f\\x85]", TRIM = new RegExp(`^${SPACE}+|${SPACE}+$`, "g");
  const clean = s => [...s].map(c => { const n = c.charCodeAt(0); return n >= 32 && n < 127 || n > 160 ? c : " "; }).join("").replace(/\s+/g, " ").trim();
  function text(d, o) {
    if (o < 0 || o >= d.length) return "";
    const e = d.indexOf(0, o);
    if (e < 0) return "";
    let s = "";
    for (let i = o; i < e; i++) s += String.fromCharCode(d[i]);
    return clean(s.replace(TRIM, "").slice(0, 120));
  }

  function tags(d, base) {
    const out = [];
    for (const [i, a] of findTags(d)) {
      if (a !== base + i || out.length && i < out[out.length - 1].at + 26) continue;
      const name = be32(d, i + 14) - base;
      out.push({at: i, end: be32(d, i + 6) - base, flags: d[i + 10], ver: d[i + 11], type: d[i + 12], pri: d[i + 13] << 24 >> 24, name: text(d, name), id: text(d, be32(d, i + 18) - base),
        init: be32(d, i + 22) - base, text: name});
    }
    return out;
  }

  const shift = (data, rel, by) => { const b = data.slice(); for (const o of rel) put32(b, o, be32(b, o) + by); return b; };       // put32 keeps the low 32 bits
  const digest = (data, rel, at) => crc32(shift(data, rel, -at)).toString(16).padStart(8, "0");

  function number(data, o, at) {
    if (o < 2 || o >= 4 && at <= be32(data, o - 4) && be32(data, o - 4) <= at + data.length) return false;
    const w = be16(data, o - 2), top = w >> 12, ea = w & 0x3F, to = w >> 6 & 7;
    return top === 6 && !(w & 0xFF) || top === 1 && ea === 0x3C && [0, 2, 3, 4].includes(to) || top === 1 && to === 5 || [1, 2, 3].includes(top) && ea >= 0x28 && ea <= 0x2F && to < 5
      || (top === 2 || top === 3) && to === 5 && ea < 0x28 || (w & 0xF1F8) === 0x41E8 || (w & 0xF1FF) === 0x41FA;
  }

  const sorted = list => [...new Set(list)].sort((a, b) => a - b);
  function relocations(data, at, no = [], yes = []) {
    if (at < 0x10000) return sorted(yes);
    const out = [...yes], not = new Set(no), end = at + data.length;
    for (let o = 0; o < data.length - 3; o += 2) {
      const v = be32(data, o);
      if (v >= at && v <= end && v !== 0x1000000 - 0x80000 && !not.has(o)) out.push(o);
    }
    return sorted(out);
  }

  let known = null;
  function table(name, id) {
    if (!known) {
      known = new Map();
      for (const [n, i, ...rest] of OPENKICK.table) {
        const k = n + "\0" + i;
        if (!known.has(k)) known.set(k, []);
        known.get(k).push(rest);
      }
    }
    return known.get(name + "\0" + id) || [];
  }

  // [[place, target, weight]] of what looks like an address or a jump, in the order of the places
  function references(d, base) {
    const n = down4(d.length), first = Math.floor(base / 0x10000), last = Math.floor((base + n - 1) / 0x10000), out = [];
    for (let o = 0; o < n - 2; o += 2) {
      const w = be16(d, o);
      if (w >= first && w <= last) {
        const t = be32(d, o) - base, b = o ? be16(d, o - 2) : 0;
        if (t > 0 && t < n && (b & 0xF03F) !== 0x103C && ![0x1140, 0x1080, 0x10C0].includes(b & 0xF1C0) && !((b & 0xC0) === 0 && [2, 4, 6, 10, 12].includes(b >> 8))) out.push([o, t, 6]);
      } else if ([0x4EBA, 0x4EFA, 0x487A, 0x6100, 0x6000].includes(w) || (w & 0xF1FF) === 0x41FA || (w & 0xF0FF) === 0x6000) {
        const v = be16(d, o + 2), t = o + 2 + (v << 16 >> 16);
        if (t >= 0 && t < n && v && (!(v & 1) || w === 0x487A || (w & 0xF1FF) === 0x41FA)) out.push([o, t, (w & 0xF000) === 0x6000 && w !== 0x6100 ? 1 : 2]);
      }
    }
    return out;
  }

  // the first index whose key is not below / is above x
  function bisect(list, x, key, above) {
    let a = 0, b = list.length;
    while (a < b) { const m = a + b >> 1, k = key(list[m]); if (k < x || above && k === x) a = m + 1; else b = m; }
    return a;
  }
  const place0 = r => r[0];

  function crossings(refs, lo, hi, first, last) {
    const n = Math.floor((last - first) / 4) + 1, diff = new Array(n + 1).fill(0), out = [];
    for (let i = bisect(refs, lo, place0), z = bisect(refs, hi, place0); i < z; i++) {
      let [a, t, w] = refs[i];
      if (t < lo || t >= hi) continue;
      if (t < a) [a, t] = [t, a + 2];
      const x = Math.max(Math.floor((a - first) / 4) + 1, 0), y = Math.min(Math.floor((t - first - 1) / 4), n - 1);
      if (x <= y) { diff[x] += w; diff[y + 1] -= w; }
    }
    for (let i = 0, c = 0; i < n; i++) out.push(c += diff[i]);
    return out;
  }

  const all = (d, a, b, x) => { for (let i = a; i < b; i++) if (d[i] !== x) return false; return true; };
  const filling = (d, a, b) => b > a && (d[a] === 0 || d[a] === 0xFF) && all(d, a, b, d[a]);
  const least = list => list.reduce((a, b) => Math.min(a, b), Infinity);

  // where the module of ROMTag t ends and that of u begins -> [place, sure], or null: they are one module
  function border(d, refs, t, u, far) {
    const top = down4(u.at), end = t.at + 26 <= t.end && t.end <= u.at + 2 ? t.end : t.at + 26, lo = Math.min(up4(end), top);
    if (u.at - t.at <= 28) return null;
    const c = crossings(refs, t.at, far, lo, top), min = least(c), inside = x => t.at <= x && x < u.at;
    if ([u.at, u.at - 1, u.at - 2].includes(t.end) && (Math.max(t.init, t.text) > u.at && t.init < d.length || inside(u.init) || inside(u.text))) return null;
    const named = new Set();
    for (let i = bisect(refs, lo, place0), z = bisect(refs, far, place0); i < z; i++) { const [a, b, w] = refs[i]; if (w === 6 && lo <= b && b <= top && a >= b) named.add(b); }
    if (c[0] <= min + 1 && t.end === end) {
      let p = lo;
      while (p < top && !named.has(p) && all(d, p, p + 4, 0) && c[(p + 4 - lo) / 4] <= min + 1) p += 4;
      if (top - p <= 16 || c[c.length - 1] > min + 1) return [p, top - p <= 16 || least(c.slice((p + 16 - lo) / 4)) > min + 5];
    }
    const usual = crossings(refs, t.at, far, down4(t.at + 29), top).sort((a, b) => a - b), limit = min + Math.max(1, Math.floor(usual[usual.length >> 1] / 16));
    let j = c.length - 1;
    while (c[j] > limit) j--;
    let i = j;
    while (i && c[i - 1] <= limit) i--;
    const quiet = least(c.slice(i, j + 1));
    while (c[j] > quiet + 1) j--;
    let p = lo + 4 * j;
    const sure = quiet <= 2 && p === top;
    if (p === top && p - 4 >= lo && be32(d, p - 4) === 0x70FF4E75) p -= 4;
    return [p, sure];
  }

  const ENDS = [0x4E75, 0x4E73, 0x4E77, 0x4ED0, 0x4ED1, 0x4ED4, 0x4ED5, 0x4ED6];
  function ended(d, p) {
    if (p < 8) return false;
    const a = be16(d, p - 6), b = be16(d, p - 4), c = be16(d, p - 2);
    return ENDS.includes(c) || [0x6000, 0x4EFA, 0x4EED, 0x4EEE].includes(b) || a === 0x4EF9 || c >> 8 === 0x60 && (c & 255) !== 0 && (c & 255) !== 255 || b === 0x4E75 && !c;
  }

  function linked(d, mods) {
    const n = new Map();
    mods.forEach((m, i) => {
      if (!m.tags.length) return;
      for (let o = m.start; o < m.end - 3; o += 2) {
        if (d[o] !== 0x4E && d[o] !== 0x60 && d[o] !== 0x61) continue;
        const w = be16(d, o), x = be16(d, o + 2) << 16 >> 16, t = o + 2 + x;
        if (![0x4EFA, 0x4EBA, 0x6000, 0x6100].includes(w) || x & 1) continue;
        if (m.start <= t && t < m.end || t <= 0 || t >= d.length || !ended(d, t)) continue;
        const j = bisect(mods, t, m => m.start, true) - 1;
        if (mods[j].tags.length) { const k = Math.min(i, j) * 0x10000 + Math.max(i, j); n.set(k, (n.get(k) || 0) + (d[o] === 0x4E ? 2 : 1)); }
      }
    });
    return [...n].filter(x => x[1] >= 2).map(x => x[0]).sort((a, b) => a - b).map(k => [Math.floor(k / 0x10000), k % 0x10000]);
  }

  function join(mods, pairs) {
    for (const [i, j] of pairs) {
      const between = mods.slice(i + 1, j);
      if (mods[i].sure === KNOWN && mods[j].sure === KNOWN) continue;
      if (between.some(m => !m.tags.length && m.group === undefined) || between.reduce((n, m) => n + m.end - m.start, 0) > 4 * KB) {
        for (const [a, b] of [[i, j], [j, i]]) (mods[a].pinned ||= []).push(mods[b].tags[0].name);
      } else {
        const group = least(mods.slice(i, j + 1).map((m, k) => m.group === undefined ? i + k : m.group));
        for (const m of mods.slice(i, j + 1)) m.group = group;
      }
    }
    const out = [];
    for (const m of mods) {
      const a = out[out.length - 1];
      if (a && m.group !== undefined && a.group === m.group) {
        a.sub ||= a.sure === KNOWN ? [[a.start, a.end, a.no, a.yes]] : [];
        if (m.sure === KNOWN) a.sub.push([m.start, m.end, m.no, m.yes]);
        a.tags = [...a.tags, ...m.tags];
        a.end = m.end;
        a.sure = a.sure === UNSURE || m.sure === UNSURE ? UNSURE : WORKED_OUT;
      } else out.push(m);
    }
    return out;
  }

  // -> [{start, end, name, id, ver, tags, sure, rel}] of one ROM; what no module claims has no tags
  function modules(d, base) {
    const tg = tags(d, base), size = d.length, found = [];
    for (const t of tg) {
      const last = found[found.length - 1];
      if (last && t.at < last[1]) continue;
      for (const [length, tag, dig, no, yes] of table(t.name, t.id)) {
        const s = t.at - tag;
        if (s < (last ? last[1] : 0) || s + length > size) continue;
        const data = d.slice(s, s + length);
        if (digest(data, relocations(data, base + s, no, yes), base + s) === dig) { found.push([s, s + length, no, yes]); break; }
      }
    }
    const refs = references(d, base), out = [];
    const owner = p => { const i = bisect(found, p, place0, true) - 1; return i >= 0 && p < found[i][1] ? found[i] : null; };
    for (const t of tg) {
      const f = owner(t.at), last = out[out.length - 1], end = last && last.tags[last.tags.length - 1].end;
      if (!f && last && last.sure !== KNOWN && end > t.at && end <= size) last.tags.push({...t, end});
      else if (f && last && last.start === f[0]) last.tags.push(t);
      else if (f) out.push({start: f[0], end: f[1], tags: [t], sure: KNOWN, no: f[2], yes: f[3]});
      else out.push({start: null, end: null, tags: [t], sure: WORKED_OUT, no: [], yes: []});
    }
    const half = size === 512 * KB && be32(d, size / 2) === 0x11114EF9 ? size / 2 : 0, foot = be32(d, size - 20) === size ? size - 24 : size;
    for (let i = 0; i < out.length;) {
      const m = out[i], prev = i ? out[i - 1] : null;
      if (m.start === null) {
        if (!prev) m.start = 0;
        else if (prev.sure === KNOWN) m.start = half && prev.end <= half && half <= m.tags[0].at ? half : prev.end;
        else {
          const t = prev.tags[prev.tags.length - 1], u = m.tags[0];
          const where = half && t.at < half && half <= u.at ? [half, true] : border(d, refs, t, u, i + 1 < out.length ? out[i + 1].tags[0].at : foot);
          if (!where) { prev.tags.push(u); out.splice(i, 1); continue; }
          prev.end = m.start = where[0];
          if (!where[1]) prev.sure = m.sure = UNSURE;
        }
      } else if (prev && prev.end === null) prev.end = m.start;
      i++;
    }
    if (out.length && out[out.length - 1].end === null) out[out.length - 1].end = foot;
    let done = [], pos = 0;
    const rest = (start, end) => done.push({start, end, tags: [], sure: KNOWN, no: [], yes: []});
    for (const m of out) {
      let s = m.start, e = m.end ? Math.min(m.end, foot) : foot;
      if (half && s < half && half < e) e = half;
      if (half && s === half && m.tags[0].at >= half + 8) s = half + 8;
      if (m.sure !== KNOWN && (e === foot || half && e === half)) {
        let last = e;
        while (last - 4 > m.tags[m.tags.length - 1].at + 26 && all(d, last - 4, last, 0xFF)) last -= 4;
        if (e - last >= 16) e = last;
      }
      m.start = s;
      m.end = e;
      if (s > pos) rest(pos, s);
      done.push(m);
      pos = e;
    }
    if (pos < foot && foot < size) { rest(pos, foot); pos = foot; }
    if (pos < size) rest(pos, size);
    done = join(done, linked(d, done));
    for (const m of done) {
      const s = m.start, data = d.slice(s, m.end);
      if (m.tags.length) {
        const t = m.tags[0];
        m.name = t.name || "module_" + s.toString(16).padStart(6, "0");
        m.id = t.id;
        m.ver = t.ver;
        if (m.sure !== KNOWN) {
          const sub = m.sub || [];
          m.yes = sub.flatMap(([a, , , yes]) => yes.map(o => o + a - s));
          m.no = sub.flatMap(([a, , no]) => no.map(o => o + a - s)).concat(relocations(data, base + s).filter(o => number(data, o, base + s) && !sub.some(([a, b]) => a <= o + s && o + s < b)));
          let last = -4;
          for (const o of relocations(data, base + s, m.no, m.yes)) if (o < last + 4) m.no.push(o); else last = o;
        }
        m.rel = relocations(data, base + s, m.no, m.yes);
      } else {
        m.name = filling(d, s, m.end) ? "filling" : s >= foot ? "footer" : half && s === half ? "header" : "data";
        m.id = "";
        m.ver = null;
        m.rel = [];
      }
    }
    return done;
  }

  const version = m => { const x = /\b(\d{1,3}\.\d{1,4})\b/.exec(m.id || ""); return x ? x[1] : m.ver === null ? "" : String(m.ver); };

  // what kind of ROM, and what is wrong with its header and check sum
  const SYSTEM = {30: "1.0", 31: "1.1", 32: "1.1", 33: "1.2", 34: "1.3", 36: "2.0", 37: "2.04 / 2.05", 39: "3.0", 40: "3.1", 45: "3.X", 46: "3.1.4", 47: "3.2"};
  function about(d, base, mods) {
    const kick = mods.some(m => m.tags.some(t => t.name === "exec.library")), ver = be16(d, 12), size = d.length, bad = [], outside = base === 0xE00000 || base === 0xF00000;
    let title = "A card's ROM";
    let aros = false;
    for (let i = 0; i < size - 3 && !aros; i++) aros = be32(d, i) === 0x41524F53;
    if (aros && kick) title = "AROS";
    else if (kick && !outside) title = "Kickstart" + (ver >= 27 && ver < 100 ? ` ${ver}.${be16(d, 14)}` : ", no version in it") + (SYSTEM[ver] ? ` (AmigaOS ${SYSTEM[ver]})` : "");
    else if (outside && size >= 256 * KB) title = "Extended ROM";
    title += `, ${Math.floor(size / KB)} KB ` + (base ? "at $" + base.toString(16).toUpperCase().padStart(6, "0") : "without a fixed address");
    if ((size === 256 * KB || size === 512 * KB) && be16(d, 2) === 0x4EF9) {
      const is = be32(d, size - 24), should = checksum(d), hex = v => v.toString(16).toUpperCase().padStart(8, "0");
      if (be32(d, size - 20) !== size) bad.push("no size at the end of the image");
      else if (is !== should) bad.push(`the check sum is wrong ($${hex(is)}, it should be $${hex(should)}): damaged or changed`);
    }
    return {title, problems: bad, kick: kick && !outside};
  }

  // a file (or two chips' files) taken apart: {image, did, parts: [{base, start, end, data, modules, title, problems, kick}]}
  function open(files) {
    const {image, did} = load(files);
    const list = parts(image).map(([start, end, base]) => {
      const data = image.slice(start, end), mods = modules(data, base);
      return {start, end, base, data, modules: mods, ...about(data, base, mods)};
    });
    if (!list.length) die("no Amiga ROM modules in this file");
    return {image, did, parts: list};
  }

  // ---- changing a ROM
  // an Amiga executable -> {code, rel}, its hunks one behind the other
  function loadModule(d, name) {
    const damaged = () => die(name + ": damaged, or not an Amiga executable");
    const l = o => o + 4 <= d.length ? be32(d, o) : damaged(), w = o => o + 2 <= d.length ? be16(d, o) : damaged();
    if (l(0) !== 0x3F3) die(name + " is not an Amiga executable");
    if (l(4)) die(name + ": resident library names in the header");
    const count = l(8), first = l(12), last = l(16), at = [], sizes = [], rel = [];
    if (first || last + 1 !== count || count < 1 || count >= 200) die(name + ": an overlay file or damaged");
    let pos = 0;
    for (let i = 0; i < count; i++) {
      const n = (l(20 + 4 * i) & 0x3FFFFFFF) * 4;
      at.push(pos);
      sizes.push(n);
      pos += n;
    }
    if (pos > 1 << 20) die(name + ": too large for a ROM");
    const out = new Uint8Array(pos), bss = n => die(`${name}: needs ${n} bytes of memory of its own (BSS), a ROM has none`);
    let p = 20 + 4 * count, h = 0;
    while (p < d.length && h < count) {
      const t = l(p) & 0x3FFFFFFF;
      p += 4;
      if (t === 0x3E9 || t === 0x3EA) {
        const n = l(p) * 4;
        if (n > sizes[h]) die(name + ": damaged");
        if (n < sizes[h]) bss(sizes[h] - n);
        out.set(d.subarray(p + 4, p + 4 + n), at[h]);           // cut short: the end is missing, see below
        p += 4 + n;
      } else if (t === 0x3EB) {
        if (l(p)) bss(l(p) * 4);
        p += 4;
      } else if (t === 0x3EC || t === 0x3F7 || t === 0x3FC) {
        const long = t === 0x3EC, size = long ? 4 : 2, get = long ? l : w, start = p;
        for (let n; p += size, n = get(p - size);) {
          const to = get(p);
          p += size;
          if (p + n * size > d.length) damaged();
          for (let i = 0; i < n; i++) {
            const o = get(p + i * size), q = at[h] + o;
            if (to >= count || o + 4 > sizes[h]) die(name + ": damaged");
            put32(out, q, be32(out, q) + at[to]);
            rel.push(q);
          }
          p += size * n;
        }
        p += (p - start) % 4;
      } else if (t === 0x3F0) {
        while (l(p)) p += 4 * (l(p) & 0xFFFFFF) + 8;
        p += 4;
      } else if (t === 0x3F1 || t === 0x3E8) p += 4 + 4 * l(p);
      else if (t === 0x3F2) h++;
      else die(`${name}: hunk type $${t.toString(16).toUpperCase()} cannot go into a ROM`);
    }
    if (h < count) die(name + ": the end is missing");
    return {code: out, rel: sorted(rel)};
  }

  class NoRoom extends RomError {}

  // the A3000's Kickstart: its own disk port is SCSI
  const noIde = tg => tg.some(t => t.name.toLowerCase() === "a3000 bonus" || t.name.toLowerCase() === "scsi.device" && t.id.startsWith("scsidisk 36."));

  // one ROM of the image with changes. What is not changed stays where it is, to the byte; only 'close' moves the others together
  class Edit {
    constructor(part) {
      this.p = part;
      this.items = part.modules.filter(m => m.tags.length || ["data", "header", "footer"].includes(m.name) || m.name === "filling" && part.data[m.start] === 0)
        .map(m => ({...m, code: shift(part.data.slice(m.start, m.end), m.rel, -(part.base + m.start)), at: m.start, want: null, state: "", fixed: !m.tags.length || !!m.pinned}));
      this.whole = this.items.length;
    }

    get changed() { return this.items.length !== this.whole || this.items.some(i => i.state); }

    take({name, data}) {
      const {code: short, rel} = loadModule(data, name), code = new Uint8Array(up4(short.length));
      code.set(short);
      const tg = tags(shift(code, rel, 0x100000), 0x100000), t = tg[0];
      if (!t) die(name + " has no ROMTag: Kickstart would never start it");
      if (t.name.toLowerCase() === "scsi.device" && t.id.startsWith("IDE") && noIde(this.p.modules.flatMap(m => m.tags))) {
        die(name + " is a driver for IDE, this ROM is for an Amiga with SCSI (A3000): it would lose its disks");
      }
      return {code, rel, tags: tg, name: t.name || name, id: t.id, ver: t.ver, sure: KNOWN, start: null, at: null, want: null, fixed: false, state: "added"};
    }

    replace(item, file) {
      const x = {...this.take(file), state: "replaced", want: item.at};
      this.items[this.items.indexOf(item)] = x;
      return x;
    }

    add(file) { const x = this.take(file); this.items.push(x); return x; }
    remove(item) { this.items.splice(this.items.indexOf(item), 1); }

    limits() {
      const size = this.p.data.length, top = this.items.some(i => i.name === "footer") ? size - 24 : size, h = this.items.find(i => i.name === "header");
      return h && h.at ? [[0, h.at], [h.at + 8, top]] : [[0, top]];
    }

    // -> {image, spots: [[start, end, item]], warn: [text]}
    build(close = false) {
      const {p, items} = this, size = p.data.length, base = p.base, warn = [], limits = this.limits(), by = (a, b) => a[0] - b[0];
      let spots = items.filter(i => i.at !== null).map(i => [i.at, i.at + i.code.length, i]);
      const within = (a, b) => spots.filter(x => a <= x[0] && x[0] < b).sort(by), address = o => "$" + (base + o).toString(16).toUpperCase().padStart(6, "0");
      if (close) {
        if (!base) die("this ROM has no fixed address: its modules cannot be moved");
        const moved = [];
        for (const [a, b] of limits) {
          let pos = a;
          for (const [s, e, i] of within(a, b)) {
            if (i.fixed) {
              if (s < pos) die("no room in front of the data at " + address(s));
              pos = s;
            }
            if (pos !== s && i.sure === UNSURE) warn.push(i.name + " was moved, and where it begins or ends is not sure");
            moved.push([pos, pos + e - s, i]);
            pos += up4(e - s);
          }
        }
        spots = [...moved, ...spots.filter(x => x[2].name === "header" || x[2].name === "footer")];
      }
      // replacements first, where the old one was if it fits there; then the largest
      for (const i of items.filter(i => i.at === null).sort((a, b) => (a.want === null) - (b.want === null) || b.code.length - a.code.length)) {
        const n = i.code.length, holes = [], old = i.want;
        for (const [a, b] of limits) {
          let pos = a;
          for (const [s, e] of [...within(a, b), [b, b]]) {
            if (s - pos >= n) holes.push([pos, s]);
            pos = Math.max(pos, up4(e));
          }
        }
        if (!holes.length) throw new NoRoom(`no room for ${i.name}, ${n} bytes in one piece. Take another module out${close ? "" : ", or let the others move together"}`);
        const at = old !== null && holes.some(h => h[0] <= old && old + n <= h[1]) ? old : holes.reduce((a, b) => b[1] - b[0] < a[1] - a[0] ? b : a)[0];
        spots.push([at, at + n, i]);
      }
      const d = new Uint8Array(size).fill(0xFF);
      spots.sort(by);
      for (const [s, , i] of spots) d.set(base ? shift(i.code, i.rel, base + s) : i.code, s);
      if (this.changed || close) {
        const first = p.modules[0];
        if (spots.length && spots[0][2].tags.length && spots[0][2].name !== first.name && first.tags.length) die(first.name + " must stay the first module: the ROM's start is in it");
        const names = new Set(spots.flatMap(x => x[2].tags.map(t => t.name)));
        for (const i of items) for (const t of i.pinned || []) {
          if (!items.some(u => u.tags.length && u.tags[0].name === t && u.pinned)) warn.push(`${i.name} jumps straight into the old ${t}, which is not there any more`);
        }
        for (const t of ["exec.library", "expansion.library", "dos.library", "graphics.library", "intuition.library"]) {
          if (!names.has(t) && p.modules.some(m => m.tags.some(u => u.name === t))) warn.push(`without ${t} this Kickstart will hardly start`);
        }
        if (be32(p.data, size - 20) === size) put32(d, size - 24, checksum(d));
        const got = new Set(tags(d, base).map(t => t.at));
        for (const [s, , i] of spots) for (const t of i.tags) if (!got.has(s + t.at - (i.start || 0))) die(i.name + ": its ROMTag got lost, nothing written");
      }
      return {image: d, spots, warn};
    }
  }

  return {open, load: f => loadModule(f.data, f.name), Edit, NoRoom, noIde, version, digest, KNOWN, UNSURE};
})();
