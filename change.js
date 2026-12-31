// SPDX-License-Identifier: MPL-2.0
// change.js - "Your own ROM": the questions and the list of modules around split.js. page.js loads it when that is chosen
"use strict";
OPENKICK.change = ({$, make, say, bytes, radios, clear, draw, tell, offer, set}) => {
  const {RomError, SIZE} = Rom, KB = 1024;
  // the scsi.device of the ROMs we know that drive the Amiga's IDE port: check sum (Split.digest) -> the Amigas such a ROM is for. The name does not
  // tell: an A3000's scsi.device is a SCSI driver, and ours in its place would leave the machine without its disks
  const OLD = ["A500, A600", "A2000"], IDE = {
    "658cd71b": OLD, "c16290e8": OLD, "3cb952e2": OLD, "10594156": OLD, "0a1a695b": OLD, "5e9f6882": ["A1200"], "e0e1c182": ["A1200"], "0d1346e2": ["A1200"], "04dcb33f": ["CD32"],
    "05567c6c": ["A1200", ...OLD], "db09a955": ["A1200", ...OLD],
    "9e24c580": ["A4000"], "6ec5bfa5": ["A4000"], "72c15407": ["A4000"], "73b7b5e9": ["A4000"], "8ad8474b": ["A4000"], "9aed7297": ["A4000"], "551f70f6": ["A4000"], "804d8f56": ["A4000"],
    "30f3f15c": ["A4000"], "9475f7fd": ["A4000"]};
  const AMIGAS = [...OLD, "A1200", "A3000", "A4000", "A4000T", "CD32"];
  // what a Kickstart starts without, and what is lost
  const SPARE = [["carddisk.device", "Memory cards in the PCMCIA slot no longer work as disks."], ["battclock.resource", "The Amiga no longer reads its battery-backed clock."],
    ["battmem.resource", "Settings in battery-backed memory are not read."], ["ramdrive.device", "There is no RAD: any more."], ["mathffp.library", "Some programs need it for calculating."]];
  const CHOICES = {keep: "as it is", ide: "faster IDE driver", file: "a file of yours", out: "left out"};
  const FAST = "Reads up to three times as fast as the old driver on the IDE port of an accelerator card, about the same on the Amiga's own port. For disks larger than 4 GB too. "
    + "Never use it together with ehide.device on the same port.";
  const UNTRIED = "Nobody has started an A4000T with this driver yet. It is for the IDE port only; the driver for the SCSI port stays as it is.";
  const state = {rom: null, amiga: "", fast: false, way: "emulator", choice: new Map(), file: new Map(), added: []};
  const drivers = {};

  const kick = () => state.rom.parts.find(p => p.kick);
  const text = d => { let s = ""; for (const x of d) s += String.fromCharCode(x); return s; };
  const named = (p, name) => p.modules.find(m => m.tags.some(t => t.name === name));
  const inside = (p, m) => p.data.subarray(m.start, m.end);

  // which Amigas the ROM is for, and whether our driver may go into it: {amigas, module, why}; without module, why says it
  function look() {
    const p = kick(), m = p && named(p, "scsi.device"), fourT = p && named(p, "NCR scsi.device"), no = (amigas, why) => ({amigas, module: null, why});
    if (!p) return no([], "");
    if (Split.noIde(p.modules.flatMap(m => m.tags))) return no(["A3000"], "Not for the A3000: its scsi.device drives a SCSI controller. With an IDE driver in its place the disks would be gone.");
    if (!m) return no(AMIGAS, "This ROM has no scsi.device whose place it could take.");
    if (text(inside(p, m)).includes("IDESCSI")) return no(fourT ? ["A4000T"] : named(p, "A4000 bonus") ? ["A4000"] : AMIGAS, "This ROM has it already.");
    const amigas = IDE[Split.digest(inside(p, m), m.rel, p.base + m.start)];
    return amigas ? {amigas: fourT ? ["A4000T"] : amigas, module: m, why: ""} : no(fourT ? ["A4000T"] : AMIGAS, "This page does not know the scsi.device in this ROM. It may be for a SCSI controller, so it stays.");
  }

  const isIde = () => state.ide.module && state.choice.get(state.ide.module) === "ide";
  function driver() {
    const n = state.amiga.startsWith("A4000") ? "A4000" : OLD.includes(state.amiga) && !state.fast ? "A600" : "A1200";       // the A600's runs on a 68000 too
    return {name: "scsi.device", data: drivers[n] ||= Rom.fromBase64(OPENKICK.ide[n])};
  }

  // the changes, made anew each time. without: one module more left out, to try
  function edits(without) {
    return state.rom.parts.map(p => {
      const e = new Split.Edit(p);
      p.modules.forEach(m => {
        const c = m === without ? "out" : state.choice.get(m), i = c && c !== "keep" && e.items.find(i => i.at === m.start);
        if (!i) return;
        if (c === "out") e.remove(i);
        else if (c === "ide") e.replace(i, driver()).ours = true;
        else if (state.file.has(m)) e.replace(i, state.file.get(m));
        else throw new RomError(`${m.name}: which file? Choose it in the list of all modules.`);
      });
      if (p === (kick() || state.rom.parts[state.rom.parts.length - 1])) state.added.forEach(f => e.add(f));
      return e;
    });
  }

  function fit(e) {
    try { return {...e.build(false), moved: false}; } catch (x) { if (!(x instanceof Split.NoRoom)) throw x; }
    return {...e.build(true), moved: true};
  }

  // ---- the questions
  function ways() {
    const p = kick();
    if (state.ide.amigas.length && !state.amiga) return [];
    if (!p || p.base !== 0x1000000 - p.data.length || ![SIZE / 2, SIZE, 2 * SIZE].includes(state.rom.image.length)) return ["emulator"];
    const a = set().amigas[state.amiga], fast = !OLD.includes(state.amiga) || state.fast;
    return (a ? a.ways[fast ? "68020" : "68000"] : ["emulator", "eproms"]).filter(w => w !== "softkick" || p.data.length === SIZE);
  }

  function questions() {
    const list = ways(), {amigas, module, why} = state.ide, chip = state.rom.image.length > SIZE ? "one chip, 27C800, burnt with a programmer" : "";
    if (list.length && !list.includes(state.way)) state.way = "emulator";
    $("own-way-box").hidden = !list.length;
    $("own-amiga-box").hidden = !amigas.length;
    radios($("own-amiga"), "own-amiga", amigas.map(a => [a, a]), state.amiga, a => { state.amiga = a; questions(); result(); });
    $("own-fast-box").hidden = !OLD.includes(state.amiga);
    $("own-fast").checked = state.fast;
    radios($("own-way"), "own-way", list.map(w => [w, set().wayTexts[w][0], w === "eprom" && chip || set().wayTexts[w][1]]), state.way, w => { state.way = w; result(); }, true);
    $("own-ide-box").hidden = !kick();
    $("own-ide").disabled = !module;
    $("own-ide").checked = !!isIde();
    $("own-ide-said").textContent = why || FAST + (state.amiga === "A4000T" ? " " + UNTRIED : "");
  }

  function modules() {
    const at = document.activeElement, held = at && at.id, rows = [];
    state.rom.parts.forEach((p, n) => {
      if (state.rom.parts.length > 1) rows.push(make("h3", {textContent: p.title}));
      p.modules.forEach((m, k) => {
        if (!m.tags.length) return;
        const now = state.choice.get(m) || "keep", first = p.kick && !k, can = ["keep", ...m === state.ide.module ? ["ide"] : [], "file", ...first ? [] : ["out"]];
        const pick = make("select", {id: `own-use-${n}-${k}`, onchange: () => { state.choice.set(m, pick.value); changed(); }},
          ...can.map(c => make("option", {value: c, textContent: CHOICES[c], selected: c === now})));
        rows.push(line(m.name + " " + Split.version(m), pick, m.end - m.start, now === "file" && make("label", {className: "button"}, state.file.has(m) ? "Another file" : "Choose the file",
          make("input", {type: "file", onchange: e => take(e.target, f => { state.file.set(m, f); })}))));
      });
    });
    state.added.forEach((f, k) => {
      const pick = make("select", {id: "own-added-" + k, onchange: () => { state.added.splice(k, 1); changed(); }}, make("option", {value: "file", textContent: CHOICES.file}), make("option", {value: "out", textContent: CHOICES.out}));
      rows.push(line(f.title, pick, f.size));
    });
    $("own-modules").replaceChildren(...rows);
    if (held && !at.isConnected && $(held)) $(held).focus();
  }

  function line(name, pick, size, more) {
    const row = make("div", {className: "row"}, make("span", {textContent: name}), pick, make("span", {className: "size", textContent: bytes(size)}), ...more ? [more] : []);
    pick.setAttribute("aria-label", name);
    row.dataset.name = name.replace(/ \S*$/, "");
    return row;
  }

  const changed = () => { questions(); modules(); result(); };

  // ---- files from the person's own disk
  async function take(input, use) {
    const f = input.files[0];
    if (!f) return;
    try {
      if (f.size > 2 * SIZE) throw new RomError(f.name + ": too large for a module");
      const file = {name: f.name, data: new Uint8Array(await f.arrayBuffer())};
      const x = new Split.Edit(kick() || state.rom.parts[0]).take(file);
      use({...file, title: x.name + " " + Split.version(x), module: x.name, size: x.code.length});
      $("own-file-said").textContent = f.name + " is taken.";
      $("own-file-said").className = "hint";
    } catch (e) {
      $("own-file-said").textContent = say(e);
      $("own-file-said").className = "error";
    }
    input.value = "";
    changed();
  }

  function start() {
    state.choice.clear();
    state.file.clear();
    state.added = [];
    $("anyway").checked = false;
    $("own-file-said").textContent = "";
    $("own-file-said").className = "hint";
    changed();
  }

  async function open(input) {
    const list = [...input.files], note = (level, t) => $("own-said").append(make("p", {className: level, textContent: t}));
    if (!list.length) return;
    $("own-said").replaceChildren();
    try {
      if (list.length > 2) throw new RomError("Choose one file, or the two files of a pair of chips.");
      if (list.some(f => f.size > 8 * SIZE)) throw new RomError("Too large for a ROM image.");
      const files = await Promise.all(list.map(async f => ({name: f.name, data: new Uint8Array(await f.arrayBuffer())})));
      state.rom = Split.open(files);
      state.ide = look();
      state.fast = false;
      state.amiga = state.ide.amigas.length === 1 ? state.ide.amigas[0] : "";       // of two or more the person has to say which: a 68000 cannot run the driver for the others
      for (const p of state.rom.parts) note("found", p.title);
      if (state.rom.parts.filter(p => p.kick).length > 1) note("hint", "More than one Kickstart is in this file. The IDE driver below is for the first one; the list has the modules of all.");
      if (state.rom.did.length) note("hint", `In the file: ${state.rom.did.join(", ")}.`);
    } catch (e) {
      state.rom = null;
      note("error", say(e));
      if (!(e instanceof RomError)) console.error(e);
    }
    input.value = "";
    $("own-more").hidden = !state.rom;
    if (state.rom) start(); else result();
  }

  // ---- the ROM
  function noRoom(e) {
    tell("error", e.message.replace(/^n/, "N").replace(/\. Take another module out.*/, "") + ". Another module has to come out.");
    const p = kick();
    if (!p) return;
    const box = make("div", {className: "files"});
    for (const [name, what] of SPARE) {
      const m = named(p, name);
      if (!m || state.choice.get(m) === "out") continue;
      try { edits(m).forEach(fit); } catch { continue; }
      box.append(make("button", {type: "button", onclick: () => { state.choice.set(m, "out"); changed(); }}, `Leave out ${name}`, make("small", {textContent: what})));
    }
    if (box.children.length) $("said").append(make("p", {textContent: "With one of these left out it fits:"}), box);
    else tell("", "Leave out something you do not need in the list of all modules.");
  }

  function result() {
    clear();
    draw([]);
    if (!state.rom) return tell("", "Choose your Kickstart file first.");
    if (state.ide.amigas.length && !state.amiga) return tell("", "Say which Amiga it is for.");
    try {
      const list = edits(), rom = state.rom, main = kick() || rom.parts[rom.parts.length - 1], image = rom.image.slice(), found = [], all = [];
      let made = null, moved = false;
      list.forEach((e, n) => {
        const p = rom.parts[n], m = fit(e);
        image.set(m.image, p.start);
        if (p === main) made = m;
        moved ||= m.moved;
        found.push(...p.problems.map(t => ["warning", "Your file: " + t]), ...m.warn.map(t => ["warning", t]));
        for (const [a, b, i] of m.spots) all.push([p.start + a, p.start + b, i.name, i.state || (i.at === a ? "as it was" : "moved")]);
      });
      const look = i => i.ours ? "" : i.state ? "yours" : "old";
      draw(made.spots.map(([from, to, i]) => ({from, to, name: i.tags.length ? i.name + " " + Split.version(i) : i.name, look: look(i), size: i.code.length})), main.data.length);
      $("free").textContent = bytes(main.data.length - made.spots.reduce((n, [a, b]) => n + b - a, 0)) + " bytes";
      $("sum").textContent = Rom.be32(made.image, main.data.length - 24).toString(16).padStart(8, "0");
      if (!state.amiga.startsWith("A4000") && list.some(e => e.items.some(i => i.ours)) && list.some(e => e.items.some(i => i.tags.some(t => t.name === "ehide.device")))) {
        found.push(["warning", "ehide.device is in this ROM too. Both would use the accelerator's IDE port at the same time: leave one of them out."]);
      }
      found.forEach(f => tell(...f));
      if (isIde() && state.amiga === "A4000T") tell("", UNTRIED);
      if (moved) tell("", "To make room, the other modules were moved together. Nothing in them is changed but their own addresses.");
      const yours = list.some(e => e.items.some(i => i.state && !i.ours));
      if (yours) tell("", "This page did not search your own module for instructions that a 68060 lacks.");
      if (!list.some(e => e.changed)) tell("", "Nothing is changed yet: this is your ROM as it was.");
      $("anyway-box").hidden = !found.length;
      if (found.length && !$("anyway").checked) return;
      const alone = state.way === "softkick" ? made.image : image, a = set().amigas[state.amiga], sockets = a && set().sockets[a.machine];
      const whole = alone.length < SIZE && state.way !== "emulator" ? Uint8Array.from({length: SIZE}, (_, i) => alone[i % alone.length]) : alone;       // a 256 KB Kickstart is there twice
      const from = state.way === "softkick" ? main.start : 0;
      offer(Rom.write(state.way, {name: "my-kickstart" + (state.amiga ? "-" + state.amiga.split(",")[0].toLowerCase() : ""), image: whole, sockets, found,
        title: main.title + ", changed by the OpenKick web page", whose: "Contains your own Kickstart ROM: not to be handed on.",
        modules: all.filter(m => m[0] >= from && m[0] < from + alone.length).map(([x, y, ...r]) => [x - from, y - from, ...r])}), sockets, state.way, state.amiga,
        ["Your own ROM: " + main.title, ...isIde() ? ["with the faster IDE driver"] : [], ...list.some(e => e.items.some(i => i.state && !i.ours)) ? ["with modules of one's own"] : [], ...moved ? ["modules moved together"] : []]);
      if (state.way === "eprom" && whole.length > SIZE) $("next").querySelector("p").textContent = $("next").querySelector("p").textContent.replace("27C400", "27C800");
      if (state.amiga === "CD32" && image.length <= SIZE && state.way === "emulator") $("next").append(make("p", {textContent: "A CD32 also needs its extended ROM. It is not part of this file."}));
      $("next").append(make("p", {className: "error", textContent: "This image has your own Kickstart in it. It is for yourself, do not pass it on."}));
    } catch (e) {
      if (e instanceof Split.NoRoom || e instanceof RomError && e.message.startsWith("no room")) return noRoom(e);
      tell("error", say(e));
      if (!(e instanceof RomError)) console.error(e);
    }
  }

  $("own-rom").onchange = e => open(e.target);
  $("own-fast").onchange = () => { state.fast = $("own-fast").checked; questions(); result(); };
  $("own-ide").onchange = () => { state.choice.set(state.ide.module, $("own-ide").checked ? "ide" : "keep"); changed(); };
  $("own-reset").onclick = start;
  $("own-add").onchange = e => take(e.target, f => {
    if (state.rom.parts.some(p => named(p, f.module)) || state.added.some(x => x.module === f.module)) throw new RomError(`There is a module called ${f.module} already: choose "a file of yours" for it below.`);
    state.added.push(f);
  });
  return {result};
};
